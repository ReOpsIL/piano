/**
 * @file Engine.cpp
 * @brief Engine orchestration: events, dampers, voices, buses and monitoring.
 */
#include "core/Engine.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>

#include "dsp/Denormals.h"
#include "dsp/MathUtil.h"

namespace hk {
namespace {

constexpr double kDamperLiftSec = 0.006;      ///< Dampers lift off quickly (key/pedal down).
constexpr double kSustainSmoothingSec = 0.012; ///< Mechanical inertia of the pedal.
constexpr float kSympatheticScale = 0.25f;     ///< Drive gain at sympathetic = 1 (squared knob law).
constexpr float kBoardGain = 1.0f;             ///< Soundboard IRs are energy-normalised.
constexpr float kDirectGain = 1.0f;
constexpr float kReverbSend = 0.8f;
constexpr float kPeakReleaseSec = 0.35f;
constexpr int32_t kMaxEventsPerBlock = 256;
constexpr float kKeyLevelFloorDb = -110.0f;    ///< Energy (dB) shown as level 0 on the UI.
constexpr float kKeyLevelRangeDb = 90.0f;

/** Constant-power pan gains for p in [-1, 1]. */
inline void panGains(float p, float& gl, float& gr) noexcept {
    p = std::clamp(p, -1.0f, 1.0f);
    gl = std::sqrt(0.5f * (1.0f - p));
    gr = std::sqrt(0.5f * (1.0f + p));
}

}  // namespace

Engine::Engine(double sampleRate, int32_t /*maxBlockFrames*/) : fs_(sampleRate), hammer_(sampleRate) {
    builder_ = std::make_unique<ModelBuilder>(params_, sampleRate, static_cast<size_t>(kBlockSize));
    models_ = builder_->buildModelsNow().release();
    soundboard_ = builder_->buildSoundboardNow().release();

    for (StringVoice& v : voices_) v.prepare(sampleRate);
    sympathetic_.prepare();
    sympathetic_.setModel(*models_);
    noise_.prepare(sampleRate);

    const size_t maxPartitions = (maxSoundboardLength(sampleRate) + kBlockSize - 1) / kBlockSize;
    boardL_.prepare(kBlockSize, maxPartitions);
    boardR_.prepare(kBlockSize, maxPartitions);
    boardL_.setKernel(soundboard_->left.get());
    boardR_.setKernel(soundboard_->right.get());
    reverb_.prepare(sampleRate);
    output_.prepare(sampleRate);

    for (AlignedBuffer* b : {&voiceBuf_, &busL_, &busR_, &bridge_, &drive_, &boardOutL_, &boardOutR_, &wetL_,
                             &wetR_, &blockL_, &blockR_}) {
        b->resize(kBlockSize);
    }

    for (int32_t k = 0; k < kNumKeys; ++k) {
        const float rest = models_->keys[static_cast<size_t>(k)].design.hasDamper ? 1.0f : 0.0f;
        damperTarget_[static_cast<size_t>(k)] = rest;
        damperEngagement_[static_cast<size_t>(k)] = rest;
    }
    statGeneration_.store(models_->generation);
    builder_->start();
}

Engine::~Engine() {
    builder_.reset();  // stops the worker (and frees anything it still holds) first
    delete models_;
    delete soundboard_;
}

void Engine::rebuildNow() {
    auto models = builder_->buildModelsNow();
    auto board = builder_->buildSoundboardNow();
    delete models_;
    models_ = models.release();
    delete soundboard_;
    soundboard_ = board.release();
    sympathetic_.setModel(*models_);
    boardL_.setKernel(soundboard_->left.get());
    boardR_.setKernel(soundboard_->right.get());
    statGeneration_.store(models_->generation, std::memory_order_relaxed);
}

// ---------------------------------------------------------------------------------------------
// Control-thread API
// ---------------------------------------------------------------------------------------------

void Engine::pushEvent(const PerformanceEvent& e) noexcept { events_.push(e); }

void Engine::noteOn(int32_t midi, float velocity) noexcept {
    if (midi < 21 || midi > 108) return;
    if (!(velocity > 0.0f)) {
        noteOff(midi);
        return;
    }
    pushEvent({PerformanceEvent::Type::NoteOn, static_cast<uint8_t>(midi - 21), std::min(velocity, 1.0f)});
}

void Engine::noteOff(int32_t midi) noexcept {
    if (midi < 21 || midi > 108) return;
    pushEvent({PerformanceEvent::Type::NoteOff, static_cast<uint8_t>(midi - 21), 0.0f});
}

void Engine::setPedal(Pedal pedal, float value) noexcept {
    if (!std::isfinite(value)) return;
    pushEvent({PerformanceEvent::Type::Pedal, static_cast<uint8_t>(pedal), std::clamp(value, 0.0f, 1.0f)});
}

void Engine::allNotesOff() noexcept { pushEvent({PerformanceEvent::Type::AllNotesOff, 0, 0.0f}); }

void Engine::sendMidi(const uint8_t* bytes, int32_t length) noexcept { parseMidi(bytes, length, *this); }

void Engine::onController(int32_t controller, float value) {
    switch (controller) {
        case 64: setPedal(Pedal::Sustain, value); break;
        case 66: setPedal(Pedal::Sostenuto, value); break;
        case 67: setPedal(Pedal::Soft, value); break;
        case 120:
        case 123: allNotesOff(); break;
        default: break;
    }
}

// ---------------------------------------------------------------------------------------------
// Audio thread
// ---------------------------------------------------------------------------------------------

void Engine::render(float* left, float* right, int32_t frames) noexcept {
    ScopedFlushDenormals ftz;
    const auto start = std::chrono::steady_clock::now();

    int32_t written = 0;
    while (written < frames) {
        if (fifoPos_ >= kBlockSize) {
            renderBlock();
            fifoPos_ = 0;
        }
        const int32_t n = std::min(frames - written, kBlockSize - fifoPos_);
        std::memcpy(left + written, blockL_.data() + fifoPos_, static_cast<size_t>(n) * sizeof(float));
        std::memcpy(right + written, blockR_.data() + fifoPos_, static_cast<size_t>(n) * sizeof(float));
        fifoPos_ += n;
        written += n;
    }

    const std::chrono::duration<float> elapsed = std::chrono::steady_clock::now() - start;
    publishMonitoring(elapsed.count(), frames);
}

void Engine::renderBlock() noexcept {
    swapInNewModels();
    processEvents();
    updateDampers();
    enforcePolyphony();
    renderStrings();
    mixAndFinish();
}

void Engine::swapInNewModels() noexcept {
    if (ModelSet* fresh = builder_->models().acquire()) {
        builder_->models().retire(models_);
        models_ = fresh;
        sympathetic_.setModel(*models_);
        statGeneration_.store(models_->generation, std::memory_order_relaxed);
    }
    if (SoundboardResponse* board = builder_->soundboard().acquire()) {
        builder_->soundboard().retire(soundboard_);
        soundboard_ = board;
        boardL_.setKernel(soundboard_->left.get());
        boardR_.setKernel(soundboard_->right.get());
    }
}

void Engine::processEvents() noexcept {
    PerformanceEvent e;
    for (int32_t i = 0; i < kMaxEventsPerBlock && events_.pop(e); ++i) {
        switch (e.type) {
            case PerformanceEvent::Type::NoteOn: handleNoteOn(e.index, e.value); break;
            case PerformanceEvent::Type::NoteOff: handleNoteOff(e.index); break;
            case PerformanceEvent::Type::Pedal: handlePedal(static_cast<Pedal>(e.index), e.value); break;
            case PerformanceEvent::Type::AllNotesOff: handleAllNotesOff(); break;
        }
    }
}

void Engine::handleNoteOn(int32_t key, float velocity) noexcept {
    if (key < 0 || key >= kNumKeys) return;
    const auto k = static_cast<size_t>(key);
    keyHeld_[k] = true;
    damperEngagement_[k] = 0.0f;  // the damper is lifted before the hammer reaches the string
    damperTarget_[k] = 0.0f;

    const KeyModel& model = models_->keys[k];
    const int32_t strings = model.design.stringCount;
    const float unaCorda = strings > 1 ? soft_ : 0.0f;

    HammerStrike strike;
    strike.speed = velocityToHammerSpeed(velocity, params_.get(ParamId::VelocityCurve));
    // Hardness knob: +-0.8 decades of felt stiffness. The una corda shift also brings
    // less-compacted felt into play, so it softens the strike a little.
    strike.stiffnessScale = std::pow(10.0, (params_.get(ParamId::HammerHardness) - 0.5) * 1.6) *
                            (1.0 - 0.35 * soft_);
    strike.exponentOffset = (params_.get(ParamId::HammerHardening) - 0.5) * 0.8;
    strike.massScale = params_.get(ParamId::HammerMass);
    strike.struckStrings = static_cast<double>(strings) - unaCorda;

    hammer_.simulate(model.design, strike, pulse_);
    voices_[k].strike(model, pulse_, unaCorda, models_->generation);
    noise_.triggerKnock(static_cast<float>(model.design.pan), velocity, params_.get(ParamId::HammerKnock));
}

void Engine::handleNoteOff(int32_t key) noexcept {
    if (key < 0 || key >= kNumKeys) return;
    keyHeld_[static_cast<size_t>(key)] = false;
}

void Engine::handlePedal(Pedal pedal, float value) noexcept {
    const float mechanics = params_.get(ParamId::MechanicalNoise);
    switch (pedal) {
        case Pedal::Sustain:
            sustainTarget_ = value;
            // Hysteresis so a noisy continuous pedal does not chatter.
            if (!sustainDown_ && value > 0.55f) {
                sustainDown_ = true;
                noise_.triggerPedal(true, mechanics);
            } else if (sustainDown_ && value < 0.45f) {
                sustainDown_ = false;
                noise_.triggerPedal(false, mechanics);
            }
            break;
        case Pedal::Sostenuto:
            if (value > 0.5f && sostenuto_ <= 0.5f) {
                // Latch the dampers of the keys that are down right now.
                for (int32_t k = 0; k < kNumKeys; ++k) sostenutoLatched_[static_cast<size_t>(k)] = keyHeld_[static_cast<size_t>(k)];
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

void Engine::handleAllNotesOff() noexcept {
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
}

void Engine::updateDampers() noexcept {
    const float block = static_cast<float>(kBlockSize);
    const float sustainCoeff = onePoleCoefficient(kSustainSmoothingSec, fs_ / kBlockSize);
    sustain_ = sustainTarget_ + sustainCoeff * (sustain_ - sustainTarget_);

    // Half-pedalling: dampers start to lift around 12% travel and are clear at ~65%.
    const float pedalLift = smoothstep(0.12f, 0.65f, sustain_);
    const float liftStep = block / static_cast<float>(kDamperLiftSec * fs_);
    const float fallStep = block / (std::max(1.0f, params_.get(ParamId::DamperTime)) * 1e-3f * static_cast<float>(fs_));
    const float mechanics = params_.get(ParamId::MechanicalNoise);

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

void Engine::enforcePolyphony() noexcept {
    const auto limit = static_cast<int32_t>(params_.get(ParamId::Polyphony));
    int32_t count = 0;
    for (const StringVoice& v : voices_) count += (v.active() && !v.killing()) ? 1 : 0;

    while (count > limit) {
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
        --count;
    }
}

void Engine::renderStrings() noexcept {
    busL_.clear();
    busR_.clear();
    bridge_.clear();
    const float width = params_.get(ParamId::StereoWidth);
    const float damperStrength = params_.get(ParamId::DamperStrength);

    for (int32_t i = 0; i < kNumKeys; ++i) {
        const auto k = static_cast<size_t>(i);
        StringVoice& v = voices_[k];
        if (!v.active()) {
            voiceActive_[k] = false;
            continue;
        }
        voiceBuf_.clear();
        v.render(voiceBuf_.data(), kBlockSize, damperEngagement_[k], damperStrength);
        voiceActive_[k] = true;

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

void Engine::mixAndFinish() noexcept {
    const auto B = static_cast<size_t>(kBlockSize);
    const float width = params_.get(ParamId::StereoWidth);

    noise_.process(busL_.data(), busR_.data(), bridge_.data(), kBlockSize);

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
    const float boardGain = body * kBoardGain;
    const float directGain = (1.0f - body) * kDirectGain;
    float* L = blockL_.data();
    float* R = blockR_.data();
    for (size_t n = 0; n < B; ++n) {
        L[n] = boardGain * boardOutL_[n] + directGain * busL_[n];
        R[n] = boardGain * boardOutR_[n] + directGain * busR_[n];
    }

    // Room.
    const float mix = params_.get(ParamId::ReverbMix);
    ReverbSettings rs;
    rs.size = params_.get(ParamId::ReverbSize);
    rs.decaySec = params_.get(ParamId::ReverbDecay);
    rs.damping = params_.get(ParamId::ReverbDamping);
    rs.predelayMs = params_.get(ParamId::ReverbPredelay);
    reverb_.setSettings(rs);
    reverb_.process(L, R, wetL_.data(), wetR_.data(), B);
    const float wet = mix * kReverbSend;
    const float dry = 1.0f - 0.35f * mix;  // keep perceived loudness roughly constant
    for (size_t n = 0; n < B; ++n) {
        L[n] = dry * L[n] + wet * wetL_[n];
        R[n] = dry * R[n] + wet * wetR_[n];
    }

    OutputSettings os;
    os.toneDb = params_.get(ParamId::Tone);
    os.width = std::min(width, 1.5f);
    os.volumeDb = params_.get(ParamId::Volume);
    output_.setSettings(os);
    output_.process(L, R, kBlockSize);

    // Meters and scope.
    float blockPeakL = 0.0f, blockPeakR = 0.0f;
    uint32_t w = scopeWrite_.load(std::memory_order_relaxed);
    for (size_t n = 0; n < B; ++n) {
        blockPeakL = std::max(blockPeakL, std::abs(L[n]));
        blockPeakR = std::max(blockPeakR, std::abs(R[n]));
        scope_[w % kScopeCapacity] = 0.5f * (L[n] + R[n]);
        ++w;
    }
    scopeWrite_.store(w, std::memory_order_release);
    const float release = std::exp(-static_cast<float>(B) / (kPeakReleaseSec * static_cast<float>(fs_)));
    peakL_ = std::max(blockPeakL, peakL_ * release);
    peakR_ = std::max(blockPeakR, peakR_ * release);
}

void Engine::publishMonitoring(float renderSeconds, int32_t frames) noexcept {
    const float load = renderSeconds * static_cast<float>(fs_) / static_cast<float>(std::max(1, frames));
    cpuSmoothed_ = 0.92f * cpuSmoothed_ + 0.08f * load;
    statCpu_.store(cpuSmoothed_, std::memory_order_relaxed);
    statPeakL_.store(peakL_, std::memory_order_relaxed);
    statPeakR_.store(peakR_, std::memory_order_relaxed);
    statSustain_.store(sustain_, std::memory_order_relaxed);
    statSostenuto_.store(sostenuto_, std::memory_order_relaxed);
    statSoft_.store(soft_, std::memory_order_relaxed);

    int32_t active = 0;
    for (int32_t i = 0; i < kNumKeys; ++i) {
        const auto k = static_cast<size_t>(i);
        const StringVoice& v = voices_[k];
        float level = 0.0f;
        if (v.active()) {
            ++active;
            const float db = 10.0f * std::log10(v.energy() + 1e-30f);
            level = std::clamp((db - kKeyLevelFloorDb) / kKeyLevelRangeDb, 0.0f, 1.0f);
        }
        statKeyLevel_[k].store(level, std::memory_order_relaxed);
        statKeyHeld_[k].store(keyHeld_[k] ? 1 : 0, std::memory_order_relaxed);
    }
    statActiveVoices_.store(active, std::memory_order_relaxed);
}

// ---------------------------------------------------------------------------------------------
// Monitoring (any thread)
// ---------------------------------------------------------------------------------------------

EngineStatus Engine::status() const noexcept {
    EngineStatus s;
    s.activeVoices = statActiveVoices_.load(std::memory_order_relaxed);
    s.cpuLoad = statCpu_.load(std::memory_order_relaxed);
    s.peakLeft = statPeakL_.load(std::memory_order_relaxed);
    s.peakRight = statPeakR_.load(std::memory_order_relaxed);
    s.sustain = statSustain_.load(std::memory_order_relaxed);
    s.sostenuto = statSostenuto_.load(std::memory_order_relaxed);
    s.soft = statSoft_.load(std::memory_order_relaxed);
    s.modelGeneration = statGeneration_.load(std::memory_order_relaxed);
    s.rebuilding = builder_->rebuilding();
    s.sampleRate = fs_;
    return s;
}

int32_t Engine::keyStates(float* levels, uint8_t* held, int32_t count) const noexcept {
    const int32_t n = std::clamp(count, 0, kNumKeys);
    for (int32_t i = 0; i < n; ++i) {
        if (levels) levels[i] = statKeyLevel_[static_cast<size_t>(i)].load(std::memory_order_relaxed);
        if (held) held[i] = statKeyHeld_[static_cast<size_t>(i)].load(std::memory_order_relaxed);
    }
    return n;
}

int32_t Engine::readScope(float* out, int32_t count) const noexcept {
    if (out == nullptr) return 0;
    const int32_t n = std::clamp(count, 0, kScopeCapacity);
    const uint32_t end = scopeWrite_.load(std::memory_order_acquire);
    const uint32_t start = end - static_cast<uint32_t>(n);
    // Lock-free snapshot; a sample being overwritten concurrently only affects visuals.
    for (int32_t i = 0; i < n; ++i) out[i] = scope_[(start + static_cast<uint32_t>(i)) % kScopeCapacity];
    return n;
}

}  // namespace hk
