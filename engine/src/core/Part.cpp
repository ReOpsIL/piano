/**
 * @file Part.cpp
 * @brief Instrument selection, parameter hand-over and the effects rack of one keyboard part.
 */
#include "core/Part.h"
#include "hk_engine.h"

#include <algorithm>

#include "instruments/electric/ElectricPiano.h"
#include "instruments/organ/TonewheelOrgan.h"
#include "instruments/particles/Particles.h"
#include "instruments/piano/PianoInstrument.h"
#include "instruments/synth/Synthesizer.h"

namespace hk {

Part::Part(double sampleRate) {
    const ParameterStore& acoustic = instrumentParams_[HK_INSTRUMENT_ACOUSTIC];
    builder_ = std::make_unique<ModelBuilder>(acoustic, sampleRate, static_cast<size_t>(kBlockSize));
    auto piano = std::make_unique<PianoInstrument>(acoustic, *builder_, builder_->buildModelsNow(),
                                                   builder_->buildSoundboardNow(), sampleRate);
    piano_ = piano.get();
    instruments_[HK_INSTRUMENT_ACOUSTIC] = std::move(piano);
    instruments_[HK_INSTRUMENT_ELECTRIC] =
        std::make_unique<ElectricPiano>(instrumentParams_[HK_INSTRUMENT_ELECTRIC], sampleRate);
    instruments_[HK_INSTRUMENT_ORGAN] =
        std::make_unique<TonewheelOrgan>(instrumentParams_[HK_INSTRUMENT_ORGAN], sampleRate);
    instruments_[HK_INSTRUMENT_SYNTH] =
        std::make_unique<Synthesizer>(instrumentParams_[HK_INSTRUMENT_SYNTH], sampleRate);
    instruments_[HK_INSTRUMENT_PARTICLES] =
        std::make_unique<Particles>(instrumentParams_[HK_INSTRUMENT_PARTICLES], sampleRate);

    rack_.prepare(sampleRate);
    for (AlignedBuffer* b : {&scratchL_, &scratchR_, &rackL_, &rackR_}) b->resize(kBlockSize);
    builder_->start();
}

Part::~Part() {
    builder_.reset();  // stop the worker before the instruments (and their models) go away
}

void Part::selectInstrument() noexcept {
    const int32_t wanted = std::clamp(static_cast<int32_t>(params_.get(ParamId::Instrument) + 0.5f), 0,
                                      kNumInstruments - 1);
    if (wanted == active_) return;
    // The outgoing instrument fades its notes out; held keys are handed to the new one silently
    // (they sound again only when re-struck, like switching sounds on a stage keyboard).
    active().allNotesOff();
    ringing_[static_cast<size_t>(active_)] = true;
    ringing_[static_cast<size_t>(wanted)] = false;
    active_ = wanted;
    syncedGeneration_ = params_.anyGeneration() - 1;  // the new instrument has older values
    active().setPedal(Pedal::Sustain, pedals_[0]);
    active().setPedal(Pedal::Sostenuto, pedals_[1]);
    active().setPedal(Pedal::Soft, pedals_[2]);
    active().setExpression(expression_);
}

void Part::beginBlock() noexcept {
    selectInstrument();
    const uint32_t generation = params_.anyGeneration();
    if (generation != syncedGeneration_) {
        // Read before copying: a change arriving during the copy is picked up next block.
        syncedGeneration_ = generation;
        instrumentParams_[static_cast<size_t>(active_)].copyChangedFrom(params_);
    }
}

void Part::setPedal(Pedal pedal, float value) noexcept {
    const auto index = static_cast<size_t>(pedal);
    if (index < pedals_.size()) pedals_[index] = value;
    active().setPedal(pedal, value);
}

void Part::setExpression(float value) noexcept {
    expression_ = value;
    active().setExpression(value);
}

void Part::allNotesOff() noexcept {
    pedals_.fill(0.0f);
    for (auto& instrument : instruments_) instrument->allNotesOff();
}

void Part::render(float* left, float* right) noexcept {
    const auto B = static_cast<size_t>(kBlockSize);
    std::fill_n(left, B, 0.0f);
    std::fill_n(rackL_.data(), B, 0.0f);
    std::fill_n(right, B, 0.0f);
    std::fill_n(rackR_.data(), B, 0.0f);

    for (size_t i = 0; i < instruments_.size(); ++i) {
        if (!isRendering(i)) continue;
        Instrument& instrument = *instruments_[i];
        instrument.render(scratchL_.data(), scratchR_.data());
        // The electric piano's effects are inside its own chain.
        const bool ownRack = i == HK_INSTRUMENT_ELECTRIC;
        float* targetL = ownRack ? left : rackL_.data();
        float* targetR = ownRack ? right : rackR_.data();
        for (size_t n = 0; n < B; ++n) {
            targetL[n] += scratchL_[n];
            targetR[n] += scratchR_[n];
        }
        if (static_cast<int32_t>(i) != active_ && instrument.isSilent()) ringing_[i] = false;
    }

    // A new patch without effects sends nothing more, and the repeats already in the rack ring on.
    const bool sending = active_ != HK_INSTRUMENT_ELECTRIC;
    const ParameterStore& p = instrumentParams_[static_cast<size_t>(active_)];
    EffectSettings fx;
    fx.phaser = sending ? p.get(ParamId::FxPhaser) : 0.0f;
    fx.phaserRateHz = p.get(ParamId::FxPhaserRate);
    fx.chorus = sending ? p.get(ParamId::FxChorus) : 0.0f;
    fx.chorusRateHz = p.get(ParamId::FxChorusRate);
    fx.delay = sending ? p.get(ParamId::FxDelay) : 0.0f;
    fx.delayMs = p.get(ParamId::FxDelayTime);
    fx.delayFeedback = p.get(ParamId::FxDelayFeedback);
    rack_.setSettings(fx);
    if (!rack_.idle()) {
        rack_.processPhaser(rackL_.data(), rackR_.data(), kBlockSize);
        rack_.processStereo(rackL_.data(), rackR_.data(), kBlockSize);
        if (rack_.idle()) rack_.reset();  // nothing stale left to replay when effects return
    }
    for (size_t n = 0; n < B; ++n) {
        left[n] += rackL_[n];
        right[n] += rackR_[n];
    }
}

bool Part::isSilent() const noexcept {
    if (!rack_.idle()) return false;
    for (size_t i = 0; i < instruments_.size(); ++i) {
        if (isRendering(i) && !instruments_[i]->isSilent()) return false;
    }
    return true;
}

int32_t Part::activeVoices() const noexcept {
    int32_t voices = 0;
    for (size_t i = 0; i < instruments_.size(); ++i) {
        if (isRendering(i)) voices += instruments_[i]->activeVoices();
    }
    return voices;
}

float Part::keyLevel(int32_t key) const noexcept {
    return instruments_[static_cast<size_t>(active_)]->keyLevel(key);
}

void Part::rebuildNow() {
    instrumentParams_[HK_INSTRUMENT_ACOUSTIC].copyChangedFrom(params_);
    piano_->install(builder_->buildModelsNow(), builder_->buildSoundboardNow());
}

const ModelSet& Part::models() const noexcept { return piano_->models(); }

uint32_t Part::modelGeneration() const noexcept { return piano_->models().generation; }

}  // namespace hk
