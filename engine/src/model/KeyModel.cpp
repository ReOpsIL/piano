/**
 * @file KeyModel.cpp
 * @brief Builds the modal coefficients of each key from its physical design.
 *
 * Per partial n of a key (ideal string fundamental f0, inharmonicity B):
 *
 *   frequency        f_n   = n f0 sqrt(1 + B n^2)                       (stiff string)
 *   internal loss    s_n   = b1 + b3 f_n^2                               (air + material)
 *   bridge loss      sb_n  = 2 f0 Z Re(Y(f_n))                           (energy into the board)
 *   hammer input     g_n   = 2 sin(n pi beta) / (mu L)                   (mode shape at strike point)
 *   bridge output    o_n   = T (n pi / L) (-1)^n * v(f_n)                (string slope at the bridge,
 *                                                                          v = treble voicing low-pass)
 *
 * The S strings of the unison are coupled through the bridge and solved with
 * solveUnison(); every eigenmode becomes one complex oscillator. Two further
 * mechanisms feed the long aftersound that real pianos have:
 *   - the hammer never hits the strings of a unison exactly equally
 *     (kHammerImbalance), which directly excites the slowly decaying
 *     out-of-phase eigenmodes;
 *   - the horizontal polarisation (one extra mode per partial), which is
 *     weakly coupled to the bridge and therefore rings much longer.
 * Modes whose contribution is below -90 dB of the strongest are culled.
 */
#include "model/KeyModel.h"

#include <algorithm>
#include <cmath>
#include <vector>

#include "dsp/MathUtil.h"
#include "dsp/Random.h"
#include "model/CalibrationData.h"
#include "model/Hammer.h"
#include "model/UnisonSolver.h"
#include "model/VoicingTable.h"

namespace hk {
namespace {

constexpr int32_t kMaxPartials = 128;
constexpr double kMaxModeFrequency = 18000.0;
constexpr double kCullThreshold = 3.2e-5;  ///< -90 dB relative to the strongest mode.
constexpr double kSympatheticMaxHz = 5000.0;

/** Intermediate (double precision) description of one mode before discretisation. */
struct ModeSpec {
    cplx lambda;
    cplx weightAll;   ///< W_k for a strike on all strings.
    cplx weightLast;  ///< W_k for a strike on the last string only.
    double damperSigma;
    cplx drive = 0.0; ///< Coupling weight for bridge motion from other keys (before ZOH).
};

/** Cents offsets of each string of the unison (deterministic per key). */
std::array<double, 3> unisonCents(const KeyDesign& key, double widthCents) {
    Random rng(hashSeed(static_cast<uint64_t>(key.index), 0x5EED));
    std::array<double, 3> c{};
    if (key.stringCount == 2) {
        c = {-0.5, 0.5, 0.0};
    } else if (key.stringCount == 3) {
        c = {-0.5, 0.12 * rng.bipolar(), 0.5};
    }
    for (int32_t s = 0; s < key.stringCount; ++s) {
        c[static_cast<size_t>(s)] *= widthCents * (1.0 + 0.35 * rng.bipolar());
    }
    return c;
}

/** Normalised hammer contact weights per string (sum = 1), slightly uneven like a real hammer. */
std::array<double, 3> hammerWeights(const KeyDesign& key, double imbalance) {
    Random rng(hashSeed(static_cast<uint64_t>(key.index), 0x4A33));
    std::array<double, 3> h{};
    double sum = 0.0;
    for (int32_t s = 0; s < key.stringCount; ++s) {
        h[static_cast<size_t>(s)] = 1.0 + imbalance * rng.bipolar();
        sum += h[static_cast<size_t>(s)];
    }
    for (double& v : h) v /= sum;
    return h;
}

/** Real part of the bridge admittance seen by partial n (smooth trend * modal irregularity). */
double bridgeAdmittance(const KeyDesign& key, int32_t n, double fn, const StringParams& params, double& reactanceOut) {
    Random rng(hashSeed(static_cast<uint64_t>(key.index), static_cast<uint64_t>(n), 0xB41D));
    const double rolloff = 1.0 / std::sqrt(1.0 + std::pow(fn / params.bridgeRolloffHz, 2.0));
    const double irregular = std::exp(params.admittanceSpread * std::clamp(rng.gaussian(), -1.5, 1.5));
    reactanceOut = params.reactance * rng.bipolar();
    const double keyScale = interpolateTable(calib::kAdmittanceMidi, calib::kAdmittanceScale,
                                             static_cast<double>(key.midi));
    const double midi = static_cast<double>(key.midi);
    const double keyWeight = std::clamp((calib::kBassMidReliefEndMidi - midi) / (calib::kBassMidReliefEndMidi - calib::kBassMidReliefTopMidi), 0.0, 1.0) *
                             std::clamp((midi - calib::kBassMidReliefFloorMidi) / 3.0, 0.0, 1.0);
    const double octaves = std::log2(std::max(fn, 1.0) / calib::kBassMidReliefHz) / calib::kBassMidReliefOctaves;
    const double relief = 1.0 - calib::kBassMidRelief * params.bassRelief * keyWeight * std::exp(-octaves * octaves);
    return calib::kBridgeAdmittance * keyScale * rolloff * irregular * relief;
}

void storeMode(ModeArrays& arr, int32_t i, cplx a, cplx c) {
    arr.ar[static_cast<size_t>(i)] = static_cast<float>(a.real());
    arr.ai[static_cast<size_t>(i)] = static_cast<float>(a.imag());
    arr.cr[static_cast<size_t>(i)] = static_cast<float>(c.real());
    arr.ci[static_cast<size_t>(i)] = static_cast<float>(c.imag());
}

}  // namespace

std::array<double, 88> fitHammerSet(const DesignParams& designParams, HammerSimulator& hammerSim) {
    constexpr double kRefCompression = 4e-4;  // m
    std::array<double, 88> logForce{}, exponent{};
    for (int32_t i = 0; i < 88; ++i) {
        const KeyDesign key = designKey(i, designParams);
        exponent[static_cast<size_t>(i)] = key.hammer.exponent;
        logForce[static_cast<size_t>(i)] = std::log10(hammerSim.fitStiffness(key)) +
                                           key.hammer.exponent * std::log10(kRefCompression);
    }
    // Median of 7 (rejects isolated failed fits), then a 5-key moving average.
    std::array<double, 88> median{}, smooth{};
    for (int32_t i = 0; i < 88; ++i) {
        std::array<double, 7> w{};
        for (int32_t j = -3; j <= 3; ++j) w[static_cast<size_t>(j + 3)] = logForce[static_cast<size_t>(std::clamp(i + j, 0, 87))];
        std::nth_element(w.begin(), w.begin() + 3, w.end());
        median[static_cast<size_t>(i)] = w[3];
    }
    for (int32_t i = 0; i < 88; ++i) {
        double sum = 0.0;
        for (int32_t j = -2; j <= 2; ++j) sum += median[static_cast<size_t>(std::clamp(i + j, 0, 87))];
        smooth[static_cast<size_t>(i)] = sum / 5.0;
    }
    // The fit cannot be trusted on the heavy bass strings: waves returning from the agraffe disturb
    // the contact it measures, and it drove the felt about 28x softer over one octave. Those hammers
    // were pads, which is why the bass had no clang. Below the anchor, continue from the keys above
    // on a gentle trend instead, as a voicer would.
    const int32_t anchor = calib::kBassFeltAnchorMidi - 21;
    for (int32_t i = anchor - 1; i >= 0; --i) {
        smooth[static_cast<size_t>(i)] = smooth[static_cast<size_t>(anchor)] - calib::kBassFeltSlope * (anchor - i);
    }
    std::array<double, 88> stiffness{};
    for (size_t i = 0; i < 88; ++i) {
        stiffness[i] = std::pow(10.0, smooth[i] - exponent[i] * std::log10(kRefCompression));
    }
    return stiffness;
}

void buildKeyModel(KeyModel& model, int32_t index, const DesignParams& designParams,
                   const StringParams& baseStrings, double fs, HammerSimulator& hammerSim, double feltStiffness) {
    KeyDesign key = designKey(index, designParams);
    key.hammer.stiffness = feltStiffness > 0.0 ? feltStiffness : hammerSim.fitStiffness(key);

    // The key's voicing, on top of the patch's knobs. With none, every factor below is exactly 1
    // (or the offset exactly 0), so the model is the same bit for bit.
    const KeyVoicing* keyVoicing = designParams.voicing;
    const auto voiced = [&](VoicingId id) { return keyVoicing->value(id, key.index); };
    StringParams sp = baseStrings;
    double levelGain = 1.0, tiltDbPerOctave = 0.0, damperScale = 1.0, phantomScale = 1.0;
    if (keyVoicing != nullptr) {
        // The felt is fitted to its contact time before the voicing, like the knobs it extends.
        key.hammer.stiffnessTrim = std::pow(10.0, 1.6 * voiced(VoicingId::Hardness));
        key.hammer.exponentTrim = 0.8 * voiced(VoicingId::Hardening);
        key.hammer.massTrim = voiced(VoicingId::HammerMass);
        sp.hammerImbalance = std::max(0.0, sp.hammerImbalance + voiced(VoicingId::FeltWear));
        sp.unisonDetuneCents = std::max(0.0, sp.unisonDetuneCents + voiced(VoicingId::UnisonWidth));
        sp.sustain *= voiced(VoicingId::Sustain);
        sp.hfDamping *= voiced(VoicingId::HfDamping);
        sp.bridgeCoupling *= voiced(VoicingId::Coupling);
        sp.polarization *= voiced(VoicingId::Aftersound);
        levelGain = std::pow(10.0, voiced(VoicingId::Level) / 20.0);
        tiltDbPerOctave = voiced(VoicingId::Brightness);
        damperScale = voiced(VoicingId::Dampers);
        phantomScale = voiced(VoicingId::Phantom);
    }
    model.design = key;
    // Brightness: a tilt of the partials around the fundamental, held within +-18 dB so the
    // highest partials of a bass note cannot run away.
    const auto tilt = [&](double fn) {
        if (tiltDbPerOctave == 0.0) return 1.0;
        const double db = std::clamp(tiltDbPerOctave * std::log2(std::max(1.0, fn / key.targetHz)), -18.0, 18.0);
        return std::pow(10.0, db / 20.0);
    };

    const double m = static_cast<double>(key.midi);
    const int32_t S = key.stringCount;
    const double sustain = std::max(0.05, sp.sustain);
    const double b1 = interpolateTable(calib::kLossMidi, calib::kLossB1, m) / sustain;
    const double b3 = interpolateTable(calib::kLossMidi, calib::kLossB3, m) * sp.hfDamping / sustain;
    const double fMax = std::min(0.45 * fs, kMaxModeFrequency);
    // The voicing trims were fitted on the concert grand; the bridge force of a shorter string
    // grows ~1/L, so compensate to keep instruments of every size at a comparable loudness.
    double outScale = calib::kOutputScale * key.lengthScale *
                      std::pow(10.0, calib::kKeyTrimDb[static_cast<size_t>(key.index)] * sp.keyTrims / 20.0);
    if (levelGain != 1.0) outScale *= levelGain;
    const std::array<double, 3> cents = unisonCents(key, sp.unisonDetuneCents);
    const std::array<double, 3> hammer = hammerWeights(key, sp.hammerImbalance);
    // Treble voicing only: the table's "no effect" value (log ratio 2) must not become a real
    // low-pass in the bass, where 100 x f1 is only a few kHz (it used to cut A0 at 2.7 kHz).
    const double voicingLog = interpolateTable(calib::kVoicingMidi, calib::kVoicingLog10Ratio, m);
    const double voicingCorner =
        voicingLog >= 1.999 ? 1e9 : key.targetHz * std::pow(10.0, voicingLog) * sp.trebleVoicing;

    std::vector<ModeSpec> modes;
    modes.reserve(static_cast<size_t>(kMaxModesPerKey));
    std::vector<ModeSpec> sympathetic;

    int32_t partials = 0;
    model.promptT60 = model.aftersoundT60 = 0.0;
    for (int32_t n = 1; n <= kMaxPartials; ++n) {
        const double nd = static_cast<double>(n);
        const double fn = nd * key.f0 * std::sqrt(1.0 + key.inharmonicity * nd * nd);
        if (fn > fMax) break;
        if (static_cast<int32_t>(modes.size()) + S + 1 > kMaxModesPerKey) break;
        ++partials;

        const double omega = kTwoPi * fn;
        const double sigmaInternal = b1 + b3 * fn * fn;
        double reactance = 0.0;
        const double admittance = bridgeAdmittance(key, n, fn, sp, reactance);
        const double sigmaBridge = 2.0 * key.f0 * key.impedance * admittance * sp.bridgeCoupling;
        const cplx kappa(-sigmaBridge, -sigmaBridge * reactance);

        std::array<cplx, 3> d{};
        for (int32_t s = 0; s < S; ++s) {
            d[static_cast<size_t>(s)] = cplx(-sigmaInternal, omega * centsToRatio(cents[static_cast<size_t>(s)]));
        }
        const UnisonModes unison = solveUnison(S, d, kappa);

        // Partial-level factors (see file header). -i/omega converts the second-order modal
        // equation into its complex first-order form whose real part is the displacement.
        const double modeShape = std::sin(nd * kPi * key.strikeRatio);
        const double g = 2.0 * modeShape / (key.densityKgM * key.lengthM);
        const cplx inFactor = cplx(0.0, -g / omega);
        const double voicing = 1.0 / std::sqrt(1.0 + std::pow(fn / voicingCorner, 8.0));
        const double outFactor =
            key.tensionN * nd * kPi / key.lengthM * ((n & 1) ? -1.0 : 1.0) * outScale * voicing * tilt(fn);
        const double damperSigma =
            key.hasDamper ? calib::kDamperRate * fn / (fn + sp.damperCornerHz) * damperScale : 0.0;

        for (int32_t k = 0; k < unison.count; ++k) {
            const auto& v = unison.vec[static_cast<size_t>(k)];
            cplx uv = 0.0;  // u^T v: projection on the bridge (all strings push it equally)
            cplx hv = 0.0;  // v^T h: projection of the (uneven) hammer force distribution
            for (int32_t s = 0; s < S; ++s) {
                uv += v[static_cast<size_t>(s)];
                hv += v[static_cast<size_t>(s)] * hammer[static_cast<size_t>(s)];
            }
            ModeSpec spec;
            spec.lambda = unison.lambda[static_cast<size_t>(k)];
            spec.weightAll = outFactor * uv * hv * inFactor;
            spec.weightLast = outFactor * uv * v[static_cast<size_t>(S - 1)] * inFactor;
            spec.damperSigma = damperSigma;
            // Bridge motion acts on the unison through u (all strings share the bridge): the mode
            // is driven and radiates with u^T v each, so its coupling weight is ~ sigma_b (u^T v)^2.
            // (In-phase mode: (u^T v)^2 = S, matching the sympathetic resonator's 4 S sigma_b.)
            spec.drive = 4.0 * sigmaBridge * uv * uv;
            modes.push_back(spec);

            if (n == 1) {
                const double t60 = kLn1000 / std::max(1e-6, -spec.lambda.real());
                model.promptT60 = model.promptT60 == 0.0 ? t60 : std::min(model.promptT60, t60);
                model.aftersoundT60 = std::max(model.aftersoundT60, t60);
            }
        }

        // Horizontal polarisation: weakly coupled to the bridge, hence the long aftersound.
        {
            Random prng(hashSeed(static_cast<uint64_t>(key.index), static_cast<uint64_t>(n), 0x9013));
            const double offset =
                calib::kPolarizationDetuneCents * sp.sidewaysDetune * (prng.uniform() < 0.5 ? -1.0 : 1.0);
            ModeSpec pol;
            pol.lambda = cplx(-(sigmaInternal + calib::kPolarizationCoupling * sp.sidewaysCoupling * S * sigmaBridge),
                              omega * centsToRatio(offset));
            pol.weightAll = sp.polarization * outFactor * inFactor;
            pol.weightLast = pol.weightAll;
            pol.damperSigma = damperSigma;
            pol.drive = cplx(4.0 * calib::kPolarizationCoupling * sp.sidewaysCoupling * S * sigmaBridge, 0.0);
            modes.push_back(pol);
        }

        // Sympathetic subset: the in-phase unison mode responds to bridge motion.
        if (fn < kSympatheticMaxHz && static_cast<int32_t>(sympathetic.size()) < kMaxSympatheticModes) {
            ModeSpec sym;
            sym.lambda = cplx(-(sigmaInternal + S * sigmaBridge), omega);
            sym.weightAll = cplx(4.0 * S * sigmaBridge, 0.0);
            sym.weightLast = 0.0;
            sym.damperSigma = damperSigma;
            sympathetic.push_back(sym);
        }
    }
    model.partialCount = partials;
    model.outputGain = static_cast<float>(outScale);

    // Longitudinal modes (c_L / 2L, 2 c_L / 2L): resonators for the tension-modulation drive.
    {
        const double cL = interpolateTable(calib::kLongitudinalMidi, calib::kLongitudinalSpeed, m);
        const double fL = cL / (2.0 * key.lengthM);
        for (size_t i = 0; i < 2; ++i) {
            const double f = fL * static_cast<double>(i + 1);
            const bool audible = f < 0.45 * fs;
            const cplx lambda(-kLn1000 / calib::kLongitudinalT60, kTwoPi * f);
            const cplx a = std::exp(lambda / fs);
            model.longAr[i] = static_cast<float>(a.real());
            model.longAi[i] = static_cast<float>(a.imag());
            // Resonant gain ~1 at f: input weight 2 * sigma / fs.
            model.longC[i] = audible ? static_cast<float>(2.0 * kLn1000 / calib::kLongitudinalT60 / fs) : 0.0f;
        }
        const double fade = std::clamp((calib::kPhantomFadeEndMidi - m) /
                                           (calib::kPhantomFadeEndMidi - calib::kPhantomFadeStartMidi), 0.0, 1.0);
        model.phantomWeight = static_cast<float>(fade * phantomScale);
        model.phantomBroadband = static_cast<float>(calib::kPhantomBroadband * sp.phantomSpread);
    }

    // Optional 4' choir (harpsichord): one extra string an octave higher, plucked by its own
    // jack. Half the speaking length at the same tension and wire, so it is ~4x stiffer and
    // the relative pluck point doubles. It shares the bridge but is not unison-coupled.
    if (sp.octaveChoir > 0.0) {
        const double fOct = 2.0 * key.f0;
        const double bOct = 4.0 * key.inharmonicity;
        const double lOct = 0.5 * key.lengthM;
        const double betaOct = std::min(0.45, 2.0 * key.strikeRatio);
        for (int32_t n = 1; n <= kMaxPartials; ++n) {
            const double nd = static_cast<double>(n);
            const double fn = nd * fOct * std::sqrt(1.0 + bOct * nd * nd);
            if (fn > fMax || static_cast<int32_t>(modes.size()) >= kMaxModesPerKey) break;
            const double omega = kTwoPi * fn;
            double reactance = 0.0;
            const double sigmaBridge = 2.0 * fOct * key.impedance * bridgeAdmittance(key, n + 200, fn, sp, reactance) *
                                       sp.bridgeCoupling;
            const double g = 2.0 * std::sin(nd * kPi * betaOct) / (key.densityKgM * lOct);
            const double voicing = 1.0 / std::sqrt(1.0 + std::pow(fn / voicingCorner, 8.0));
            const double outFactor =
                key.tensionN * nd * kPi / lOct * ((n & 1) ? -1.0 : 1.0) * outScale * voicing * tilt(fn);
            ModeSpec spec;
            spec.lambda = cplx(-(b1 + b3 * fn * fn + sigmaBridge), omega);
            spec.weightAll = sp.octaveChoir * outFactor * cplx(0.0, -g / omega);
            spec.weightLast = spec.weightAll;
            spec.damperSigma = key.hasDamper ? calib::kDamperRate * fn / (fn + sp.damperCornerHz) * damperScale : 0.0;
            spec.drive = cplx(4.0 * sigmaBridge, 0.0);
            modes.push_back(spec);
        }
    }

    // Optional aliquot: a fourth string an octave up on the treble keys, never struck by the
    // hammer. It shares the bridge and takes its energy from the strings through it, so it is a
    // separate resonator rather than part of the coupled unison, and it rings on as a quiet halo.
    if (sp.aliquot > 0.0 && key.midi >= calib::kFirstAliquotKey) {
        const double fOct = 2.0 * key.f0;
        const double bOct = 4.0 * key.inharmonicity;
        const double lOct = 0.5 * key.lengthM;
        const double beta = key.strikeRatio;
        for (int32_t n = 1; n <= calib::kAliquotPartials; ++n) {
            const double nd = static_cast<double>(n);
            const double fn = nd * fOct * std::sqrt(1.0 + bOct * nd * nd);
            if (fn > fMax || static_cast<int32_t>(modes.size()) >= kMaxModesPerKey) break;
            const double omega = kTwoPi * fn;
            double reactance = 0.0;
            const double sigmaBridge = 2.0 * fOct * key.impedance * bridgeAdmittance(key, n + 300, fn, sp, reactance) *
                                       sp.bridgeCoupling * calib::kAliquotCoupling;
            const double g = 2.0 * std::sin(nd * kPi * beta) / (key.densityKgM * lOct);
            const double outFactor = key.tensionN * nd * kPi / lOct * ((n & 1) ? -1.0 : 1.0) * outScale;
            ModeSpec spec;
            spec.lambda = cplx(-(b1 + b3 * fn * fn + sigmaBridge), omega);
            spec.weightAll = sp.aliquot * calib::kAliquotLevel * outFactor * cplx(0.0, -g / omega);
            spec.weightLast = spec.weightAll;
            spec.damperSigma = key.hasDamper ? calib::kDamperRate * fn / (fn + sp.damperCornerHz) * damperScale : 0.0;
            spec.drive = cplx(4.0 * sigmaBridge, 0.0);
            modes.push_back(spec);
        }
    }

    // Cull negligible modes.
    double strongest = 0.0;
    for (const ModeSpec& s : modes) strongest = std::max(strongest, std::abs(s.weightAll));
    std::vector<ModeSpec> kept;
    kept.reserve(modes.size());
    for (const ModeSpec& s : modes) {
        if (std::abs(s.weightAll) >= kCullThreshold * strongest || std::abs(s.weightLast) >= kCullThreshold * strongest) {
            kept.push_back(s);
        }
    }

    // Discretise: exact pole and zero-order-hold input coefficient.
    const auto count = static_cast<int32_t>(kept.size());
    model.strings.allocate(count);
    model.cLastR.resize(static_cast<size_t>(model.strings.padded));
    model.cLastI.resize(static_cast<size_t>(model.strings.padded));
    model.damperRate.resize(static_cast<size_t>(model.strings.padded));
    model.driveR.resize(static_cast<size_t>(model.strings.padded));
    model.driveI.resize(static_cast<size_t>(model.strings.padded));
    for (int32_t i = 0; i < count; ++i) {
        const ModeSpec& s = kept[static_cast<size_t>(i)];
        const cplx a = std::exp(s.lambda / fs);
        const cplx zoh = (a - 1.0) / s.lambda;
        storeMode(model.strings, i, a, s.weightAll * zoh);
        const cplx cLast = s.weightLast * zoh;
        model.cLastR[static_cast<size_t>(i)] = static_cast<float>(cLast.real());
        model.cLastI[static_cast<size_t>(i)] = static_cast<float>(cLast.imag());
        model.damperRate[static_cast<size_t>(i)] = static_cast<float>(s.damperSigma / fs);
        const cplx drive = s.drive * zoh;
        model.driveR[static_cast<size_t>(i)] = static_cast<float>(drive.real());
        model.driveI[static_cast<size_t>(i)] = static_cast<float>(drive.imag());
    }

    const auto symCount = static_cast<int32_t>(sympathetic.size());
    model.sympathetic.allocate(symCount);
    model.sympatheticDamperRate.resize(static_cast<size_t>(model.sympathetic.padded));
    for (int32_t i = 0; i < symCount; ++i) {
        const ModeSpec& s = sympathetic[static_cast<size_t>(i)];
        const cplx a = std::exp(s.lambda / fs);
        storeMode(model.sympathetic, i, a, s.weightAll * (a - 1.0) / s.lambda);
        model.sympatheticDamperRate[static_cast<size_t>(i)] = static_cast<float>(s.damperSigma / fs);
    }
}

std::unique_ptr<ModelSet> buildModelSet(const DesignParams& design, const StringParams& strings,
                                        double sampleRate, HammerSimulator& hammerSim) {
    auto set = std::make_unique<ModelSet>();
    set->sampleRate = sampleRate;
    const std::array<double, 88> felts = fitHammerSet(design, hammerSim);
    for (int32_t i = 0; i < 88; ++i) {
        buildKeyModel(set->keys[static_cast<size_t>(i)], i, design, strings, sampleRate, hammerSim,
                      felts[static_cast<size_t>(i)]);
    }
    return set;
}

}  // namespace hk
