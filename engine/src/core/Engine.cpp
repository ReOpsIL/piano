/**
 * @file Engine.cpp
 * @brief Engine orchestration: events, key routing, part mixing, room, output and monitoring.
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

namespace hk {
namespace {

constexpr float kBinauralLevel = 0.025f;  ///< Peak of each ear's tone: about -35 dB, under the music.
constexpr float kReverbSend = 0.8f;
constexpr float kPeakReleaseSec = 0.35f;
constexpr int32_t kMaxEventsPerBlock = 256;
constexpr int32_t kDefaultSplitMidi = 60;     ///< Lower ends just below middle C.
constexpr int32_t kDefaultPedalTopMidi = 47;  ///< Pedal covers the bottom of the keyboard.
constexpr int32_t kMorphController = 16;      ///< MIDI CC 16 (general purpose 1).
constexpr float kMicRoomSend = 1.5f;           ///< Extra room send with the microphone at its furthest.
constexpr int32_t kLiveParticleSource = 5;    ///< The Live choice of Particles Source.
constexpr float kPeakLoadReleaseSec = 1.0f;   ///< How long the meter's peak mark takes to fall away.
constexpr float kGuardLoad = 0.85f;           ///< Share of the deadline at which voices start to go.
constexpr int32_t kGuardCooldownCallbacks = 8;///< About 40 ms between steps at 256 frames.
constexpr int32_t kGuardShedShare = 8;        ///< Each step takes this fraction (1/n) of a part's voices.

/** Linear ramp of a stereo gain across one block, removing zipper noise from level changes. */
void applyGain(float* left, float* right, float& gainL, float& gainR, float targetL, float targetR) noexcept {
    if (gainL == 1.0f && gainR == 1.0f && targetL == 1.0f && targetR == 1.0f) return;
    const float stepL = (targetL - gainL) / static_cast<float>(kBlockSize);
    const float stepR = (targetR - gainR) / static_cast<float>(kBlockSize);
    for (int32_t n = 0; n < kBlockSize; ++n) {
        left[n] *= gainL + stepL * static_cast<float>(n + 1);
        right[n] *= gainR + stepR * static_cast<float>(n + 1);
    }
    gainL = targetL;
    gainR = targetR;
}
}  // namespace

Engine::Engine(double sampleRate, int32_t /*maxBlockFrames*/)
    : fs_(sampleRate), looper_(std::make_unique<Looper>(sampleRate)), live_(sampleRate) {
    for (auto& part : channelPart_) part.store(-1, std::memory_order_relaxed);
    resetLayout();
    main_ = &ensurePart(HK_PART_MAIN);
    ambience_.prepare(sampleRate);
    binaural_.prepare(sampleRate);
    metronome_.prepare(sampleRate);
    reverb_.prepare(sampleRate);
    dreamReverb_.prepare(sampleRate);
    output_.prepare(sampleRate);
    for (AlignedBuffer* b : {&sendL_, &sendR_, &wetL_, &wetR_, &blockL_, &blockR_, &liveL_, &liveR_, &sendExtraL_, &sendExtraR_,
                             &dreamL_, &dreamR_, &dreamSendL_, &dreamSendR_, &dreamWetL_, &dreamWetR_, &dreamExtraL_,
                             &dreamExtraR_}) {
        b->resize(kBlockSize);
    }
    for (size_t p = 0; p < partL_.size(); ++p) {
        partL_[p].resize(kBlockSize);
        partR_[p].resize(kBlockSize);
    }
    for (PartRoute& route : routes_) route.sounding.fill(-1);
    statGeneration_.store(main_->modelGeneration());
}

Engine::~Engine() {
    delete sequence_;
    delete bandChart_;
}

void Engine::rebuildNow() {
    for (auto& part : owned_) {
        if (part) part->rebuildNow();
    }
}

const ModelSet& Engine::currentModels() const noexcept { return main_->models(); }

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

void Engine::onNoteOn(int32_t channel, int32_t note, float velocity) {
    const int32_t part = channelPart(channel);
    if (part < 0) {
        noteOn(note, velocity);
        return;
    }
    if (note < 21 || note > 108) return;
    if (!(velocity > 0.0f)) {
        onNoteOff(channel, note);
        return;
    }
    PerformanceEvent e{PerformanceEvent::Type::NoteOn, static_cast<uint8_t>(note - 21), std::min(velocity, 1.0f)};
    e.keyboard = static_cast<uint8_t>(part + 1);
    pushEvent(e);
}

void Engine::onNoteOff(int32_t channel, int32_t note) {
    const int32_t part = channelPart(channel);
    if (part < 0) {
        noteOff(note);
        return;
    }
    if (note < 21 || note > 108) return;
    PerformanceEvent e{PerformanceEvent::Type::NoteOff, static_cast<uint8_t>(note - 21), 0.0f};
    e.keyboard = static_cast<uint8_t>(part + 1);
    pushEvent(e);
}

void Engine::onPitchBend(int32_t channel, float value) {
    if (!std::isfinite(value)) return;
    PerformanceEvent e{PerformanceEvent::Type::PitchBend, 0, std::clamp(value, -1.0f, 1.0f)};
    const int32_t part = channelPart(channel);
    if (part >= 0) e.keyboard = static_cast<uint8_t>(part + 1);
    pushEvent(e);
}

void Engine::bendParts(const PerformanceEvent& e) noexcept {
    uint8_t lsb = 0, msb = 0;
    pitchBendBytes(e.value, lsb, msb);
    capture_.addMidi(0xE0, lsb, msb);
    for (size_t p = 0; p < kNumKeyboardParts; ++p) {
        const bool own = ownKeyboard_[p].load(std::memory_order_relaxed);
        const bool mine = e.keyboard != 0 ? p == static_cast<size_t>(e.keyboard - 1) : !own;
        // Every built part, live or not, so one turned on mid-bend starts where the wheel is.
        if (mine && routes_[p].part != nullptr) routes_[p].part->setPitchBend(e.value);
    }
}

bool Engine::setChannelPart(int32_t channel, int32_t part) noexcept {
    if (channel < 0 || channel >= static_cast<int32_t>(channelPart_.size())) return false;
    if (part < -1 || part >= kNumKeyboardParts) return false;
    if (channelPart_[static_cast<size_t>(channel)].exchange(static_cast<int8_t>(part), std::memory_order_relaxed) == part) {
        return true;
    }
    for (size_t p = 0; p < ownKeyboard_.size(); ++p) {
        bool owned = false;
        for (const auto& c : channelPart_) owned = owned || c.load(std::memory_order_relaxed) == static_cast<int8_t>(p);
        ownKeyboard_[p].store(owned, std::memory_order_relaxed);
    }
    // A key held across the change would be released by the other keyboard's route, or never.
    allNotesOff();
    return true;
}

int32_t Engine::channelPart(int32_t channel) const noexcept {
    if (channel < 0 || channel >= static_cast<int32_t>(channelPart_.size())) return -1;
    return channelPart_[static_cast<size_t>(channel)].load(std::memory_order_relaxed);
}

void Engine::setPedal(Pedal pedal, float value) noexcept {
    if (!std::isfinite(value)) return;
    pushEvent({PerformanceEvent::Type::Pedal, static_cast<uint8_t>(pedal), std::clamp(value, 0.0f, 1.0f)});
}

void Engine::allNotesOff() noexcept { pushEvent({PerformanceEvent::Type::AllNotesOff, 0, 0.0f}); }

void Engine::sendMidi(const uint8_t* bytes, int32_t length) noexcept { parseMidi(bytes, length, *this); }

bool Engine::applyPreset(int32_t index) {
    if (!hk::applyPreset(main_->params(), index)) return false;
    resetLayout();
    controls_[HK_PART_MAIN].presetIndex.store(index, std::memory_order_relaxed);
    presetIndex_.store(index, std::memory_order_relaxed);

    for (const PresetLayer& layer : factoryPresets()[static_cast<size_t>(index)].layers) {
        if (!applyPartPreset(layer.part, findPreset(layer.preset))) continue;
        PartSettings s = partSettings(layer.part);
        s.enabled = true;
        s.levelDb = layer.levelDb;
        s.pan = layer.pan;
        s.transpose = layer.transpose;
        if (layer.keyHigh != 0) s.keyHigh = layer.keyHigh;
        setPart(layer.part, s);
        // A split: the stacked parts play above it.
        if (layer.part == HK_PART_LOWER) {
            for (const int32_t above : {HK_PART_MAIN, HK_PART_COUPLED}) {
                PartSettings upper = partSettings(above);
                upper.keyLow = s.keyHigh + 1;
                setPart(above, upper);
            }
        }
    }
    return true;
}

void Engine::resetParams() noexcept {
    main_->params().resetToDefaults();
    resetLayout();
    presetIndex_.store(-1, std::memory_order_relaxed);
}

void Engine::resetLayout() noexcept {
    // The band's parts stay as they are, so a change of patch does not stop the band.
    for (size_t p = 0; p < kNumKeyboardParts; ++p) {
        PartControl& c = controls_[p];
        c.enabled.store(p == HK_PART_MAIN, std::memory_order_relaxed);
        c.levelDb.store(0.0f, std::memory_order_relaxed);
        c.pan.store(0.0f, std::memory_order_relaxed);
        c.transpose.store(0, std::memory_order_relaxed);
        c.keyLow.store(HK_FIRST_KEY, std::memory_order_relaxed);
        c.keyHigh.store(HK_LAST_KEY, std::memory_order_relaxed);
        c.velocityLow.store(1, std::memory_order_relaxed);
        c.velocityHigh.store(127, std::memory_order_relaxed);
        c.receivePedals.store(true, std::memory_order_relaxed);
        c.lowNotePriority.store(false, std::memory_order_relaxed);
        c.presetIndex.store(-1, std::memory_order_relaxed);
    }
    controls_[HK_PART_LOWER].keyHigh.store(kDefaultSplitMidi - 1, std::memory_order_relaxed);
    controls_[HK_PART_PEDAL].keyHigh.store(kDefaultPedalTopMidi, std::memory_order_relaxed);
    controls_[HK_PART_PEDAL].lowNotePriority.store(true, std::memory_order_relaxed);
    controls_[HK_PART_PEDAL].receivePedals.store(false, std::memory_order_relaxed);
    morph_.store(kMorphBoth, std::memory_order_relaxed);
}

Part& Engine::ensurePart(int32_t part) {
    const std::lock_guard<std::mutex> lock(partMutex_);
    auto& slot = owned_[static_cast<size_t>(part)];
    if (!slot) {
        slot = std::make_unique<Part>(fs_);
        slot->setLiveBuffer(&live_);
        parts_[static_cast<size_t>(part)].store(slot.get(), std::memory_order_release);
    }
    return *slot;
}

bool Engine::setPart(int32_t part, const PartSettings& s) {
    if (part < 0 || part >= kNumParts) return false;
    const bool enabled = part == HK_PART_MAIN || s.enabled;
    if (enabled) ensurePart(part);
    PartControl& c = controls_[static_cast<size_t>(part)];
    c.levelDb.store(std::clamp(s.levelDb, -60.0f, 6.0f), std::memory_order_relaxed);
    c.pan.store(std::clamp(s.pan, -1.0f, 1.0f), std::memory_order_relaxed);
    c.transpose.store(std::clamp(s.transpose, -48, 48), std::memory_order_relaxed);
    c.keyLow.store(std::clamp(s.keyLow, HK_FIRST_KEY, HK_LAST_KEY), std::memory_order_relaxed);
    c.keyHigh.store(std::clamp(s.keyHigh, HK_FIRST_KEY, HK_LAST_KEY), std::memory_order_relaxed);
    c.velocityLow.store(std::clamp(s.velocityLow, 1, 127), std::memory_order_relaxed);
    c.velocityHigh.store(std::clamp(s.velocityHigh, 1, 127), std::memory_order_relaxed);
    c.receivePedals.store(s.receivePedals, std::memory_order_relaxed);
    // Main is the instrument itself: one setting must never be able to stop it playing chords.
    c.lowNotePriority.store(s.lowNotePriority && part != HK_PART_MAIN, std::memory_order_relaxed);
    c.enabled.store(enabled, std::memory_order_release);  // last, so a new part starts complete
    return true;
}

PartSettings Engine::partSettings(int32_t part) const noexcept {
    PartSettings s;
    if (part < 0 || part >= kNumParts) return s;
    const PartControl& c = controls_[static_cast<size_t>(part)];
    s.enabled = c.enabled.load(std::memory_order_relaxed);
    s.levelDb = c.levelDb.load(std::memory_order_relaxed);
    s.pan = c.pan.load(std::memory_order_relaxed);
    s.transpose = c.transpose.load(std::memory_order_relaxed);
    s.keyLow = c.keyLow.load(std::memory_order_relaxed);
    s.keyHigh = c.keyHigh.load(std::memory_order_relaxed);
    s.velocityLow = c.velocityLow.load(std::memory_order_relaxed);
    s.velocityHigh = c.velocityHigh.load(std::memory_order_relaxed);
    s.receivePedals = c.receivePedals.load(std::memory_order_relaxed);
    s.lowNotePriority = c.lowNotePriority.load(std::memory_order_relaxed);
    return s;
}

PartStatus Engine::partStatus(int32_t part) const noexcept {
    PartStatus s;
    if (part < 0 || part >= kNumParts) return s;
    const auto p = static_cast<size_t>(part);
    s.activeVoices = statPartVoices_[p].load(std::memory_order_relaxed);
    s.presetIndex = controls_[p].presetIndex.load(std::memory_order_relaxed);
    s.instrument = std::clamp(static_cast<int32_t>(partParam(part, ParamId::Instrument) + 0.5f), 0,
                              kNumInstruments - 1);
    if (const Part* built = parts_[p].load(std::memory_order_acquire)) s.rebuilding = built->rebuilding();
    return s;
}

ParameterStore* Engine::partParams(int32_t part) {
    if (part < 0 || part >= kNumParts) return nullptr;
    return &ensurePart(part).params();
}

const ParameterStore* Engine::builtPartParams(int32_t part) const noexcept {
    if (part < 0 || part >= kNumParts) return nullptr;
    const Part* built = parts_[static_cast<size_t>(part)].load(std::memory_order_acquire);
    return built != nullptr ? &built->params() : nullptr;
}

float Engine::partParam(int32_t part, ParamId id) const noexcept {
    if (part < 0 || part >= kNumParts) return paramSpec(id).defaultValue;
    const Part* built = parts_[static_cast<size_t>(part)].load(std::memory_order_acquire);
    return built != nullptr ? built->params().get(id) : paramSpec(id).defaultValue;
}

bool Engine::applyPartPreset(int32_t part, int32_t index) {
    ParameterStore* store = partParams(part);
    if (store == nullptr || !hk::applyPreset(*store, index)) return false;
    controls_[static_cast<size_t>(part)].presetIndex.store(index, std::memory_order_relaxed);
    if (part == HK_PART_MAIN) presetIndex_.store(index, std::memory_order_relaxed);
    if (part >= kNumKeyboardParts) dreamOwnsParts_ = false;  // the band's sounds are chosen again
    return true;
}

bool Engine::setBandChart(std::string_view text, int32_t transpose) {
    auto chart = std::make_unique<BandChart>();
    if (!parseChart(text, transpose, *chart)) return false;
    bandChartText_ = chartText(*chart);
    bandBars_.store(chart->bars, std::memory_order_relaxed);
    bandExchange_.publish(std::move(chart));
    bandExchange_.collectGarbage();
    return true;
}

std::string Engine::bandChart() const { return bandChartText_; }

void Engine::setBandSettings(const BandSettings& settings, float tempo) noexcept {
    const auto styles = bandStyles();
    bandStyle_.store(std::clamp(settings.style, 0, static_cast<int32_t>(styles.size()) - 1), std::memory_order_relaxed);
    if (std::isfinite(tempo)) bandTempo_.store(std::clamp(tempo, 40.0f, 300.0f), std::memory_order_relaxed);
    bandSwing_.store(settings.swing, std::memory_order_relaxed);
    bandBusy_.store(std::clamp(settings.busy, 0.0f, 1.0f), std::memory_order_relaxed);
    bandFeel_.store(std::clamp(settings.feel, 0.0f, 1.0f), std::memory_order_relaxed);
    bandSplit_.store(settings.splitMidi, std::memory_order_relaxed);
    bandFollow_.store(settings.followLeftHand, std::memory_order_relaxed);
    bandMuted_.store(settings.muted, std::memory_order_relaxed);
    bandLoopFirst_.store(settings.loopFirst, std::memory_order_relaxed);
    bandLoopLast_.store(settings.loopLast, std::memory_order_relaxed);
    bandCountIn_.store(std::clamp(settings.countIn, 0, 4), std::memory_order_relaxed);
    bandChoruses_.store(std::max(settings.choruses, 0), std::memory_order_relaxed);
    bandCompVoicing_.store(std::clamp(static_cast<int32_t>(settings.compVoicing), 0, static_cast<int32_t>(CompVoicing::Count) - 1),
                           std::memory_order_relaxed);
    bandCompRhythm_.store(std::clamp(static_cast<int32_t>(settings.compRhythm), 0, static_cast<int32_t>(CompRhythm::Count) - 1),
                          std::memory_order_relaxed);
    bandIntro_.store(std::clamp(settings.intro, 0, 1), std::memory_order_relaxed);
    bandEnding_.store(std::clamp(settings.ending, 0, 1), std::memory_order_relaxed);
    bandLead_.store(std::clamp(static_cast<int32_t>(settings.lead), 0, static_cast<int32_t>(LeadMode::Count) - 1),
                    std::memory_order_relaxed);
    bandSeed_.store(settings.seed, std::memory_order_relaxed);
}

void Engine::playBand() {
    if (bandBars_.load(std::memory_order_relaxed) == 0) {
        setBandChart(bandProgressions()[0].chart, 0);
    }
    const BandStyle& style = bandStyles()[static_cast<size_t>(bandStyle_.load(std::memory_order_relaxed))];
    const bool dreamOwns = dreamOwnsParts_;
    const std::array<const char*, Band::kPlayers> sounds = {style.guitarPreset, style.bassPreset, style.drumPreset, style.keysPreset};
    for (int32_t player = 0; player < Band::kPlayers; ++player) {
        const int32_t part = kNumKeyboardParts + player;
        PartSettings s = partSettings(part);
        s.enabled = true;
        s.receivePedals = false;
        setPart(part, s);
        if (dreamOwns || controls_[static_cast<size_t>(part)].presetIndex.load(std::memory_order_relaxed) < 0) {
            applyPartPreset(part, findPreset(sounds[static_cast<size_t>(player)]));
        }
    }
    bandPartsWanted_.store((1u << Band::kPlayers) - 1u, std::memory_order_release);
    bandCommand_.store(kBandPlay, std::memory_order_release);
}

void Engine::setDreamSettings(int32_t mood, const DreamSettings& settings, uint32_t seed, float a4Hz,
                              float beatHz) noexcept {
    dreamMood_.store(std::clamp(mood, 0, static_cast<int32_t>(dreamMoods().size()) - 1), std::memory_order_relaxed);
    const int32_t key = std::clamp(settings.key, 0, 11);
    const bool newKey = key != dreamKey_.exchange(key, std::memory_order_relaxed);
    dreamScale_.store(std::clamp(settings.scale, 0, static_cast<int32_t>(dreamScales().size()) - 1), std::memory_order_relaxed);
    if (std::isfinite(settings.density)) dreamDensity_.store(std::clamp(settings.density, 0.0f, 1.0f), std::memory_order_relaxed);
    if (std::isfinite(settings.minutes)) dreamMinutes_.store(std::max(settings.minutes, 0.0f), std::memory_order_relaxed);
    dreamSeed_.store(seed, std::memory_order_relaxed);
    dreamListen_.store(settings.listen, std::memory_order_relaxed);
    if (std::isfinite(beatHz)) dreamBeat_.store(std::clamp(beatHz, 0.0f, 40.0f), std::memory_order_relaxed);
    if (std::isfinite(a4Hz)) {
        const float a4 = std::clamp(a4Hz, 415.0f, 466.0f);
        const bool newA4 = a4 != dreamA4_.exchange(a4, std::memory_order_relaxed);
        // A tuning of another tradition is centred on home, so a new key retunes the parts too.
        const bool tuned = dreamMoods()[static_cast<size_t>(dreamPartsMood_)].temperament != 0;
        if ((newA4 || (newKey && tuned)) && dreamOwnsParts_) tuneDreamParts(a4);
    }
}

void Engine::tuneDreamParts(float a4Hz) {
    const DreamMood& mood = dreamMoods()[static_cast<size_t>(dreamPartsMood_)];
    const auto key = static_cast<float>(dreamKey_.load(std::memory_order_relaxed));
    for (int32_t voice = 0; voice < Dream::kVoices; ++voice) {
        ParameterStore* store = partParams(kNumKeyboardParts + voice);
        if (store == nullptr) continue;
        store->set(ParamId::TuningA4, a4Hz);
        // A maqam's quarter tones, a raga's intonation, a gamelan scale: on home. Other moods leave
        // the sounds' own temperament, as the presets set it.
        if (mood.temperament != 0) {
            store->set(ParamId::Temperament, static_cast<float>(mood.temperament));
            store->set(ParamId::TemperamentKey, key);
        }
    }
}

void Engine::playDream() {
    // The same plan the player will make, so the parts have the piece's sounds.
    const int32_t moodIndex = dreamMood_.load(std::memory_order_relaxed);
    const DreamMood& mood = dreamMoods()[static_cast<size_t>(moodIndex)];
    const DreamPlan plan = dreamPlan(moodIndex, dreamSeed_.load(std::memory_order_relaxed));
    dreamPartsMood_ = moodIndex;
    uint32_t wanted = 0;
    for (int32_t voice = 0; voice < Dream::kVoices; ++voice) {
        const DreamVoice& v = mood.voices[static_cast<size_t>(voice)];
        const int32_t part = kNumKeyboardParts + voice;
        const char* sound = dreamSound(moodIndex, plan, voice);
        const int32_t preset = sound == nullptr ? -1 : findPreset(sound);
        if (preset >= 0) applyPartPreset(part, preset);
        PartSettings s = partSettings(part);
        s.enabled = preset >= 0;
        if (s.enabled) wanted |= 1u << voice;
        s.receivePedals = false;
        s.levelDb = v.levelDb;
        s.pan = 0.0f;  // the dream circles a voice itself
        setPart(part, s);
    }
    tuneDreamParts(dreamA4_.load(std::memory_order_relaxed));
    dreamOwnsParts_ = true;
    bandPartsWanted_.store(wanted, std::memory_order_release);
    dreamCommand_.store(kDreamPlay, std::memory_order_release);
}

void Engine::endDream(float seconds) noexcept {
    if (std::isfinite(seconds)) dreamFade_.store(std::clamp(seconds, 0.05f, 600.0f), std::memory_order_relaxed);
    dreamCommand_.store(kDreamEnd, std::memory_order_release);
}

bool Engine::loadSequence(const uint8_t* bytes, size_t length) {
    std::vector<TimedMessage> messages;
    if (!parseMidiFile(bytes, length, messages)) return false;
    auto sequence = std::make_unique<Sequence>(makeSequence(messages, fs_));
    sequenceFrames_.store(sequence->lengthFrames, std::memory_order_relaxed);
    sequenceExchange_.publish(std::move(sequence));
    sequenceExchange_.collectGarbage();
    return true;
}

void Engine::setMorph(float value) noexcept {
    if (std::isfinite(value)) morph_.store(std::clamp(value, 0.0f, 1.0f), std::memory_order_relaxed);
}

void Engine::onController(int32_t controller, float value) {
    switch (controller) {
        case 1:  // mod wheel: organ rotary slow/fast
            for (const auto& entry : parts_) {
                if (Part* part = entry.load(std::memory_order_acquire)) {
                    part->params().set(ParamId::RotarySpeed, value >= 0.5f ? 1.0f : 0.0f);
                }
            }
            break;
        case 11: expression_.store(value, std::memory_order_relaxed); break;
        case kMorphController: setMorph(value); break;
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

    // Waking the helpers has a cost, so one part alone never does.
    parallelCallback_ = workers_.count() > 0 && soundingParts() >= 2;
    if (parallelCallback_) workers_.beginCallback();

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
    if (parallelCallback_) workers_.endCallback();

    const std::chrono::duration<float> elapsed = std::chrono::steady_clock::now() - start;
    publishMonitoring(elapsed.count(), frames);
}

void Engine::updateParts() noexcept {
    for (size_t p = 0; p < routes_.size(); ++p) updateRoute(p);
}

void Engine::updateRoute(size_t p) noexcept {
    PartRoute& route = routes_[p];
    const PartControl& control = controls_[p];
    route.part = parts_[p].load(std::memory_order_acquire);
    if (route.part == nullptr) return;
    const bool wanted = control.enabled.load(std::memory_order_acquire);
    if (wanted != route.live) {
        route.live = wanted;
        if (wanted) {
            route.ringing = false;
            if (control.receivePedals.load(std::memory_order_relaxed)) {
                for (size_t i = 0; i < pedals_.size(); ++i) route.part->setPedal(static_cast<Pedal>(i), pedals_[i]);
            }
            route.part->setExpression(expressionApplied_);
        } else {
            route.part->allNotesOff();
            clearRoute(route);
            route.ringing = true;
        }
    }
    if (route.ringing && route.part->isSilent()) route.ringing = false;
    if (route.live || route.ringing) route.part->beginBlock();
}

void Engine::wakeBandParts() noexcept {
    // When the band or a dream stops by itself, this thread turns its parts off. A Play asked for
    // in that same moment has already turned them on, and would lose them again: the band would
    // then play into parts that are off, in silence. So the Play itself, when it gets here, puts
    // back what it asked for. The parts also go live at once rather than at the next block, so the
    // first notes, which are due now, have somewhere to go.
    const uint32_t wanted = bandPartsWanted_.load(std::memory_order_acquire);
    for (int32_t i = 0; i < kNumParts - kNumKeyboardParts; ++i) {
        const auto p = static_cast<size_t>(kNumKeyboardParts + i);
        if (((wanted >> i) & 1u) == 0) continue;
        controls_[p].enabled.store(true, std::memory_order_release);
        if (!routes_[p].live) updateRoute(p);
    }
}

void Engine::clearRoute(PartRoute& route) noexcept {
    route.performer.reset();
    route.sounding.fill(-1);
    route.lowHeld.fill(0.0f);
    route.lowKey = -1;
}

namespace {

/** Hands a performer's notes to one part. */
template <typename Start, typename Stop>
class RouteSink final : public PerformerSink {
public:
    RouteSink(Start start, Stop stop) : start_(start), stop_(stop) {}
    void noteOn(int32_t key, float velocity) noexcept override { start_(key, velocity); }
    void noteOff(int32_t key) noexcept override { stop_(key); }

private:
    Start start_;
    Stop stop_;
};

constexpr std::array<int32_t, 6> kArpStepsPerBeat = {1, 2, 3, 4, 6, 8};

}  // namespace

void Engine::soundKey(size_t part, int32_t key, float velocity) noexcept {
    PartRoute& route = routes_[part];
    startKey(route, controls_[part], key, velocity);
    if (!loopPlayback_) looper_->recordNoteOn(static_cast<int32_t>(part), key, velocity);
}

void Engine::silenceKey(size_t part, int32_t key) noexcept {
    stopKey(routes_[part], key);
    if (!loopPlayback_) looper_->recordNoteOff(static_cast<int32_t>(part), key);
}

Performer::Settings Engine::performerSettings(const Part& part) const noexcept {
    const ParameterStore& p = part.params();
    Performer::Settings s;
    s.arpeggiate = p.get(ParamId::ArpOn) >= 0.5f;
    s.mode = static_cast<Performer::Mode>(static_cast<int32_t>(p.get(ParamId::ArpMode)));
    s.stepsPerBeat = kArpStepsPerBeat[static_cast<size_t>(p.get(ParamId::ArpRate)) % kArpStepsPerBeat.size()];
    s.octaves = static_cast<int32_t>(p.get(ParamId::ArpOctaves));
    s.gate = p.get(ParamId::ArpGate);
    s.hold = p.get(ParamId::ArpHold) >= 0.5f;
    s.strumSeconds = p.get(ParamId::StrumTime) * 0.001f;
    s.follow = static_cast<Performer::Follow>(static_cast<int32_t>(p.get(ParamId::ChordFollow)));
    return s;
}

void Engine::configurePerformers() noexcept {
    for (size_t p = 0; p < routes_.size(); ++p) {
        PartRoute& route = routes_[p];
        if (route.part == nullptr || !route.live) continue;
        auto sink = RouteSink([this, p](int32_t key, float velocity) noexcept { soundKey(p, key, velocity); },
                              [this, p](int32_t key) noexcept { silenceKey(p, key); });
        route.performer.configure(performerSettings(*route.part), sink);
    }
}

/** Hands the band's notes to its two parts, past the performers and the looper. */
class Engine::BandOutput final : public Band::Sink {
public:
    explicit BandOutput(Engine& engine) : engine_(engine) {}
    void noteOn(int32_t player, int32_t midi, float velocity) noexcept override {
        const auto p = static_cast<size_t>(kNumKeyboardParts + player);
        PartRoute& route = engine_.routes_[p];
        const int32_t key = midi - HK_FIRST_KEY;
        if (route.part != nullptr && route.live && key >= 0 && key < kNumKeys) {
            engine_.startKey(route, engine_.controls_[p], key, velocity);
            const auto v = static_cast<uint8_t>(std::clamp(std::lround(velocity * 127.0f), 1L, 127L));
            engine_.capture_.addMidi(static_cast<uint8_t>(0x90 | channel(player)), static_cast<uint8_t>(midi), v);
        }
    }
    void noteOff(int32_t player, int32_t midi) noexcept override {
        PartRoute& route = engine_.routes_[static_cast<size_t>(kNumKeyboardParts + player)];
        const int32_t key = midi - HK_FIRST_KEY;
        if (route.part != nullptr && route.live && key >= 0 && key < kNumKeys) {
            engine_.stopKey(route, key);
            engine_.capture_.addMidi(static_cast<uint8_t>(0x80 | channel(player)), static_cast<uint8_t>(midi), 0);
        }
    }

    /**
     * A take keeps the keys on channel 1 and each player on one of its own, drums on 10 as General
     * MIDI expects, so another program can give each its own instrument.
     */
    static uint8_t channel(int32_t player) noexcept {
        switch (player) {
            case Band::kGuitar: return 1;
            case Band::kBass: return 2;
            case Band::kDrums: return 9;
            default: return 3;
        }
    }

private:
    Engine& engine_;
};

BandSettings Engine::readBandSettings() const noexcept {
    BandSettings s;
    s.style = bandStyle_.load(std::memory_order_relaxed);
    s.swing = bandSwing_.load(std::memory_order_relaxed);
    s.busy = bandBusy_.load(std::memory_order_relaxed);
    s.feel = bandFeel_.load(std::memory_order_relaxed);
    s.followLeftHand = bandFollow_.load(std::memory_order_relaxed);
    s.splitMidi = bandSplit_.load(std::memory_order_relaxed);
    s.muted = bandMuted_.load(std::memory_order_relaxed);
    s.loopFirst = bandLoopFirst_.load(std::memory_order_relaxed);
    s.loopLast = bandLoopLast_.load(std::memory_order_relaxed);
    s.countIn = bandCountIn_.load(std::memory_order_relaxed);
    s.choruses = bandChoruses_.load(std::memory_order_relaxed);
    s.compVoicing = static_cast<CompVoicing>(bandCompVoicing_.load(std::memory_order_relaxed));
    s.compRhythm = static_cast<CompRhythm>(bandCompRhythm_.load(std::memory_order_relaxed));
    s.intro = bandIntro_.load(std::memory_order_relaxed);
    s.ending = bandEnding_.load(std::memory_order_relaxed);
    s.lead = static_cast<LeadMode>(bandLead_.load(std::memory_order_relaxed));
    s.seed = bandSeed_.load(std::memory_order_relaxed);
    return s;
}

void Engine::updateBand(BandOutput& output) noexcept {
    if (BandChart* chart = bandExchange_.acquire()) {
        bandExchange_.retire(const_cast<BandChart*>(bandChart_));
        bandChart_ = chart;
    }
    const int32_t command = bandCommand_.exchange(kBandNone, std::memory_order_acq_rel);
    if (command == kBandPlay) {
        // The band's first beat is now: the shared clock moves to it, so arpeggios land with the band.
        beat_ = std::ceil(beat_);
        bandOrigin_ = beat_;
        dream_.stop(output);
        band_.stop(output);
        wakeBandParts();
        band_.start(beat_);
    } else if (command == kBandEnd) {
        band_.end();
    } else if (command == kBandStop) {
        band_.stop(output);
    }
    const bool following = bandFollow_.load(std::memory_order_relaxed);
    if (bandFollowing_ && !following) band_.forgetLeftHand();
    bandFollowing_ = following;
}

void Engine::publishForecast() noexcept {
    // About fifty times a second is smooth enough to draw from, and a forecast is cheap.
    if (--forecastCountdown_ > 0) return;
    forecastCountdown_ = 4;
    const uint32_t seq = forecastSeq_.load(std::memory_order_relaxed);
    forecastSeq_.store(seq + 1, std::memory_order_relaxed);
    std::atomic_thread_fence(std::memory_order_release);
    forecastCount_ = dream_.forecast(forecast_.data(), kForecastSize, 24.0);
    forecastNow_ = dream_.elapsed();
    compForecastCount_ = band_.compHits(beat_, 9.0 * 4.0, compForecast_.data(), kCompForecastSize, compState_);
    forecastSeq_.store(seq + 2, std::memory_order_release);
}

int32_t Engine::compForecast(CompHit* out, int32_t capacity, CompState& state) const noexcept {
    if (out == nullptr || capacity <= 0) return 0;
    for (int32_t tries = 0; tries < 8; ++tries) {
        const uint32_t before = forecastSeq_.load(std::memory_order_acquire);
        if ((before & 1u) != 0) continue;  // being written
        const int32_t count = std::min(compForecastCount_, capacity);
        std::copy_n(compForecast_.data(), count, out);
        state = compState_;
        std::atomic_thread_fence(std::memory_order_acquire);
        if (forecastSeq_.load(std::memory_order_relaxed) == before) return count;
    }
    return 0;
}

int32_t Engine::dreamForecast(DreamEvent* out, int32_t capacity, double& now) const noexcept {
    if (out == nullptr || capacity <= 0) return 0;
    for (int32_t tries = 0; tries < 8; ++tries) {
        const uint32_t before = forecastSeq_.load(std::memory_order_acquire);
        if ((before & 1u) != 0) continue;  // being written
        const int32_t count = std::min(forecastCount_, capacity);
        std::copy_n(forecast_.data(), count, out);
        now = forecastNow_;
        std::atomic_thread_fence(std::memory_order_acquire);
        if (forecastSeq_.load(std::memory_order_relaxed) == before) return count;
    }
    return 0;
}

DreamSettings Engine::readDreamSettings() const noexcept {
    DreamSettings s;
    s.key = dreamKey_.load(std::memory_order_relaxed);
    s.density = dreamDensity_.load(std::memory_order_relaxed);
    s.minutes = dreamMinutes_.load(std::memory_order_relaxed);
    s.listen = dreamListen_.load(std::memory_order_relaxed);
    s.scale = dreamScale_.load(std::memory_order_relaxed);
    return s;
}

void Engine::updateDream(BandOutput& output) noexcept {
    const int32_t command = dreamCommand_.exchange(kDreamNone, std::memory_order_acq_rel);
    if (command == kDreamPlay) {
        // The parts are the band's: it stops, and what it held lets go.
        band_.stop(output);
        dream_.stop(output);
        wakeBandParts();
        dream_.start(clockSeconds_, dreamMood_.load(std::memory_order_relaxed), dreamSeed_.load(std::memory_order_relaxed),
                     readDreamSettings());
        dreamBus_ = 1.0f;
    } else if (command == kDreamEnd) {
        dream_.end(dreamFade_.load(std::memory_order_relaxed));
    } else if (command == kDreamStop) {
        dream_.stop(output);
    }
}

void Engine::updatePlaying() noexcept {
    BandOutput bandOutput(*this);
    const bool bandWasPlaying = band_.playing();
    const bool dreamWasPlaying = dream_.playing();
    updateBand(bandOutput);
    updateDream(bandOutput);
    dream_.tick(clockSeconds_, readDreamSettings(), bandOutput);
    publishForecast();

    const auto blockSeconds = static_cast<double>(kBlockSize) / fs_;
    // While the band plays it keeps its own time, because a patch brings a tempo of its own.
    const float tempo = band_.playing() ? bandTempo_.load(std::memory_order_relaxed) : main_->params().get(ParamId::Tempo);
    band_.tick(beat_, tempo, bandChart_, readBandSettings(), bandOutput);
    beat_ += static_cast<double>(tempo) / 60.0 * blockSeconds;
    clockSeconds_ += blockSeconds;

    const bool bandStopped = bandWasPlaying && !band_.playing();
    const bool dreamStopped = dreamWasPlaying && !dream_.playing();
    if ((bandStopped || dreamStopped) && !band_.playing() && !dream_.playing()) {
        // Off, so a single part goes back to rendering alone. What rings, rings out.
        for (int32_t p = kNumKeyboardParts; p < kNumParts; ++p) {
            controls_[static_cast<size_t>(p)].enabled.store(false, std::memory_order_release);
        }
    }
    statBandPlaying_.store(band_.playing(), std::memory_order_relaxed);
    statBandEnding_.store(band_.ending(), std::memory_order_relaxed);
    statBandBar_.store(band_.bar(), std::memory_order_relaxed);
    statBandBeat_.store(band_.beat(), std::memory_order_relaxed);
    statBandPass_.store(band_.pass(), std::memory_order_relaxed);
    statBandCounting_.store(band_.countingIn(), std::memory_order_relaxed);
    statDreamPlaying_.store(dream_.playing(), std::memory_order_relaxed);
    statDreamEnding_.store(dream_.ending(), std::memory_order_relaxed);
    statDreamSeconds_.store(dream_.elapsed(), std::memory_order_relaxed);
    statDreamLevel_.store(dream_.playing() ? dream_.level() : 0.0f, std::memory_order_relaxed);
    {
        uint32_t notes = 0;
        int32_t root = -1;
        const bool shown = dream_.chord(notes, root);
        statDreamChordNotes_.store(shown ? notes : 0u, std::memory_order_relaxed);
        statDreamChordRoot_.store(shown ? root : -1, std::memory_order_relaxed);
        statDreamScale_.store(dream_.scale(), std::memory_order_relaxed);
        statDreamHome_.store(dream_.playing() ? dream_.home() : -1, std::memory_order_relaxed);
        statDreamBreath_.store(dream_.breath(), std::memory_order_relaxed);
        statDreamMode_.store(dream_.plan().mode, std::memory_order_relaxed);
    }
    {
        BandChord chord;
        const bool shown = band_.shownChord(chord);
        statBandChordNotes_.store(shown ? chordClasses(chord) : 0u, std::memory_order_relaxed);
        statBandChordScale_.store(shown ? rotateClasses(chordScale(chord.kind), chord.root) : 0u, std::memory_order_relaxed);
        statBandChordRoot_.store(shown ? chord.root : -1, std::memory_order_relaxed);
    }

    for (size_t p = 0; p < routes_.size(); ++p) {
        PartRoute& route = routes_[p];
        if (route.part == nullptr || !route.live) continue;
        route.part->setTempo(tempo);
        auto sink = RouteSink([this, p](int32_t key, float velocity) noexcept { soundKey(p, key, velocity); },
                              [this, p](int32_t key) noexcept { silenceKey(p, key); });
        route.performer.tick(beat_, clockSeconds_, sink);
    }

    class LoopOutput final : public Looper::Sink {
    public:
        explicit LoopOutput(Engine& engine) : engine_(engine) {}
        void noteOn(int32_t part, int32_t key, float velocity) noexcept override {
            auto& route = engine_.routes_[static_cast<size_t>(part)];
            if (route.part != nullptr && route.live) engine_.soundKey(static_cast<size_t>(part), key, velocity);
        }
        void noteOff(int32_t part, int32_t key) noexcept override {
            auto& route = engine_.routes_[static_cast<size_t>(part)];
            if (route.part != nullptr && route.live) engine_.silenceKey(static_cast<size_t>(part), key);
        }
        void sustain(float value) noexcept override {
            // A foot on the pedal outranks the loop.
            const float applied = std::max(value, engine_.pedals_[0]);
            for (size_t p = 0; p < engine_.routes_.size(); ++p) {
                auto& route = engine_.routes_[p];
                if (route.live && engine_.controls_[p].receivePedals.load(std::memory_order_relaxed)) {
                    route.part->setPedal(Pedal::Sustain, applied);
                }
            }
        }

    private:
        Engine& engine_;
    } output(*this);

    loopPlayback_ = true;
    const int32_t command = loopCommand_.exchange(0, std::memory_order_acq_rel);
    if (command != 0) looper_->command(static_cast<Looper::Command>(command), output);
    looper_->process(kBlockSize, output);
    loopPlayback_ = false;
    statLoopState_.store(static_cast<int32_t>(looper_->state()), std::memory_order_relaxed);
    statLoopPosition_.store(looper_->position(), std::memory_order_relaxed);
    statLoopLength_.store(looper_->length(), std::memory_order_relaxed);
}

void Engine::startKey(PartRoute& route, const PartControl& control, int32_t key, float velocity) noexcept {
    const int32_t target = key + control.transpose.load(std::memory_order_relaxed);
    const auto index = static_cast<size_t>(key);
    // Transpose may have changed since this key was last struck: release what it left sounding.
    if (route.sounding[index] >= 0 && route.sounding[index] != target) stopKey(route, key);
    if (target < 0 || target >= kNumKeys) return;
    route.sounding[index] = static_cast<int8_t>(target);
    route.part->noteOn(target, velocity);
}

void Engine::stopKey(PartRoute& route, int32_t key) noexcept {
    int8_t& sounding = route.sounding[static_cast<size_t>(key)];
    if (sounding < 0) return;
    route.part->noteOff(sounding);
    sounding = -1;
}

void Engine::refreshLowNote(size_t part) noexcept {
    PartRoute& route = routes_[part];
    int32_t lowest = -1;
    for (int32_t k = 0; k < kNumKeys; ++k) {
        if (route.lowHeld[static_cast<size_t>(k)] > 0.0f) {
            lowest = k;
            break;
        }
    }
    if (lowest == route.lowKey) return;
    // Through soundKey and silenceKey, as every other note goes, so the looper records the bass
    // line a low-note part plays. It used to be left out of every loop.
    if (route.lowKey >= 0) silenceKey(part, route.lowKey);
    route.lowKey = lowest;
    if (lowest >= 0) soundKey(part, lowest, route.lowHeld[static_cast<size_t>(lowest)]);
}

void Engine::routeNoteOn(size_t part, int32_t key, float velocity, bool anyKey) noexcept {
    PartRoute& route = routes_[part];
    const PartControl& control = controls_[part];
    const int32_t midi = key + HK_FIRST_KEY;
    const int32_t midiVelocity = std::clamp(static_cast<int32_t>(std::lround(velocity * 127.0f)), 1, 127);
    if (anyKey) {
        // A keyboard of its own plays the part everywhere: its range belongs to the shared keys.
    } else if (midi < control.keyLow.load(std::memory_order_relaxed) || midi > control.keyHigh.load(std::memory_order_relaxed) ||
        midiVelocity < control.velocityLow.load(std::memory_order_relaxed) ||
        midiVelocity > control.velocityHigh.load(std::memory_order_relaxed)) {
        return;
    }
    if (!route.performer.idle()) {
        auto sink = RouteSink([this, part](int32_t k, float v) noexcept { soundKey(part, k, v); },
                              [this, part](int32_t k) noexcept { silenceKey(part, k); });
        route.performer.keyOn(key, velocity, sink);
    } else if (control.lowNotePriority.load(std::memory_order_relaxed)) {
        route.lowHeld[static_cast<size_t>(key)] = velocity;
        refreshLowNote(part);
    } else {
        soundKey(part, key, velocity);
    }
}

void Engine::routeNoteOff(size_t part, int32_t key) noexcept {
    PartRoute& route = routes_[part];
    const PartControl& control = controls_[part];
    route.lowHeld[static_cast<size_t>(key)] = 0.0f;
    if (key == route.lowKey) route.lowKey = -1;
    if (!route.performer.idle() && route.performer.tracks(key)) {
        auto sink = RouteSink([this, part](int32_t k, float v) noexcept { soundKey(part, k, v); },
                              [this, part](int32_t k) noexcept { silenceKey(part, k); });
        route.performer.keyOff(key, sink);
        return;
    }
    silenceKey(part, key);
    if (control.lowNotePriority.load(std::memory_order_relaxed)) refreshLowNote(part);
}

void Engine::dispatch(const PerformanceEvent& e) noexcept {
    const auto byte = [](float value) {
        return static_cast<uint8_t>(std::clamp(static_cast<int32_t>(std::lround(value * 127.0f)), 0, 127));
    };
    if (e.type == PerformanceEvent::Type::PitchBend) {
        bendParts(e);
        return;
    }
    if (e.keyboard != 0) {
        playOwnKeyboard(e);
        return;
    }
    switch (e.type) {
        case PerformanceEvent::Type::NoteOn:
            keyHeld_[e.index] = true;
            capture_.addMidi(0x90, static_cast<uint8_t>(e.index + HK_FIRST_KEY), std::max<uint8_t>(byte(e.value), 1));
            if (band_.playing() && bandFollow_.load(std::memory_order_relaxed) &&
                e.index + HK_FIRST_KEY <= bandSplit_.load(std::memory_order_relaxed)) {
                bandKeys_[e.index] = true;
                band_.leftHand(e.index, true, readBandSettings());
                break;
            }
            {
                // Right notes: while a dream plays, a key outside its scale plays the nearest one in it.
                int32_t key = e.index;
                if (rightKey_[e.index] != 0) {
                    // Struck again without a release between (a sequence and a hand on one key):
                    // the note it already sounds, because that is the one its release will stop.
                    key = rightKey_[e.index] - 1;
                } else if (dream_.playing() && (dreamListen_.load(std::memory_order_relaxed) & kDreamRightNotes) != 0) {
                    uint32_t chord = 0;
                    int32_t root = 0;
                    dream_.chord(chord, root);
                    key = std::clamp(dreamRightNote(key + HK_FIRST_KEY, dream_.scale(), chord) - HK_FIRST_KEY, 0, kNumKeys - 1);
                }
                const auto k = static_cast<size_t>(key);
                if (rightKey_[e.index] == 0) {
                    rightKey_[e.index] = static_cast<uint8_t>(key + 1);
                    ++rightCount_[k];
                }
                dream_.hear(key + HK_FIRST_KEY, e.value, true, clockSeconds_);
                band_.hearComp(e.index + HK_FIRST_KEY, true, beat_);
                for (size_t p = 0; p < kNumKeyboardParts; ++p) {
                    if (routes_[p].live && !ownKeyboard_[p].load(std::memory_order_relaxed)) routeNoteOn(p, key, e.value);
                }
            }
            break;
        case PerformanceEvent::Type::NoteOff:
            keyHeld_[e.index] = false;
            capture_.addMidi(0x80, static_cast<uint8_t>(e.index + HK_FIRST_KEY), 0);
            if (bandKeys_[e.index]) {
                bandKeys_[e.index] = false;
                band_.leftHand(e.index, false, readBandSettings());
                break;
            }
            {
                band_.hearComp(e.index + HK_FIRST_KEY, false, beat_);
                const int32_t key = rightKey_[e.index] > 0 ? rightKey_[e.index] - 1 : e.index;
                const auto k = static_cast<size_t>(key);
                if (rightKey_[e.index] > 0 && rightCount_[k] > 0) --rightCount_[k];
                rightKey_[e.index] = 0;
                // Two keys can sound one note: it goes on until both are up.
                if (rightCount_[k] > 0) break;
                dream_.hear(key + HK_FIRST_KEY, 0.0f, false, clockSeconds_);
                for (size_t p = 0; p < kNumKeyboardParts; ++p) {
                    if (routes_[p].live && !ownKeyboard_[p].load(std::memory_order_relaxed)) routeNoteOff(p, key);
                }
            }
            break;
        case PerformanceEvent::Type::Pedal:
            if (e.index < pedals_.size()) {
                // A foot and a sequence can hold the same pedal. It is down as far as the further
                // of the two, so a sequence letting go (at its end, or going round a loop) leaves
                // the pedal under the player's foot where it is.
                (fromPlayer_ ? playerPedals_ : footPedals_)[e.index] = e.value;
                const float value = std::max(footPedals_[e.index], playerPedals_[e.index]);
                pedals_[e.index] = value;
                if (e.index == 0) looper_->recordSustain(value);
                static constexpr std::array<uint8_t, 3> kPedalControllers = {64, 66, 67};
                capture_.addMidi(0xB0, kPedalControllers[e.index], byte(value));
                for (size_t p = 0; p < routes_.size(); ++p) {
                    if (routes_[p].live && controls_[p].receivePedals.load(std::memory_order_relaxed)) {
                        routes_[p].part->setPedal(static_cast<Pedal>(e.index), value);
                    }
                }
            }
            break;
        case PerformanceEvent::Type::AllNotesOff:
            keyHeld_.fill(false);
            pedals_.fill(0.0f);
            footPedals_.fill(0.0f);
            playerPedals_.fill(0.0f);
            capture_.addMidi(0xB0, 123, 0);
            bandKeys_.fill(false);
            for (auto& held : ownHeld_) held.fill(false);
            // The wheel springs back by itself; a panic should leave nothing bent either.
            for (size_t p = 0; p < kNumKeyboardParts; ++p) {
                if (routes_[p].part != nullptr) routes_[p].part->setPitchBend(0.0f);
            }
            rightKey_.fill(0);
            rightCount_.fill(0);
            for (int32_t m = 0; m < 128; ++m) dream_.hear(m, 0.0f, false, clockSeconds_);
            band_.releaseCompKeys();
            // A keyboard or a patch change can send this, and neither means the band should stop.
            for (size_t p = 0; p < kNumKeyboardParts; ++p) {
                PartRoute& route = routes_[p];
                if (route.part != nullptr) route.part->allNotesOff();
                clearRoute(route);
            }
            break;
        case PerformanceEvent::Type::Morph:
            setMorph(e.value);
            break;
        case PerformanceEvent::Type::Expression:
            expression_.store(e.value, std::memory_order_relaxed);
            break;
        case PerformanceEvent::Type::PitchBend:
            break;  // handled above
    }
}

void Engine::stopPlayer() noexcept {
    playing_ = false;
    releasePlayer();
}

void Engine::playToPart(const PerformanceEvent& e) noexcept {
    const auto p = static_cast<size_t>(e.part - 1);
    if (p >= routes_.size() || e.index >= kNumKeys) return;
    PartRoute& route = routes_[p];
    // A take written for other programs keeps each part on a channel of its own.
    const auto channel = static_cast<uint8_t>(p + 1);
    const auto midi = static_cast<uint8_t>(e.index + HK_FIRST_KEY);
    switch (e.type) {
        case PerformanceEvent::Type::NoteOn:
            if (route.part == nullptr || !route.live) return;
            if (playerPartHeld_[p][e.index]) stopKey(route, e.index);  // struck again with no release between
            playerPartHeld_[p][e.index] = true;
            startKey(route, controls_[p], e.index, e.value);
            capture_.addMidi(static_cast<uint8_t>(0x90 | channel), midi,
                             static_cast<uint8_t>(std::clamp(std::lround(e.value * 127.0f), 1L, 127L)));
            break;
        case PerformanceEvent::Type::NoteOff:
            if (!playerPartHeld_[p][e.index]) return;
            playerPartHeld_[p][e.index] = false;
            if (route.part != nullptr) stopKey(route, e.index);
            capture_.addMidi(static_cast<uint8_t>(0x80 | channel), midi, 0);
            break;
        case PerformanceEvent::Type::Pedal:
            if (e.index >= playerPartPedals_[p].size()) return;
            playerPartPedals_[p][e.index] = e.value;
            if (route.part != nullptr && route.live) route.part->setPedal(static_cast<Pedal>(e.index), e.value);
            break;
        default:
            break;
    }
}

void Engine::playOwnKeyboard(const PerformanceEvent& e) noexcept {
    const auto p = static_cast<size_t>(e.keyboard - 1);
    if (p >= ownHeld_.size() || e.index >= kNumKeys) return;
    bool& held = ownHeld_[p][e.index];
    const auto midi = static_cast<uint8_t>(e.index + HK_FIRST_KEY);
    switch (e.type) {
        case PerformanceEvent::Type::NoteOn:
            if (routes_[p].part == nullptr || !routes_[p].live) return;
            if (held) routeNoteOff(p, e.index);  // struck again with no release between
            held = true;
            // Taken down as the keys' notes: a take plays them back through the keys.
            capture_.addMidi(0x90, midi, static_cast<uint8_t>(std::clamp(std::lround(e.value * 127.0f), 1L, 127L)));
            routeNoteOn(p, e.index, e.value, true);
            break;
        case PerformanceEvent::Type::NoteOff:
            if (!held) return;
            held = false;
            capture_.addMidi(0x80, midi, 0);
            if (routes_[p].part != nullptr) routeNoteOff(p, e.index);
            break;
        default:
            break;
    }
}

void Engine::releasePlayer() noexcept {
    // What the sequence played on parts directly: those notes and pedals, and nothing else.
    for (size_t p = 0; p < routes_.size(); ++p) {
        for (int32_t k = 0; k < kNumKeys; ++k) {
            if (playerPartHeld_[p][static_cast<size_t>(k)]) {
                playToPart({PerformanceEvent::Type::NoteOff, static_cast<uint8_t>(k), 0.0f, static_cast<uint8_t>(p + 1)});
            }
        }
        for (uint8_t pedal = 0; pedal < playerPartPedals_[p].size(); ++pedal) {
            if (playerPartPedals_[p][pedal] > 0.0f) {
                playToPart({PerformanceEvent::Type::Pedal, pedal, 0.0f, static_cast<uint8_t>(p + 1)});
            }
        }
    }
    for (int32_t k = 0; k < kNumKeys; ++k) {
        if (playerHeld_[static_cast<size_t>(k)]) {
            dispatch({PerformanceEvent::Type::NoteOff, static_cast<uint8_t>(k), 0.0f});
        }
    }
    playerHeld_.fill(false);
    // Only what the sequence pressed: a pedal the player is holding stays down.
    fromPlayer_ = true;
    for (uint8_t pedal = 0; pedal < pedals_.size(); ++pedal) {
        if (playerPedals_[pedal] > 0.0f) dispatch({PerformanceEvent::Type::Pedal, pedal, 0.0f});
    }
    fromPlayer_ = false;
}

void Engine::updatePlayer() noexcept {
    const int32_t command = playerCommand_.exchange(kPlayerNone, std::memory_order_acq_rel);
    if (command != kPlayerNone) {
        if (playing_) stopPlayer();
        if (command == kPlayerPlay) {
            // A new sequence only ever goes live here, between plays.
            if (Sequence* next = sequenceExchange_.acquire()) {
                if (sequence_ != nullptr) sequenceExchange_.retire(sequence_);
                sequence_ = next;
            }
            if (sequence_ != nullptr) {
                playing_ = true;
                playerIndex_ = 0;
                playerPosition_ = 0.0;
                double start = 0.0, end = 0.0;
                if (playerLoop(start, end)) seekPlayer(start);
            }
        }
    }
    playerBlockStart_ = playerPosition_;
    if (!playing_) {
        playerFrame_ = static_cast<int64_t>(playerPosition_);
        return;
    }

    // A loop goes back to its start at its end, and also when it is set behind where playback is.
    double loopStart = 0.0, loopEnd = 0.0;
    const bool looping = playerLoop(loopStart, loopEnd);
    if (looping && playerPosition_ >= loopEnd) {
        releasePlayer();
        seekPlayer(loopStart);
    }
    playerBlockStart_ = playerPosition_;

    const double speed = static_cast<double>(playerSpeed_.load(std::memory_order_relaxed));
    const double advance = static_cast<double>(kBlockSize) * speed;
    const double blockEnd = looping ? std::min(playerPosition_ + advance, loopEnd) : playerPosition_ + advance;
    const std::vector<SequenceEvent>& events = sequence_->events;
    while (playerIndex_ < events.size() && static_cast<double>(events[playerIndex_].frame) < blockEnd) {
        const PerformanceEvent& e = events[playerIndex_].event;
        ++playerIndex_;
        const bool ownPart = e.part != 0 && (e.type == PerformanceEvent::Type::NoteOn ||
                                             e.type == PerformanceEvent::Type::NoteOff ||
                                             e.type == PerformanceEvent::Type::Pedal);
        if (ownPart) {
            playToPart(e);
            continue;
        }
        if (e.type == PerformanceEvent::Type::NoteOn) playerHeld_[e.index] = true;
        if (e.type == PerformanceEvent::Type::NoteOff) playerHeld_[e.index] = false;
        fromPlayer_ = true;
        dispatch(e);
        fromPlayer_ = false;
    }
    playerPosition_ += advance;
    playerFrame_ = static_cast<int64_t>(playerPosition_);
    if (!looping && playerIndex_ >= events.size()) stopPlayer();
}

void Engine::seekPlayer(double frame) noexcept {
    const std::vector<SequenceEvent>& events = sequence_->events;
    const auto at = std::lower_bound(events.begin(), events.end(), frame,
                                     [](const SequenceEvent& e, double f) { return static_cast<double>(e.frame) < f; });
    playerIndex_ = static_cast<size_t>(at - events.begin());
    playerPosition_ = frame;
}

bool Engine::playerLoop(double& start, double& end) const noexcept {
    if (sequence_ == nullptr || !playerLoopOn_.load(std::memory_order_relaxed)) return false;
    const auto length = static_cast<double>(sequence_->lengthFrames);
    start = std::clamp(playerLoopStart_.load(std::memory_order_relaxed) * fs_, 0.0, length);
    end = std::clamp(playerLoopEnd_.load(std::memory_order_relaxed) * fs_, 0.0, length);
    return end - start >= 0.25 * fs_;
}

void Engine::setPlaybackSpeed(float speed) noexcept {
    if (std::isfinite(speed)) playerSpeed_.store(std::clamp(speed, 0.25f, 2.0f), std::memory_order_relaxed);
}

void Engine::setPlaybackLoop(bool on, double start, double end) noexcept {
    if (!std::isfinite(start) || !std::isfinite(end)) return;
    playerLoopStart_.store(std::max(0.0, std::min(start, end)), std::memory_order_relaxed);
    playerLoopEnd_.store(std::max(0.0, std::max(start, end)), std::memory_order_relaxed);
    playerLoopOn_.store(on, std::memory_order_release);
}

void Engine::setMetronome(bool on, float level, int32_t beatsPerBar) noexcept {
    if (std::isfinite(level)) metronomeLevel_.store(std::clamp(level, 0.0f, 1.0f), std::memory_order_relaxed);
    metronomeBar_.store(std::clamp(beatsPerBar, 1, 12), std::memory_order_relaxed);
    metronomeOn_.store(on, std::memory_order_relaxed);
}

void Engine::tickMetronome() noexcept {
    const bool on = metronomeOn_.load(std::memory_order_relaxed);
    const bool started = on && !metronomeWasOn_;
    metronomeWasOn_ = on;
    if (!on) return;
    // While a sequence plays, its own time, so the clicks land where they did when it was made.
    // Otherwise the shared clock the arpeggiator and the band keep.
    double start = beatAtBlockStart_, end = beat_;
    if (playing_) {
        const double beatsPerFrame = static_cast<double>(main_->params().get(ParamId::Tempo)) / 60.0 / fs_;
        start = playerBlockStart_ * beatsPerFrame;
        end = start + static_cast<double>(kBlockSize) * static_cast<double>(playerSpeed_.load(std::memory_order_relaxed)) * beatsPerFrame;
    } else if (started && !band_.playing()) {
        // Switched on: the bar starts at the top of this block. Not under a playing band, though:
        // moving the clock would make it play every step it skipped at once, and leave it out of
        // place. There the click joins the band's beats instead.
        const int32_t bar = metronomeBar_.load(std::memory_order_relaxed);
        beat_ = std::ceil(start / bar) * bar + (end - start);
        metronome_.trigger(0, true);
        return;
    }
    const double beat = std::ceil(start);
    if (beat >= end || end <= start) return;
    const auto offset = static_cast<int32_t>((beat - start) / (end - start) * kBlockSize);
    const auto bar = static_cast<int64_t>(metronomeBar_.load(std::memory_order_relaxed));
    // The band's bars count from where it started, so the high click falls on its first beat.
    const int64_t first = band_.playing() && !playing_ ? static_cast<int64_t>(bandOrigin_) : 0;
    const int64_t inBar = ((static_cast<int64_t>(beat) - first) % bar + bar) % bar;
    metronome_.trigger(std::clamp(offset, 0, kBlockSize - 1), inBar == 0);
}

void Engine::processEvents() noexcept {
    PerformanceEvent e;
    for (int32_t i = 0; i < kMaxEventsPerBlock && events_.pop(e); ++i) dispatch(e);

    const float expression = expression_.load(std::memory_order_relaxed);
    if (expression != expressionApplied_) {
        expressionApplied_ = expression;
        capture_.addMidi(0xB0, 11, static_cast<uint8_t>(std::lround(expression * 127.0f)));
        for (PartRoute& route : routes_) {
            if (route.live) route.part->setExpression(expression);
        }
    }
    const float morph = morph_.load(std::memory_order_relaxed);
    if (morph != capturedMorph_) {
        capturedMorph_ = morph;
        capture_.addMidi(0xB0, kMorphController, static_cast<uint8_t>(std::lround(morph * 127.0f)));
    }
}

void Engine::mixParts() noexcept {
    const auto B = static_cast<size_t>(kBlockSize);
    float* L = blockL_.data();
    float* R = blockR_.data();

    // Morph: 0 Main only, 0.5 both at full level, 1 Coupled only. Each side stays at unity through
    // the middle, so the default position leaves a stacked patch as it was designed.
    const float morph = morph_.load(std::memory_order_relaxed);
    const float mainMorph = routes_[HK_PART_COUPLED].live ? std::min(1.0f, 2.0f * (1.0f - morph)) : 1.0f;

    // The band balance. The keyboard parts give way only while the band plays, so stopping it
    // brings them back. Each bus glides over about 30 ms and lands exactly on unity, so a balance
    // at the centre leaves the mix untouched.
    {
        const float balance = bandBalance_.load(std::memory_order_relaxed);
        const auto down = [](float amount) { return std::pow(10.0f, -kBandBalanceRangeDb * amount / 20.0f); };
        const float keysTarget = balance > 0.0f && band_.playing() ? down(balance) : 1.0f;
        const float bandTarget = balance < 0.0f ? down(-balance) : 1.0f;
        const float glide = 1.0f - std::exp(-static_cast<float>(kBlockSize) / (0.03f * static_cast<float>(fs_)));
        const auto approach = [glide](float& bus, float target) {
            bus += (target - bus) * glide;
            if (std::abs(bus - target) < 1e-4f) bus = target;
        };
        approach(keysBus_, keysTarget);
        approach(bandBus_, bandTarget);
        // The dream's fade. After it stops the bus stays where the fade left it, so the notes it
        // let go of at the bottom do not come back up as they ring out; the band brings it back.
        const float dreamTarget = dream_.playing() ? dream_.level() : band_.playing() ? 1.0f : dreamBus_;
        approach(dreamBus_, dreamTarget);
    }
    const float coupledMorph = std::min(1.0f, 2.0f * morph);

    renderCount_ = 0;
    for (size_t p = 0; p < routes_.size(); ++p) {
        const PartRoute& route = routes_[p];
        if (route.part != nullptr && (route.live || route.ringing)) renderOrder_[static_cast<size_t>(renderCount_++)] = static_cast<int32_t>(p);
    }

    // The live buffer takes everything but Particles, which would otherwise feed on itself. This
    // comes before the parts render because a Live cloud with no other part to read plays its own
    // grains. Frozen, it keeps to what it was doing, so it holds what was there.
    bool frozen = false;
    bool fed = false;
    liveWanted_ = false;
    for (int32_t i = 0; i < renderCount_; ++i) {
        const PartRoute& route = routes_[static_cast<size_t>(renderOrder_[static_cast<size_t>(i)])];
        const Part& part = *route.part;
        if (part.activeInstrument() != HK_INSTRUMENT_PARTICLES) {
            fed = fed || route.live;
            continue;
        }
        if (part.params().get(ParamId::ParticleSource) < static_cast<float>(kLiveParticleSource)) continue;
        liveWanted_ = true;
        frozen = frozen || part.params().get(ParamId::ParticleFreeze) >= 0.5f;
    }
    if (!frozen) live_.fed = fed;

    if (parallelCallback_ && renderCount_ >= 2) {
        workers_.run(renderCount_);
    } else {
        for (int32_t i = 0; i < renderCount_; ++i) renderPart(i);
    }

    if (liveWanted_) {
        std::fill_n(liveL_.data(), B, 0.0f);
        std::fill_n(liveR_.data(), B, 0.0f);
    }

    sendDiffers_ = false;
    dreamSendDiffers_ = false;
    // While a dream plays, and while its room rings on after (unless the band has taken its parts),
    // the band's parts are summed apart, for the dream's room.
    if (dream_.playing()) {
        dreamRoom_ = dream_.moodInfo().room;
        dreamRoomMix_ = dream_.moodInfo().roomMix;
        dreamRoomBlocks_ = static_cast<int32_t>((dreamRoom_.decaySec * 2.0f + 2.0f) * static_cast<float>(fs_)) / kBlockSize;
    } else if (dreamRoomBlocks_ > 0) {
        --dreamRoomBlocks_;
    }
    dreamApart_ = dream_.playing() || (dreamRoomBlocks_ > 0 && !band_.playing());
    if (dreamRoomBlocks_ > 0) {
        std::fill_n(dreamL_.data(), B, 0.0f);
        std::fill_n(dreamR_.data(), B, 0.0f);
    }

    // Summed in part order on this thread, so which core rendered a part cannot change the result.
    for (int32_t i = 0; i < renderCount_; ++i) {
        const auto p = static_cast<size_t>(renderOrder_[static_cast<size_t>(i)]);
        PartRoute& route = routes_[p];
        const bool isMain = p == HK_PART_MAIN;
        float* partL = isMain ? L : partL_[p].data();
        float* partR = isMain ? R : partR_[p].data();

        const PartControl& control = controls_[p];
        const float levelDb = control.levelDb.load(std::memory_order_relaxed);
        float gain = levelDb == 0.0f ? 1.0f : std::pow(10.0f, levelDb / 20.0f);
        if (isMain) gain *= mainMorph;
        gain *= p < kNumKeyboardParts ? keysBus_ : bandBus_ * dreamBus_;
        if (p == HK_PART_COUPLED) gain *= coupledMorph;
        float pan = control.pan.load(std::memory_order_relaxed);
        if (p >= kNumKeyboardParts && dream_.playing()) {
            pan = std::clamp(pan + dream_.pan(static_cast<int32_t>(p) - kNumKeyboardParts), -1.0f, 1.0f);
            gain *= dream_.room(static_cast<int32_t>(p) - kNumKeyboardParts) *
                    dream_.breathGain(static_cast<int32_t>(p) - kNumKeyboardParts);
        }
        const float targetL = gain * std::min(1.0f, 1.0f - pan);  // balance: centre stays at unity
        const float targetR = gain * std::min(1.0f, 1.0f + pan);
        applyGain(partL, partR, route.gainL, route.gainR, targetL, targetR);

        // A part's own send, as a difference from the full mix, so the usual value costs nothing.
        const bool apart = dreamApart_ && p >= kNumKeyboardParts;
        const float send = partSend(*route.part);
        if (send != 1.0f) {
            bool& differs = apart ? dreamSendDiffers_ : sendDiffers_;
            float* extraL = apart ? dreamExtraL_.data() : sendExtraL_.data();
            float* extraR = apart ? dreamExtraR_.data() : sendExtraR_.data();
            if (!differs) {
                std::fill_n(extraL, B, 0.0f);
                std::fill_n(extraR, B, 0.0f);
                differs = true;
            }
            for (size_t n = 0; n < B; ++n) {
                extraL[n] += (send - 1.0f) * partL[n];
                extraR[n] += (send - 1.0f) * partR[n];
            }
        }
        if (liveWanted_ && route.part->activeInstrument() != HK_INSTRUMENT_PARTICLES) {
            for (size_t n = 0; n < B; ++n) {
                liveL_[n] += partL[n];
                liveR_[n] += partR[n];
            }
        }
        if (!isMain) {
            float* sumL = apart ? dreamL_.data() : L;
            float* sumR = apart ? dreamR_.data() : R;
            for (size_t n = 0; n < B; ++n) {
                sumL[n] += partL[n];
                sumR[n] += partR[n];
            }
        }
    }
    if (liveWanted_ && !frozen) live_.write(liveL_.data(), liveR_.data(), kBlockSize);
}

float Engine::partSend(const Part& part) const noexcept {
    float send = part.params().get(ParamId::PartReverbSend);
    // A microphone out in the hall hears more of the room.
    if (part.activeInstrument() == HK_INSTRUMENT_ACOUSTIC) {
        const float far = std::max(0.0f, part.params().get(ParamId::MicDistance));
        if (far > 0.0f) send *= 1.0f + kMicRoomSend * far;
    }
    return send;
}

void Engine::renderPart(int32_t index) noexcept {
    const auto p = static_cast<size_t>(renderOrder_[static_cast<size_t>(index)]);
    const bool isMain = p == HK_PART_MAIN;
    routes_[p].part->render(isMain ? blockL_.data() : partL_[p].data(), isMain ? blockR_.data() : partR_[p].data());
}

int32_t Engine::soundingParts() const noexcept {
    int32_t count = 0;
    for (const PartRoute& route : routes_) count += route.part != nullptr && (route.live || route.ringing) ? 1 : 0;
    return count;
}

void Engine::startRenderWorkers(int32_t count, double callbackSeconds) {
    workers_.start(
        count, callbackSeconds,
        [](void* self, int32_t index) noexcept { static_cast<Engine*>(self)->renderPart(index); }, this);
}

void Engine::resetHealthCounters() noexcept {
    statMissedDeadlines_.store(0, std::memory_order_relaxed);
    statDeviceOverloads_.store(0, std::memory_order_relaxed);
    statShedVoices_.store(0, std::memory_order_relaxed);
}

void Engine::shedIfRequested() noexcept {
    if (!shedRequest_.exchange(false, std::memory_order_relaxed)) return;
    uint32_t shed = 0;
    for (const PartRoute& route : routes_) {
        if (route.part == nullptr || !(route.live || route.ringing)) continue;
        shed += static_cast<uint32_t>(route.part->shedVoices(std::max(1, route.part->activeVoices() / kGuardShedShare)));
    }
    statShedVoices_.fetch_add(shed, std::memory_order_relaxed);
}

void Engine::renderBlock() noexcept {
    // The first block of a take writes the current Morph, so the take starts from it.
    if (capture_.beginBlock() && capture_.framesRecorded() == 0) {
        capturedMorph_ = -1.0f;
        // With the click on, a take starts on the first beat of a bar, so played back with the
        // click (which counts from a sequence's start) it keeps the time it was played to.
        // (A playing band keeps its place: see tickMetronome.)
        if (metronomeOn_.load(std::memory_order_relaxed) && !playing_ && !band_.playing()) {
            const int32_t bar = metronomeBar_.load(std::memory_order_relaxed);
            beat_ = std::ceil(beat_ / bar) * bar;
            beatAtBlockStart_ = beat_;
        }
    }
    updateParts();
    configurePerformers();  // before the notes, so a patch and its first chord can share a block
    updatePlayer();
    processEvents();
    updatePlaying();
    shedIfRequested();
    mixParts();
    finishBlock();
    capture_.addAudio(blockL_.data(), blockR_.data(), kBlockSize);
    // After the take has its block, so the click is heard but never recorded.
    tickMetronome();
    metronome_.process(blockL_.data(), blockR_.data(), kBlockSize, metronomeLevel_.load(std::memory_order_relaxed));
    beatAtBlockStart_ = beat_;
    statPlaying_.store(playing_, std::memory_order_relaxed);
    statPlayerFrame_.store(playerFrame_, std::memory_order_relaxed);
}

void Engine::finishBlock() noexcept {
    const auto B = static_cast<size_t>(kBlockSize);
    float* L = blockL_.data();
    float* R = blockR_.data();

    // Ambience comes first, so it sits in the same room as the instruments.
    const ParameterStore& store = main_->params();
    const bool dreaming = dream_.playing();
    AmbienceSettings scene;
    scene.scene = static_cast<int32_t>(store.get(ParamId::AmbienceScene));
    scene.scene2 = static_cast<int32_t>(store.get(ParamId::AmbienceScene2));
    scene.level = store.get(ParamId::AmbienceLevel);
    scene.blend = store.get(ParamId::AmbienceBlend);
    scene.tone = store.get(ParamId::AmbienceTone);
    scene.motion = store.get(ParamId::AmbienceMotion);
    scene.distance = store.get(ParamId::AmbienceDistance);
    scene.width = store.get(ParamId::AmbienceWidth);
    scene.duck = store.get(ParamId::AmbienceDuck);
    scene.evolve = store.get(ParamId::AmbienceEvolve);
    scene.detail = store.get(ParamId::AmbienceDetail);
    scene.key = static_cast<int32_t>(store.get(ParamId::AmbienceKey));
    scene.lowCutHz = store.get(ParamId::AmbienceLowCut);
    scene.drift = store.get(ParamId::AmbienceDrift);
    scene.swell = store.get(ParamId::AmbienceSwell);
    scene.swellSeconds = store.get(ParamId::AmbienceSwellTime);
    scene.follow = store.get(ParamId::AmbienceFollow);
    // A dream brings its own surroundings, in its own room, and takes them away with its fade.
    float* sceneL = L;
    float* sceneR = R;
    if (dreaming) {
        scene = dream_.ambience();
        sceneL = dreamL_.data();
        sceneR = dreamR_.data();
    }
    if (ambience_.active(scene)) {
        float playing = 0.0f;
        for (size_t n = 0; n < B; ++n) playing = std::max({playing, std::abs(sceneL[n]), std::abs(sceneR[n])});
        ambience_.process(sceneL, sceneR, kBlockSize, scene, playing);
    }

    // The dream's room, apart from the keyboard's, and ringing on a while after the dream.
    if (dreamRoomBlocks_ > 0) {
        float* DL = dreamL_.data();
        float* DR = dreamR_.data();
        const float dreamMix = dreamRoomMix_;
        dreamReverb_.setSettings(dreamRoom_);
        for (size_t n = 0; n < B; ++n) {
            dreamSendL_[n] = dreamMix * DL[n];
            dreamSendR_[n] = dreamMix * DR[n];
        }
        if (dreamSendDiffers_) {
            for (size_t n = 0; n < B; ++n) {
                dreamSendL_[n] += dreamMix * dreamExtraL_[n];
                dreamSendR_[n] += dreamMix * dreamExtraR_[n];
            }
        }
        dreamReverb_.process(dreamSendL_.data(), dreamSendR_.data(), dreamWetL_.data(), dreamWetR_.data(), B);
        const float dreamDry = 1.0f - 0.35f * dreamMix;
        for (size_t n = 0; n < B; ++n) {
            DL[n] = dreamDry * DL[n] + kReverbSend * dreamWetL_[n];
            DR[n] = dreamDry * DR[n] + kReverbSend * dreamWetR_[n];
        }
    }

    // Room. Mix is a send into the reverb rather than a level after it: the same in a steady state
    // (the reverb is linear), but a patch with a drier room lets the existing tail ring out.
    const ParameterStore& params = main_->params();
    float mix = params.get(ParamId::ReverbMix);
    ReverbSettings rs;
    rs.size = params.get(ParamId::ReverbSize);
    rs.decaySec = params.get(ParamId::ReverbDecay);
    rs.damping = params.get(ParamId::ReverbDamping);
    rs.predelayMs = params.get(ParamId::ReverbPredelay);
    rs.type = static_cast<int32_t>(params.get(ParamId::ReverbType));
    reverb_.setSettings(rs);
    for (size_t n = 0; n < B; ++n) {
        sendL_[n] = mix * L[n];
        sendR_[n] = mix * R[n];
    }
    if (sendDiffers_) {
        for (size_t n = 0; n < B; ++n) {
            sendL_[n] += mix * sendExtraL_[n];
            sendR_[n] += mix * sendExtraR_[n];
        }
    }
    reverb_.process(sendL_.data(), sendR_.data(), wetL_.data(), wetR_.data(), B);
    const float dry = 1.0f - 0.35f * mix;  // keep perceived loudness roughly constant
    for (size_t n = 0; n < B; ++n) {
        L[n] = dry * L[n] + kReverbSend * wetL_[n];
        R[n] = dry * R[n] + kReverbSend * wetR_[n];
    }
    if (dreamRoomBlocks_ > 0) {
        for (size_t n = 0; n < B; ++n) {
            L[n] += dreamL_[n];
            R[n] += dreamR_[n];
        }
    }

    // A dream's binaural beat, dry: the room would blur the two ears into each other. Its carrier
    // is home in the third octave, in the dream's tuning.
    {
        const float beat = dreamBeat_.load(std::memory_order_relaxed);
        const float a4 = dreamA4_.load(std::memory_order_relaxed);
        const float carrier = a4 * std::pow(2.0f, static_cast<float>(48 + dream_.home() - 69) / 12.0f);
        const float level = dreaming && beat > 0.0f ? kBinauralLevel * dream_.level() : 0.0f;
        binaural_.process(L, R, kBlockSize, carrier, beat, level);
    }

    OutputSettings os;
    os.toneDb = params.get(ParamId::Tone);
    os.width = std::min(params.get(ParamId::StereoWidth), 1.5f);
    os.volumeDb = params.get(ParamId::Volume);
    os.eqLowDb = params.get(ParamId::EqLow);
    os.eqMidDb = params.get(ParamId::EqMid);
    os.eqHighDb = params.get(ParamId::EqHigh);
    os.compressor = params.get(ParamId::MasterCompressor);
    os.tape = params.get(ParamId::MasterTape);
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

    // The meter's peak mark, and the deadline itself. The average hides the one slow callback that
    // is heard as a click, so this looks at each callback.
    const float seconds = static_cast<float>(frames) / static_cast<float>(fs_);
    peakLoad_ = std::max(load, peakLoad_ * std::exp(-seconds / kPeakLoadReleaseSec));
    statPeakLoad_.store(peakLoad_, std::memory_order_relaxed);
    if (load > 1.0f) statMissedDeadlines_.fetch_add(1, std::memory_order_relaxed);

    if (shedCooldown_ > 0) {
        --shedCooldown_;
    } else if (load > kGuardLoad && loadGuard_.load(std::memory_order_relaxed)) {
        shedRequest_.store(true, std::memory_order_relaxed);
        shedCooldown_ = kGuardCooldownCallbacks;
    }
    statPeakL_.store(peakL_, std::memory_order_relaxed);
    statPeakR_.store(peakR_, std::memory_order_relaxed);
    statSustain_.store(pedals_[0], std::memory_order_relaxed);
    statSostenuto_.store(pedals_[1], std::memory_order_relaxed);
    statSoft_.store(pedals_[2], std::memory_order_relaxed);
    statInstrument_.store(main_->activeInstrument(), std::memory_order_relaxed);
    statGeneration_.store(main_->modelGeneration(), std::memory_order_relaxed);

    int32_t voices = 0;
    for (size_t p = 0; p < routes_.size(); ++p) {
        const PartRoute& route = routes_[p];
        const int32_t partVoices = route.part != nullptr && (route.live || route.ringing) ? route.part->activeVoices() : 0;
        statPartVoices_[p].store(partVoices, std::memory_order_relaxed);
        voices += partVoices;
    }
    statActiveVoices_.store(voices, std::memory_order_relaxed);
    for (int32_t i = 0; i < kNumKeys; ++i) {
        const auto k = static_cast<size_t>(i);
        float level = 0.0f;
        for (const PartRoute& route : routes_) {
            if (route.live) level = std::max(level, route.part->keyLevel(i));
        }
        statKeyLevel_[k].store(level, std::memory_order_relaxed);
        bool held = keyHeld_[k];
        for (const auto& part : playerPartHeld_) held = held || part[k];
        statKeyHeld_[k].store(held ? 1 : 0, std::memory_order_relaxed);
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
    for (const auto& entry : parts_) {
        const Part* part = entry.load(std::memory_order_acquire);
        s.rebuilding = s.rebuilding || (part != nullptr && part->rebuilding());
    }
    s.sampleRate = fs_;
    // Report the requested instrument immediately (the audio thread switches at the next block).
    s.instrument = std::clamp(static_cast<int32_t>(params().get(ParamId::Instrument) + 0.5f), 0, kNumInstruments - 1);
    s.paramGeneration = params().anyGeneration();
    s.presetIndex = presetIndex_.load(std::memory_order_relaxed);
    s.peakLoad = statPeakLoad_.load(std::memory_order_relaxed);
    s.missedDeadlines = statMissedDeadlines_.load(std::memory_order_relaxed);
    s.deviceOverloads = statDeviceOverloads_.load(std::memory_order_relaxed);
    s.shedVoices = statShedVoices_.load(std::memory_order_relaxed);
    s.renderThreads = 1 + workers_.count();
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
