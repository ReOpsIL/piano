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
std::array<double, 3> hammerWeights(const KeyDesign& key) {
    Random rng(hashSeed(static_cast<uint64_t>(key.index), 0x4A33));
    std::array<double, 3> h{};
    double sum = 0.0;
    for (int32_t s = 0; s < key.stringCount; ++s) {
        h[static_cast<size_t>(s)] = 1.0 + calib::kHammerImbalance * rng.bipolar();
        sum += h[static_cast<size_t>(s)];
    }
    for (double& v : h) v /= sum;
    return h;
}

/** Real part of the bridge admittance seen by partial n (smooth trend * modal irregularity). */
double bridgeAdmittance(const KeyDesign& key, int32_t n, double fn, double& reactanceOut) {
    Random rng(hashSeed(static_cast<uint64_t>(key.index), static_cast<uint64_t>(n), 0xB41D));
    const double rolloff = 1.0 / std::sqrt(1.0 + std::pow(fn / calib::kAdmittanceRolloffHz, 2.0));
    const double irregular = std::exp(calib::kAdmittanceSpread * std::clamp(rng.gaussian(), -2.5, 2.5));
    reactanceOut = calib::kAdmittanceReactance * rng.bipolar();
    const double keyScale = interpolateTable(calib::kAdmittanceMidi, calib::kAdmittanceScale,
                                             static_cast<double>(key.midi));
    return calib::kBridgeAdmittance * keyScale * rolloff * irregular;
}

void storeMode(ModeArrays& arr, int32_t i, cplx a, cplx c) {
    arr.ar[static_cast<size_t>(i)] = static_cast<float>(a.real());
    arr.ai[static_cast<size_t>(i)] = static_cast<float>(a.imag());
    arr.cr[static_cast<size_t>(i)] = static_cast<float>(c.real());
    arr.ci[static_cast<size_t>(i)] = static_cast<float>(c.imag());
}

}  // namespace

void buildKeyModel(KeyModel& model, int32_t index, const DesignParams& designParams,
                   const StringParams& sp, double fs, HammerSimulator& hammerSim) {
    KeyDesign key = designKey(index, designParams);
    key.hammer.stiffness = hammerSim.fitStiffness(key);
    model.design = key;

    const double m = static_cast<double>(key.midi);
    const int32_t S = key.stringCount;
    const double sustain = std::max(0.05, sp.sustain);
    const double b1 = interpolateTable(calib::kLossMidi, calib::kLossB1, m) / sustain;
    const double b3 = interpolateTable(calib::kLossMidi, calib::kLossB3, m) * sp.hfDamping / sustain;
    const double fMax = std::min(0.45 * fs, kMaxModeFrequency);
    const double outScale =
        calib::kOutputScale * std::pow(10.0, calib::kKeyTrimDb[static_cast<size_t>(key.index)] / 20.0);
    const std::array<double, 3> cents = unisonCents(key, sp.unisonDetuneCents);
    const std::array<double, 3> hammer = hammerWeights(key);
    const double voicingCorner =
        key.targetHz * std::pow(10.0, interpolateTable(calib::kVoicingMidi, calib::kVoicingLog10Ratio, m));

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
        const double admittance = bridgeAdmittance(key, n, fn, reactance);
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
            key.tensionN * nd * kPi / key.lengthM * ((n & 1) ? -1.0 : 1.0) * outScale * voicing;
        const double damperSigma =
            key.hasDamper ? calib::kDamperRate * fn / (fn + calib::kDamperCornerHz) : 0.0;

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
            const double offset = calib::kPolarizationDetuneCents * (prng.uniform() < 0.5 ? -1.0 : 1.0);
            ModeSpec pol;
            pol.lambda = cplx(-(sigmaInternal + calib::kPolarizationCoupling * S * sigmaBridge),
                              omega * centsToRatio(offset));
            pol.weightAll = calib::kPolarizationLevel * outFactor * inFactor;
            pol.weightLast = pol.weightAll;
            pol.damperSigma = damperSigma;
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
    for (int32_t i = 0; i < count; ++i) {
        const ModeSpec& s = kept[static_cast<size_t>(i)];
        const cplx a = std::exp(s.lambda / fs);
        const cplx zoh = (a - 1.0) / s.lambda;
        storeMode(model.strings, i, a, s.weightAll * zoh);
        const cplx cLast = s.weightLast * zoh;
        model.cLastR[static_cast<size_t>(i)] = static_cast<float>(cLast.real());
        model.cLastI[static_cast<size_t>(i)] = static_cast<float>(cLast.imag());
        model.damperRate[static_cast<size_t>(i)] = static_cast<float>(s.damperSigma / fs);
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
    for (int32_t i = 0; i < 88; ++i) {
        buildKeyModel(set->keys[static_cast<size_t>(i)], i, design, strings, sampleRate, hammerSim);
    }
    return set;
}

}  // namespace hk
