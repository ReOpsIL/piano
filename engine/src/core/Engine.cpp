/**
 * @file Engine.cpp
 * @brief Engine orchestration: events, instrument selection, room, output and monitoring.
 */
#include "core/Engine.h"
#include "hk_engine.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>

#include "core/Presets.h"
#include "dsp/Denormals.h"
#include "dsp/MathUtil.h"
#include "instruments/electric/ElectricPiano.h"
#include "instruments/organ/TonewheelOrgan.h"
#include "instruments/piano/PianoInstrument.h"

namespace hk {
namespace {
constexpr float kReverbSend = 0.8f;
constexpr float kPeakReleaseSec = 0.35f;
constexpr int32_t kMaxEventsPerBlock = 256;
}  // namespace

Engine::Engine(double sampleRate, int32_t /*maxBlockFrames*/) : fs_(sampleRate) {
    builder_ = std::make_unique<ModelBuilder>(params_, sampleRate, static_cast<size_t>(kBlockSize));
    auto piano = std::make_unique<PianoInstrument>(params_, *builder_, builder_->buildModelsNow(),
                                                   builder_->buildSoundboardNow(), sampleRate);
    piano_ = piano.get();
    instruments_[HK_INSTRUMENT_ACOUSTIC] = std::move(piano);
    instruments_[HK_INSTRUMENT_ELECTRIC] = std::make_unique<ElectricPiano>(params_, sampleRate);
    instruments_[HK_INSTRUMENT_ORGAN] = std::make_unique<TonewheelOrgan>(params_, sampleRate);

    reverb_.prepare(sampleRate);
    output_.prepare(sampleRate);
    for (AlignedBuffer* b : {&tailL_, &tailR_, &wetL_, &wetR_, &blockL_, &blockR_}) b->resize(kBlockSize);
    statGeneration_.store(piano_->models().generation);
    builder_->start();
}

Engine::~Engine() {
    builder_.reset();  // stop the worker before the instruments (and their models) go away
}

void Engine::rebuildNow() { piano_->install(builder_->buildModelsNow(), builder_->buildSoundboardNow()); }

const ModelSet& Engine::currentModels() const noexcept { return piano_->models(); }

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

bool Engine::applyPreset(int32_t index) noexcept {
    if (!hk::applyPreset(params_, index)) return false;
    presetIndex_.store(index, std::memory_order_relaxed);
    return true;
}

void Engine::onController(int32_t controller, float value) {
    switch (controller) {
        case 1:  // mod wheel: organ rotary slow/fast
            params_.set(ParamId::RotarySpeed, value >= 0.5f ? 1.0f : 0.0f);
            break;
        case 11: expression_.store(value, std::memory_order_relaxed); break;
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

void Engine::selectInstrument() noexcept {
    const int32_t wanted = std::clamp(static_cast<int32_t>(params_.get(ParamId::Instrument) + 0.5f), 0,
                                      kNumInstruments - 1);
    if (wanted == active_) return;
    // The outgoing instrument fades its notes out; held keys are handed to the new one silently
    // (they sound again only when re-struck, like switching sounds on a stage keyboard).
    instruments_[static_cast<size_t>(active_)]->allNotesOff();
    releasing_ = active_;
    active_ = wanted;
    Instrument& next = *instruments_[static_cast<size_t>(active_)];
    next.setPedal(Pedal::Sustain, pedals_[0]);
    next.setPedal(Pedal::Sostenuto, pedals_[1]);
    next.setPedal(Pedal::Soft, pedals_[2]);
    next.setExpression(expressionApplied_);
}

void Engine::processEvents() noexcept {
    Instrument& inst = *instruments_[static_cast<size_t>(active_)];
    PerformanceEvent e;
    for (int32_t i = 0; i < kMaxEventsPerBlock && events_.pop(e); ++i) {
        switch (e.type) {
            case PerformanceEvent::Type::NoteOn:
                keyHeld_[e.index] = true;
                inst.noteOn(e.index, e.value);
                break;
            case PerformanceEvent::Type::NoteOff:
                keyHeld_[e.index] = false;
                inst.noteOff(e.index);
                break;
            case PerformanceEvent::Type::Pedal:
                if (e.index < pedals_.size()) pedals_[e.index] = e.value;
                inst.setPedal(static_cast<Pedal>(e.index), e.value);
                break;
            case PerformanceEvent::Type::AllNotesOff:
                keyHeld_.fill(false);
                pedals_.fill(0.0f);
                for (auto& instrument : instruments_) instrument->allNotesOff();
                break;
        }
    }
    const float expression = expression_.load(std::memory_order_relaxed);
    if (expression != expressionApplied_) {
        expressionApplied_ = expression;
        inst.setExpression(expression);
    }
}

void Engine::renderBlock() noexcept {
    selectInstrument();
    processEvents();

    float* L = blockL_.data();
    float* R = blockR_.data();
    instruments_[static_cast<size_t>(active_)]->render(L, R);
    if (releasing_ >= 0) {
        Instrument& old = *instruments_[static_cast<size_t>(releasing_)];
        old.render(tailL_.data(), tailR_.data());
        for (int32_t n = 0; n < kBlockSize; ++n) {
            L[n] += tailL_[static_cast<size_t>(n)];
            R[n] += tailR_[static_cast<size_t>(n)];
        }
        if (old.isSilent()) releasing_ = -1;
    }
    finishBlock();
}

void Engine::finishBlock() noexcept {
    const auto B = static_cast<size_t>(kBlockSize);
    float* L = blockL_.data();
    float* R = blockR_.data();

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
    os.width = std::min(params_.get(ParamId::StereoWidth), 1.5f);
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
    statSustain_.store(pedals_[0], std::memory_order_relaxed);
    statSostenuto_.store(pedals_[1], std::memory_order_relaxed);
    statSoft_.store(pedals_[2], std::memory_order_relaxed);
    statInstrument_.store(active_, std::memory_order_relaxed);
    statGeneration_.store(piano_->models().generation, std::memory_order_relaxed);

    const Instrument& inst = *instruments_[static_cast<size_t>(active_)];
    statActiveVoices_.store(inst.activeVoices(), std::memory_order_relaxed);
    for (int32_t i = 0; i < kNumKeys; ++i) {
        const auto k = static_cast<size_t>(i);
        statKeyLevel_[k].store(inst.keyLevel(i), std::memory_order_relaxed);
        statKeyHeld_[k].store(keyHeld_[k] ? 1 : 0, std::memory_order_relaxed);
    }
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
    // Report the requested instrument immediately (the audio thread switches at the next block).
    s.instrument = std::clamp(static_cast<int32_t>(params_.get(ParamId::Instrument) + 0.5f), 0, kNumInstruments - 1);
    s.paramGeneration = params_.anyGeneration();
    s.presetIndex = presetIndex_.load(std::memory_order_relaxed);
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
