/**
 * @file PianoInstrument.cpp
 * @brief Acoustic keyboard instrument: strike/pluck, dampers, pedals, buses, soundboard.
 */
#include "instruments/piano/PianoInstrument.h"

#include <algorithm>
#include <cmath>

#include "dsp/MathUtil.h"

namespace hk {
namespace {

constexpr double kDamperLiftSec = 0.006;       ///< Dampers lift off quickly (key/pedal down).
constexpr double kSustainSmoothingSec = 0.012; ///< Mechanical inertia of the pedal.
constexpr float kSympatheticScale = 0.25f;     ///< Drive gain at sympathetic = 1 (squared knob law).
/**
 * Two-way coupling gain at sympathetic = 1. The coupling runs in physical units (each key's
 * loudness trim removed), so it is reciprocal; this scale keeps the loop gain well below 1 even
 * for dense pedalled clusters (see the stability test in TestParameters.cpp).
 */
constexpr float kTwoWayScale = 0.06f;
constexpr float kBoardGain = 1.0f;             ///< Soundboard IRs are energy-normalised.
constexpr float kDirectGain = 1.0f;
constexpr float kCaseGain = 1.0f;              ///< Rim and key-bed thump, which bypasses the board.
constexpr float kCaseStrike = 0.55f;           ///< How hard a strike shakes the case, as a Knock setting.
constexpr float kCaseStrikeFadeMidi = 84.0f;   ///< Above C6 a strike shakes the case less...
constexpr float kCaseStrikeFadeDb = 1.5f;      ///< ...by this much per semitone.
constexpr float kCaseSoftKeyLow = 60.0f;       ///< Below C4 a soft hammer shakes the case as hard as any...
constexpr float kCaseSoftKeyHigh = 84.0f;      ///< ...and by C6 the case follows the felt in full.
constexpr float kCasePluckStrike = 0.3f;       ///< A quill has no hammer mass to throw at the frame.
constexpr float kCaseLevelUnity = 0.5f;        ///< Case Level at which the case sits at its fitted level.
constexpr float kKeyLevelFloorDb = -110.0f;    ///< Energy (dB) shown as level 0 on the UI.
constexpr float kKeyLevelRangeDb = 90.0f;
constexpr int32_t kSilentBlocksForIdle = 1500; ///< ~2 s of no voices: the board/noise tails are gone.

inline void panGains(float p, float& gl, float& gr) noexcept {
    p = std::clamp(p, -1.0f, 1.0f);
    gl = std::sqrt(0.5f * (1.0f - p));
    gr = std::sqrt(0.5f * (1.0f + p));
}

}  // namespace

PianoInstrument::PianoInstrument(const ParameterStore& params, ModelBuilder& builder,
                                 std::unique_ptr<ModelSet> models, std::unique_ptr<SoundboardResponse> soundboard,
                                 double sampleRate)
    : params_(params), builder_(builder), fs_(sampleRate), hammer_(sampleRate) {
    models_ = models.release();
    soundboard_ = soundboard.release();

    for (StringVoice& v : voices_) v.prepare(sampleRate);
    sympathetic_.prepare();
    sympathetic_.setModel(*models_);
    noise_.prepare(sampleRate);
    case_.prepare(sampleRate);
    mic_.prepare(sampleRate);

    const size_t maxPartitions = (maxSoundboardLength(sampleRate) + kBlockSize - 1) / kBlockSize;
    boardL_.prepare(kBlockSize, maxPartitions);
    boardR_.prepare(kBlockSize, maxPartitions);
    boardL_.setKernel(soundboard_->left.get());
    boardR_.setKernel(soundboard_->right.get());

    for (AlignedBuffer* b : {&caseL_, &caseR_, &caseDrive_, &voiceBuf_, &busL_, &busR_, &bridge_, &drive_, &boardOutL_, &boardOutR_,
                             &bridgePrev_, &voiceDrive_, &physicalPrev_, &physicalNow_}) {
        b->resize(kBlockSize);
    }
    voicePrev_.resize(static_cast<size_t>(kNumKeys * kBlockSize));
    for (int32_t k = 0; k < kNumKeys; ++k) {
        const float rest = models_->keys[static_cast<size_t>(k)].design.hasDamper ? 1.0f : 0.0f;
        damperTarget_[static_cast<size_t>(k)] = rest;
        damperEngagement_[static_cast<size_t>(k)] = rest;
    }
}

PianoInstrument::~PianoInstrument() {
    delete models_;
    delete soundboard_;
}

void PianoInstrument::install(std::unique_ptr<ModelSet> models, std::unique_ptr<SoundboardResponse> soundboard) {
    delete models_;
    models_ = models.release();
    delete soundboard_;
    soundboard_ = soundboard.release();
    sympathetic_.setModel(*models_);
    boardL_.setKernel(soundboard_->left.get());
    boardR_.setKernel(soundboard_->right.get());
}

void PianoInstrument::swapInNewModels() noexcept {
    if (ModelSet* fresh = builder_.models().acquire()) {
        builder_.models().retire(models_);
        models_ = fresh;
        sympathetic_.setModel(*models_);
    }
    if (SoundboardResponse* board = builder_.soundboard().acquire()) {
        builder_.soundboard().retire(soundboard_);
        soundboard_ = board;
        boardL_.setKernel(soundboard_->left.get());
        boardR_.setKernel(soundboard_->right.get());
    }
}

// ---------------------------------------------------------------------------------------------
// Events
// ---------------------------------------------------------------------------------------------

double PianoInstrument::hammerStiffnessScale() const noexcept {
    return std::pow(10.0, (params_.get(ParamId::HammerHardness) - 0.5) * 1.6);
}

void PianoInstrument::computeStrike(const KeyModel& model, float velocity, float unaCorda) noexcept {
    HammerStrike strike;
    strike.speed = velocityToHammerSpeed(velocity, params_.get(ParamId::VelocityCurve),
                                         params_.get(ParamId::SoftestBlow), params_.get(ParamId::HardestBlow));
    // Hardness knob: +-0.8 decades of felt stiffness. The una corda shift also brings
    // less-compacted felt into play, so it softens the strike a little.
    strike.stiffnessScale = hammerStiffnessScale() * (1.0 - 0.35 * soft_);
    strike.exponentOffset = (params_.get(ParamId::HammerHardening) - 0.5) * 0.8;
    strike.massScale = params_.get(ParamId::HammerMass);
    strike.struckStrings = static_cast<double>(model.design.stringCount) - unaCorda;

    if (params_.get(ParamId::Excitation) >= 0.5f) {
        hammer_.simulatePluck(model.design, strike, pulse_);
    } else {
        hammer_.simulate(model.design, strike, pulse_);
    }
}

void PianoInstrument::noteOn(int32_t key, float velocity) noexcept {
    if (key < 0 || key >= kNumKeys) return;
    const auto k = static_cast<size_t>(key);
    keyHeld_[k] = true;
    damperEngagement_[k] = 0.0f;  // the damper is lifted before the hammer reaches the string
    damperTarget_[k] = 0.0f;
    quietBlocks_ = 0;

    const KeyModel& model = models_->keys[k];
    const float unaCorda = model.design.stringCount > 1 ? soft_ : 0.0f;
    computeStrike(model, velocity, unaCorda);
    voices_[k].strike(model, pulse_, unaCorda, models_->generation);
    if (params_.get(ParamId::HammerNoise) >= 0.5f) {
        noise_.triggerKnock(static_cast<float>(model.design.pan), velocity, params_.get(ParamId::HammerKnock));
    }
    // The case rings at each strike even with the noises off: that is the box, not a noise. Treble
    // hammers are light and strike far from the rim's low modes, and those notes die within a
    // fraction of a second, so a full strike left a boom only 4 dB below the note at A#7.
    const auto midi = static_cast<float>(model.design.midi);
    const float aboveFade = std::max(0.0f, midi - kCaseStrikeFadeMidi);
    float shake = MechanicalNoise::knockStrength(velocity, kCaseStrike * params_.get(ParamId::FrameShake)) * dbToGain(-kCaseStrikeFadeDb * aboveFade);
    if (params_.get(ParamId::Excitation) >= 0.5f) {
        shake *= kCasePluckStrike;
    } else {
        // Soft felt spreads the blow over more time than a treble string's period, so the note
        // itself becomes quiet and an unchanged shake booms under it. This is a balance rule, not
        // a measurement: only felt softer than the default counts, so the fitted grand stays put.
        const float softness = std::min(1.0f, static_cast<float>(hammerStiffnessScale()));
        const float reach = std::clamp((midi - kCaseSoftKeyLow) / (kCaseSoftKeyHigh - kCaseSoftKeyLow), 0.0f, 1.0f);
        shake *= std::pow(softness, reach);
    }
    case_.strike(shake);
}

void PianoInstrument::noteOff(int32_t key) noexcept {
    if (key < 0 || key >= kNumKeys) return;
    keyHeld_[static_cast<size_t>(key)] = false;
}

void PianoInstrument::setPedal(Pedal pedal, float value) noexcept {
    const float mechanics =
        params_.get(ParamId::PedalNoise) >= 0.5f ? params_.get(ParamId::MechanicalNoise) : 0.0f;
    switch (pedal) {
        case Pedal::Sustain:
            sustainTarget_ = value;
            // Hysteresis so a noisy continuous pedal does not chatter.
            if (!sustainDown_ && value > 0.55f) {
                sustainDown_ = true;
                noise_.triggerPedal(true, mechanics);
                quietBlocks_ = 0;
            } else if (sustainDown_ && value < 0.45f) {
                sustainDown_ = false;
                noise_.triggerPedal(false, mechanics);
            }
            break;
        case Pedal::Sostenuto:
            if (value > 0.5f && sostenuto_ <= 0.5f) {
                for (int32_t k = 0; k < kNumKeys; ++k) {
                    sostenutoLatched_[static_cast<size_t>(k)] = keyHeld_[static_cast<size_t>(k)];
                }
            } else if (value <= 0.5f && sostenuto_ > 0.5f) {
                sostenutoLatched_.fill(false);
            }
            sostenuto_ = value;
            break;
        case Pedal::Soft:
            soft_ = value;
            break;
    }
}

void PianoInstrument::allNotesOff() noexcept {
    keyHeld_.fill(false);
    sostenutoLatched_.fill(false);
    sustainTarget_ = sustain_ = 0.0f;
    sustainDown_ = false;
    sostenuto_ = soft_ = 0.0f;
    for (StringVoice& v : voices_) {
        if (v.active()) v.kill();
    }
    sympathetic_.reset();
    noise_.reset();
    case_.reset();
}

// ---------------------------------------------------------------------------------------------
// Rendering
// ---------------------------------------------------------------------------------------------

void PianoInstrument::updateDampers() noexcept {
    const float block = static_cast<float>(kBlockSize);
    const float sustainCoeff = onePoleCoefficient(kSustainSmoothingSec, fs_ / kBlockSize);
    sustain_ = sustainTarget_ + sustainCoeff * (sustain_ - sustainTarget_);

    // Half-pedalling: dampers start to lift around 12% travel and are clear at ~65%.
    const float pedalLift = smoothstep(0.12f, 0.65f, sustain_);
    const float liftStep = block / static_cast<float>(kDamperLiftSec * fs_);
    const float fallStep =
        block / (std::max(1.0f, params_.get(ParamId::DamperTime)) * 1e-3f * static_cast<float>(fs_));
    const float mechanics =
        params_.get(ParamId::PedalNoise) >= 0.5f ? params_.get(ParamId::MechanicalNoise) : 0.0f;

    for (int32_t i = 0; i < kNumKeys; ++i) {
        const auto k = static_cast<size_t>(i);
        const KeyDesign& design = models_->keys[k].design;
        float target = 0.0f;
        if (design.hasDamper) {
            const float keyLift = (keyHeld_[k] || sostenutoLatched_[k]) ? 1.0f : 0.0f;
            target = 1.0f - std::max(keyLift, pedalLift);
        }
        // Damper felt landing on vibrating strings: soft thud.
        if (target >= 0.5f && damperTarget_[k] < 0.5f && voices_[k].active()) {
            noise_.triggerDamper(static_cast<float>(design.pan), mechanics);
        }
        damperTarget_[k] = target;

        float& e = damperEngagement_[k];
        e = (target < e) ? std::max(target, e - liftStep) : std::min(target, e + fallStep);
    }
}

void PianoInstrument::enforcePolyphony() noexcept {
    const auto limit = static_cast<int32_t>(params_.get(ParamId::Polyphony));
    int32_t count = 0;
    for (const StringVoice& v : voices_) count += (v.active() && !v.killing()) ? 1 : 0;
    if (count > limit) shedVoices(count - limit);
}

int32_t PianoInstrument::shedVoices(int32_t count) noexcept {
    int32_t shed = 0;
    while (shed < count) {
        // Steal the quietest voice, strongly preferring keys that are no longer held.
        StringVoice* victim = nullptr;
        float best = 0.0f;
        for (int32_t k = 0; k < kNumKeys; ++k) {
            StringVoice& v = voices_[static_cast<size_t>(k)];
            if (!v.active() || v.killing()) continue;
            const float score = v.energy() * (keyHeld_[static_cast<size_t>(k)] ? 1e6f : 1.0f);
            if (victim == nullptr || score < best) {
                victim = &v;
                best = score;
            }
        }
        if (victim == nullptr) break;
        victim->kill();
        ++shed;
    }
    return shed;
}

void PianoInstrument::renderStrings() noexcept {
    busL_.clear();
    busR_.clear();
    bridge_.clear();
    const float width = params_.get(ParamId::StereoWidth);
    const float damperStrength = params_.get(ParamId::DamperStrength);
    const float phantom = params_.get(ParamId::Phantom);
    // Two-way coupling of sounding strings through the bridge, at the same strength as the
    // sympathetic resonance of open strings. One block (1.3 ms) of delay keeps it explicit and
    // cheap; the coupling is weak, so the loop is far from instability.
    const float sym = params_.get(ParamId::Sympathetic);
    const float coupling = kTwoWayScale * sym * sym;
    physicalNow_.clear();

    activeVoices_ = 0;
    for (int32_t i = 0; i < kNumKeys; ++i) {
        const auto k = static_cast<size_t>(i);
        StringVoice& v = voices_[k];
        float* prev = voicePrev_.data() + k * static_cast<size_t>(kBlockSize);
        if (!v.active()) {
            voiceActive_[k] = false;
            hadPrev_[k] = false;
            continue;
        }
        const float* drive = nullptr;
        const float gain = std::max(1e-12f, v.outputGain());
        if (coupling > 0.0f) {
            // Everyone else's bridge force in physical units (total minus this key's own share),
            // brought back into this key's output units: reciprocal coupling, independent of the
            // per-key loudness voicing.
            const float toThis = coupling * gain;
            for (int32_t n = 0; n < kBlockSize; ++n) {
                const float own = hadPrev_[k] ? prev[n] / gain : 0.0f;
                voiceDrive_[static_cast<size_t>(n)] = toThis * (physicalPrev_[static_cast<size_t>(n)] - own);
            }
            drive = voiceDrive_.data();
        }
        voiceBuf_.clear();
        v.render(voiceBuf_.data(), kBlockSize, damperEngagement_[k], damperStrength, drive);
        v.removeQuasiStatic(voiceBuf_.data(), kBlockSize);
        v.addPhantom(voiceBuf_.data(), kBlockSize, phantom);
        voiceActive_[k] = true;
        ++activeVoices_;

        std::copy(voiceBuf_.data(), voiceBuf_.data() + kBlockSize, prev);
        hadPrev_[k] = true;
        const float inv = 1.0f / gain;
        for (int32_t n = 0; n < kBlockSize; ++n) physicalNow_[static_cast<size_t>(n)] += voiceBuf_[static_cast<size_t>(n)] * inv;

        float gl = 0.0f, gr = 0.0f;
        panGains(v.pan() * width, gl, gr);
        const float* x = voiceBuf_.data();
        for (int32_t n = 0; n < kBlockSize; ++n) {
            busL_[static_cast<size_t>(n)] += gl * x[n];
            busR_[static_cast<size_t>(n)] += gr * x[n];
            bridge_[static_cast<size_t>(n)] += x[n];
        }
    }
}

void PianoInstrument::render(float* left, float* right) noexcept {
    swapInNewModels();
    updateDampers();
    enforcePolyphony();
    renderStrings();
    std::copy(bridge_.data(), bridge_.data() + kBlockSize, bridgePrev_.data());
    std::copy(physicalNow_.data(), physicalNow_.data() + kBlockSize, physicalPrev_.data());

    const auto B = static_cast<size_t>(kBlockSize);
    const float width = params_.get(ParamId::StereoWidth);
    std::fill_n(caseL_.data(), B, 0.0f);
    std::fill_n(caseR_.data(), B, 0.0f);
    noise_.process(busL_.data(), busR_.data(), bridge_.data(), caseL_.data(), caseR_.data(), kBlockSize);

    // Sympathetic resonance: open strings driven by the bridge, fed back into the bridge bus.
    const float sym = params_.get(ParamId::Sympathetic);
    const float drive = kSympatheticScale * sym * sym;
    if (drive > 0.0f) {
        for (size_t n = 0; n < B; ++n) drive_[n] = bridge_[n] * drive;
        sympathetic_.process(drive_.data(), kBlockSize, damperEngagement_, voiceActive_,
                             params_.get(ParamId::DamperStrength), busL_.data(), busR_.data(), width);
    }

    // Soundboard radiation.
    boardL_.process(busL_.data(), boardOutL_.data());
    boardR_.process(busR_.data(), boardOutR_.data());
    const float body = params_.get(ParamId::SoundboardBody);
    const float power = params_.get(ParamId::BoardPower);
    const float boardGain = body * kBoardGain * power;  // the same force moves a livelier board further
    const float directGain = (1.0f - body) * kDirectGain;
    const float caseGain = body * kCaseGain;  // bare strings have no case

    // The case, shaken by everything on the bridge, including the open strings.
    const float sizeM = params_.get(ParamId::PianoSize) * params_.get(ParamId::CaseSize);
    case_.setShape(std::sqrt(sizeM / static_cast<float>(calib::kReferenceSizeM)), params_.get(ParamId::CaseRing),
                   params_.get(ParamId::CaseWood));
    for (size_t n = 0; n < B; ++n) caseDrive_[n] = power * (busL_[n] + busR_[n]);
    case_.process(caseDrive_.data(), params_.get(ParamId::CaseLevel) / kCaseLevelUnity, caseL_.data(), caseR_.data(),
                  kBlockSize);
    for (size_t n = 0; n < B; ++n) {
        left[n] = boardGain * boardOutL_[n] + directGain * busL_[n] + caseGain * caseL_[n];
        right[n] = boardGain * boardOutR_[n] + directGain * busR_[n] + caseGain * caseR_[n];
    }

    mic_.setPosition(params_.get(ParamId::MicDistance), params_.get(ParamId::MicAngle));
    mic_.process(left, right, kBlockSize);

    quietBlocks_ = (activeVoices_ == 0 && !sustainDown_) ? quietBlocks_ + 1 : 0;
}

bool PianoInstrument::isSilent() const noexcept { return quietBlocks_ > kSilentBlocksForIdle; }

float PianoInstrument::keyLevel(int32_t key) const noexcept {
    if (key < 0 || key >= kNumKeys) return 0.0f;
    const StringVoice& v = voices_[static_cast<size_t>(key)];
    if (!v.active()) return 0.0f;
    const float db = 10.0f * std::log10(v.energy() + 1e-30f);
    return std::clamp((db - kKeyLevelFloorDb) / kKeyLevelRangeDb, 0.0f, 1.0f);
}

}  // namespace hk
