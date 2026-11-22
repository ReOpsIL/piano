/**
 * @file ModelBuilder.cpp
 * @brief Background model rebuilding.
 */
#include "core/ModelBuilder.h"

#include <chrono>

namespace hk {
namespace {
constexpr auto kPollInterval = std::chrono::milliseconds(15);
constexpr auto kDebounce = std::chrono::milliseconds(40);
}  // namespace

ModelBuilder::ModelBuilder(const ParameterStore& params, double sampleRate, size_t blockSize)
    : params_(params), sampleRate_(sampleRate), blockSize_(blockSize), hammerSim_(sampleRate) {}

ModelBuilder::~ModelBuilder() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stop_ = true;
    }
    wake_.notify_all();
    if (thread_.joinable()) thread_.join();
}

DesignParams ModelBuilder::designParams(const ParameterStore& p) noexcept {
    DesignParams d;
    d.a4Hz = p.get(ParamId::TuningA4);
    d.stretch = p.get(ParamId::Stretch);
    d.inharmonicity = p.get(ParamId::Inharmonicity);
    d.strikePoint = p.get(ParamId::StrikePoint);
    d.sizeM = p.get(ParamId::PianoSize);
    d.stringLength = p.get(ParamId::StringLength);
    d.temperament = static_cast<int32_t>(p.get(ParamId::Temperament));
    d.temperamentKey = static_cast<int32_t>(p.get(ParamId::TemperamentKey));
    d.singleStringsTop = static_cast<int32_t>(p.get(ParamId::SingleStringsTop));
    d.doubleStringsTop = static_cast<int32_t>(p.get(ParamId::DoubleStringsTop));
    d.tension = p.get(ParamId::StringTension);
    d.feltDamping = p.get(ParamId::FeltDamping);
    d.waveReturn = p.get(ParamId::WaveReturn);
    return d;
}

StringParams ModelBuilder::stringParams(const ParameterStore& p) noexcept {
    StringParams s;
    s.unisonDetuneCents = p.get(ParamId::UnisonDetune);
    s.bridgeCoupling = p.get(ParamId::BridgeCoupling) * p.get(ParamId::BoardPower);
    s.sustain = p.get(ParamId::Sustain);
    s.hfDamping = p.get(ParamId::StringHfDamping);
    s.octaveChoir = p.get(ParamId::OctaveChoir);
    s.polarization = p.get(ParamId::Polarization);
    s.reactance = p.get(ParamId::BridgeReactance);
    s.admittanceSpread = p.get(ParamId::AdmittanceSpread);
    s.hammerImbalance = p.get(ParamId::HammerImbalance);
    s.aliquot = p.get(ParamId::Aliquot);
    s.trebleVoicing = p.get(ParamId::TrebleVoicing);
    s.keyTrims = p.get(ParamId::KeyTrims);
    s.sidewaysCoupling = p.get(ParamId::SidewaysCoupling);
    s.sidewaysDetune = p.get(ParamId::SidewaysDetune);
    s.phantomSpread = p.get(ParamId::PhantomSpread);
    s.bassRelief = p.get(ParamId::BassRelief);
    s.damperCornerHz = p.get(ParamId::DamperCorner);
    s.bridgeRolloffHz = p.get(ParamId::BridgeRolloff);
    return s;
}

SoundboardParams ModelBuilder::soundboardParams(const ParameterStore& p) noexcept {
    SoundboardParams b;
    b.resonance = p.get(ParamId::SoundboardResonance);
    b.brightness = p.get(ParamId::SoundboardBrightness);
    b.sizeM = p.get(ParamId::PianoSize) * p.get(ParamId::BoardSize);
    b.fullness = p.get(ParamId::BoardFullness);
    b.onsetSec = p.get(ParamId::BoardOnset) * 1e-3;
    b.lowestModeHz = p.get(ParamId::BoardLowestMode);
    b.modeSpacingHz = p.get(ParamId::BoardModeSpacing);
    b.radiationCornerHz = p.get(ParamId::BoardRadiation);
    b.highRolloffHz = p.get(ParamId::BoardHighRolloff);
    b.dampingCornerHz = p.get(ParamId::BoardDampingCorner);
    b.lowStereoSpread = p.get(ParamId::BoardLowSpread);
    return b;
}

std::unique_ptr<ModelSet> ModelBuilder::buildModelsNow() {
    std::lock_guard<std::mutex> lock(buildMutex_);
    builtModelGeneration_ = params_.generation(ParamScope::KeyModel);
    const KeyVoicing voicing = params_.voicingSnapshot();
    DesignParams design = designParams(params_);
    design.voicing = voicing.neutral() ? nullptr : &voicing;
    auto set = buildModelSet(design, stringParams(params_), sampleRate_, hammerSim_);
    set->generation = nextModelId_++;
    return set;
}

std::unique_ptr<SoundboardResponse> ModelBuilder::buildSoundboardNow() {
    std::lock_guard<std::mutex> lock(buildMutex_);
    builtBoardGeneration_ = params_.generation(ParamScope::Soundboard);
    return buildSoundboard(soundboardParams(params_), sampleRate_, blockSize_);
}

void ModelBuilder::start() {
    thread_ = std::thread([this] { run(); });
}

void ModelBuilder::run() {
    std::unique_lock<std::mutex> lock(mutex_);
    while (!stop_) {
        wake_.wait_for(lock, kPollInterval, [this] { return stop_; });
        if (stop_) break;
        lock.unlock();

        models_.collectGarbage();
        soundboard_.collectGarbage();

        const bool modelDirty = params_.generation(ParamScope::KeyModel) != builtModelGeneration_;
        const bool boardDirty = params_.generation(ParamScope::Soundboard) != builtBoardGeneration_;
        if (modelDirty || boardDirty) {
            rebuilding_.store(true, std::memory_order_relaxed);
            // Debounce: wait until the parameters stop moving (knob drags generate bursts).
            uint32_t lastModel = 0, lastBoard = 0;
            do {
                lastModel = params_.generation(ParamScope::KeyModel);
                lastBoard = params_.generation(ParamScope::Soundboard);
                std::this_thread::sleep_for(kDebounce);
            } while (!stop_ && (lastModel != params_.generation(ParamScope::KeyModel) ||
                                lastBoard != params_.generation(ParamScope::Soundboard)));

            if (modelDirty || lastModel != builtModelGeneration_) models_.publish(buildModelsNow());
            if (boardDirty || lastBoard != builtBoardGeneration_) soundboard_.publish(buildSoundboardNow());
            rebuilding_.store(models_.hasPending() || soundboard_.hasPending(), std::memory_order_relaxed);
        } else if (rebuilding_.load(std::memory_order_relaxed)) {
            rebuilding_.store(models_.hasPending() || soundboard_.hasPending(), std::memory_order_relaxed);
        }
        lock.lock();
    }
}

}  // namespace hk
