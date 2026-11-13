/**
 * @file Band.cpp
 * @brief Works out each step of the band: what the guitar's hand does, and what the bass walks to.
 */
#include "band/Band.h"

#include <algorithm>
#include <cmath>

#include "core/ChordRoot.h"
#include "instruments/drums/DrumKit.h"

namespace hk {
namespace {

constexpr int32_t kBassLowest = 28;   ///< E1, a bass's open string.
constexpr int32_t kBassHighest = 50;  ///< D3: a walking line keeps below the guitar.
constexpr double kChopSeconds = 0.035;
constexpr double kBassGate = 0.92;    ///< Notes join up, with just enough of a gap to hear them speak.

bool isRest(char token) noexcept { return token == '.' || token == '\0'; }

}  // namespace

uint32_t Band::random() noexcept {
    random_ ^= random_ << 13;
    random_ ^= random_ >> 17;
    random_ ^= random_ << 5;
    return random_;
}

const char* Band::pick(std::span<const char* const> patterns) noexcept {
    if (patterns.empty()) return nullptr;
    const auto count = static_cast<float>(patterns.size());
    // Centred on Busy, and spread so that a pass is never the same pattern over and over.
    const float at = settings_.busy * (count - 1.0f) + (uniform() - 0.5f) * 1.6f;
    const auto index = static_cast<size_t>(std::clamp(at + 0.5f, 0.0f, count - 1.0f));
    return patterns[index];
}

int32_t Band::nextBar(const char*& cursor, const char*& bar) noexcept {
    bar = cursor;
    int32_t length = 0;
    while (cursor[length] != '\0' && cursor[length] != '|') ++length;
    cursor += length;
    if (*cursor == '|') ++cursor;
    return length;
}

void Band::start(double beat) noexcept {
    playing_ = true;
    endWanted_ = false;
    ending_ = false;
    origin_ = beat;
    barStart_ = 0.0;
    bar_ = 0;
    chartBar_ = 0;
    step_ = 0;
    shownBeat_ = 0;
    soundingStart_ = 0.0;
    soundingBeats_ = 4;
    shownBar_ = 0;
    shownCounting_ = false;
    slot_ = 0;
    style_ = nullptr;
    compCursor_ = nullptr;
    bassCursor_ = nullptr;
    keysCursor_ = nullptr;
    drumBar_ = nullptr;
    chordSet_ = false;
    pass_ = 0;
    countLeft_ = 0;
    introLeft_ = 0;
    tagsLeft_ = 0;
    tagging_ = false;
    tagBars_ = false;
    crashNext_ = false;
    startPending_ = true;
    leadSection_ = LeadSection::Rest;
    pianoCentre_ = 60;
    handFret_ = 5;
    lastBass_ = 36;
    eventCount_ = 0;
    forgetLeftHand();
    lesson_.reset();
    planning_ = false;
    replan_ = false;
}

void Band::stop(Sink& sink) noexcept {
    for (int32_t player = 0; player < kPlayers; ++player) {
        for (int32_t midi = 0; midi < kNotes; ++midi) {
            uint32_t& owner = owner_[static_cast<size_t>(player)][static_cast<size_t>(midi)];
            if (owner != 0) sink.noteOff(player, midi);
            owner = 0;
        }
    }
    eventCount_ = 0;
    playing_ = false;
    endWanted_ = false;
    ending_ = false;
    tagging_ = false;
    tagBars_ = false;
    lesson_.reset();
    planning_ = false;
}

void Band::forgetLeftHand() noexcept {
    leftHeld_.fill(false);
    leftSet_ = false;
}

void Band::leftHand(int32_t key, bool down, const BandSettings& settings) noexcept {
    leftHeld_[static_cast<size_t>(key)] = down;
    uint32_t classes = 0;
    int32_t lowest = -1;
    for (int32_t k = 0; k < kNumKeys; ++k) {
        if (leftHeld_[static_cast<size_t>(k)]) {
            classes |= 1u << ((k + 21) % 12);
            if (lowest < 0) lowest = k;
        }
    }
    if (lowest < 0) return;  // let go: the band stays on that chord
    const int32_t root = chordRoot(classes, (lowest + 21) % 12);
    leftChord_ = {root, root, chordKindOf(classes, root)};
    // In the blues a single finger means a seventh chord, because every chord there is one.
    const auto styles = bandStyles();
    const size_t index = static_cast<size_t>(std::clamp(settings.style, 0, static_cast<int32_t>(styles.size()) - 1));
    if (leftChord_.kind == ChordKind::Major && std::string_view(styles[index].family) == "Blues") {
        leftChord_.kind = ChordKind::Dom7;
    }
    leftSet_ = true;
}

double Band::stepTime(int32_t step) const noexcept {
    const int32_t steps = style_->stepsPerBeat;
    const int32_t beat = step / steps;
    const int32_t inBeat = step % steps;
    const double swing = settings_.swing >= 0.0f ? settings_.swing : style_->swing;
    double offset = static_cast<double>(inBeat) / steps;
    if (steps == 2 && inBeat == 1) {
        offset = swing;
    } else if (steps == 4) {
        offset = (inBeat / 2) * 0.5 + (inBeat % 2) * swing * 0.5;
    }
    return barStart_ + beat + offset;
}

double Band::late() noexcept {
    // Up to 12 ms either way at full Feel. A person does not land to the sample, and neither should this.
    const double seconds = 0.012 * static_cast<double>(settings_.feel) * (2.0 * static_cast<double>(uniform()) - 1.0);
    return seconds * static_cast<double>(tempo_) / 60.0;
}

void Band::currentChords(float through, BandChord& chord, BandChord& next, double& beatsLeft) noexcept {
    const int32_t chartBar = chart_->bars > 0 ? bar_ % chart_->bars : 0;
    chartBar_ = chartBar;
    int32_t found = 0;
    for (int32_t s = 0; s < chart_->count; ++s) {
        const BandChart::Slot& slot = chart_->slots[static_cast<size_t>(s)];
        if (slot.bar > chartBar || (slot.bar == chartBar && slot.position > through + 1e-4f)) break;
        found = s;
    }
    slot_ = found;
    chord = chart_->slots[static_cast<size_t>(found)].chord;
    const int32_t following = found + 1 < chart_->count ? found + 1 : 0;
    const BandChart::Slot& after = chart_->slots[static_cast<size_t>(following)];
    next = after.chord;
    const double barsAway = found + 1 < chart_->count
                                ? static_cast<double>(after.bar - chartBar) + static_cast<double>(after.position - through)
                                : static_cast<double>(chart_->bars - chartBar) - static_cast<double>(through);
    beatsLeft = barsAway * style_->beatsPerBar;
    if (leftSet_) {
        chord = leftChord_;
        next = leftChord_;
        beatsLeft = (1.0 - static_cast<double>(through)) * style_->beatsPerBar;
    }
}

void Band::push(const Event& event) noexcept {
    if (eventCount_ < kMaxEvents) events_[static_cast<size_t>(eventCount_++)] = event;
}

void Band::note(int32_t player, int32_t midi, float velocity, double at, double length) noexcept {
    if (midi < 0 || midi >= kNotes) return;
    if (player == kGuitar) velocity *= guitarLevel_;
    const uint32_t id = nextId_++;
    push({at, id, std::clamp(velocity, 0.05f, 1.0f), static_cast<int16_t>(midi), static_cast<uint8_t>(player), EventKind::On});
    if (length > 0.0) push({at + length, id, 0.0f, static_cast<int16_t>(midi), static_cast<uint8_t>(player), EventKind::Off});
}

void Band::releaseGuitar(double at) noexcept {
    push({at, 0, 0.0f, 0, static_cast<uint8_t>(kGuitar), EventKind::ReleaseAll});
}

void Band::strum(double at, int32_t first, int32_t last, bool down, float velocity, float spreadMs, double length) noexcept {
    const double spread = static_cast<double>(spreadMs) * 1e-3 * static_cast<double>(tempo_) / 60.0;
    double when = at;
    const int32_t begin = down ? first : last;
    const int32_t end = down ? last + 1 : first - 1;
    const int32_t step = down ? 1 : -1;
    for (int32_t s = begin; s != end; s += step) {
        const int32_t midi = voicing_.notes[static_cast<size_t>(s)];
        if (midi < 0) continue;
        // The hand speeds up and loses weight across the strings.
        note(kGuitar, midi, velocity * (0.9f + 0.2f * uniform()), when, length);
        when += spread;
        velocity *= 0.97f;
    }
}

void Band::pluck(int32_t string, double at, float velocity) noexcept {
    const int32_t midi = voicing_.notes[static_cast<size_t>(voicing_.soundingString(string))];
    note(kGuitar, midi, velocity * (0.92f + 0.16f * uniform()), at, 0.0);
}

void Band::comp(char token, double at, double nextHit) noexcept {
    const double beatSeconds = 60.0 / static_cast<double>(tempo_);
    const double gate = style_->gateBeats > 0.0f ? static_cast<double>(style_->gateBeats) : 0.0;
    const double chop = kChopSeconds / beatSeconds;
    const float spread = style_->strumMs;
    const int32_t top = GuitarVoicing::kStrings - 1;
    // An up-strum only reaches the strings nearest the hand.
    const int32_t upper = std::max(0, top - 3);

    switch (token) {
        case 'D': releaseGuitar(at); strum(at, 0, top, true, 0.74f, spread, gate); break;
        case 'd': releaseGuitar(at); strum(at, 0, top, true, 0.55f, spread, gate); break;
        case 'U': strum(at, upper, top, false, 0.6f, spread * 0.8f, gate); break;
        case 'u': strum(at, upper, top, false, 0.44f, spread * 0.8f, gate); break;
        case 'C': releaseGuitar(at); strum(at, 0, top, true, 0.66f, spread, gate); break;
        case 'c': releaseGuitar(at); strum(at, 0, top, true, 0.5f, spread, gate); break;
        case 'X': releaseGuitar(at); strum(at, 0, top, true, 0.6f, 2.0f, chop); break;
        case 'x': releaseGuitar(at); strum(at, 0, top, true, 0.38f, 2.0f, chop); break;
        case 'T':
            note(kGuitar, voicing_.notes[static_cast<size_t>(voicing_.bassString)], 0.68f, at, gate);
            break;
        case 'A': note(kGuitar, voicing_.altBass, 0.62f, at, gate); break;
        case 'P':
            note(kGuitar, voicing_.notes[static_cast<size_t>(voicing_.bassString)], 0.7f, at, gate);
            pluck(top, at, 0.62f);
            break;
        case 'e': case 'f': case 'g': {
            const int32_t root = voicing_.notes[static_cast<size_t>(voicing_.bassString)];
            const int32_t upperNote = root + (token == 'e' ? 7 : token == 'f' ? 9 : 10);
            const double length = nextHit - at;
            releaseGuitar(at);
            note(kGuitar, root, 0.66f, at, length * 0.85);
            note(kGuitar, upperNote, 0.6f, at + 0.003, length * 0.85);
            break;
        }
        default:
            if (token >= '1' && token <= '6') pluck('6' - token, at, 0.56f);
            break;
    }
}

int32_t Band::nearestBass(int32_t pitchClass, int32_t target) const noexcept {
    int32_t best = kBassLowest + ((pitchClass - kBassLowest % 12 + 12) % 12);
    for (int32_t note = best; note <= kBassHighest; note += 12) {
        if (std::abs(note - target) < std::abs(best - target)) best = note;
    }
    return best;
}

void Band::bassPattern(char token, double at, double length, const BandChord& chord, const BandChord& next) noexcept {
    const int32_t root = nearestBass(chord.bass, 34);
    const ChordTones tones = chordTones(chord.kind);
    int32_t midi = root;
    switch (token) {
        case 'R': break;
        case 'F': midi = root + tones.fifth <= kBassHighest - 5 ? root + tones.fifth : root - (12 - tones.fifth); break;
        case 'L': midi = root - (12 - tones.fifth) >= kBassLowest ? root - (12 - tones.fifth) : root + tones.fifth; break;
        case 'O': midi = root + 12; break;
        case '3': midi = root + tones.third; break;
        case '5': midi = root + tones.fifth; break;
        case '6': midi = root + 9; break;
        case '7': midi = root + tones.seventh; break;
        case 'a': midi = nearestBass(next.bass, root) - 1; break;
        default: return;
    }
    const float accent = token == 'R' ? 0.72f : 0.62f;
    note(kBass, midi, accent * (0.92f + 0.16f * uniform()), at, length * kBassGate);
    lastBass_ = midi;
}

void Band::walk(double at, const BandChord& chord, const BandChord& next, double beatsLeft, bool chordChanged) noexcept {
    const int32_t from = lastBass_;
    int32_t midi = from;
    if (chordChanged) {
        midi = nearestBass(chord.bass, from);
        if (midi == from) midi = midi + 12 <= kBassHighest ? midi + 12 : midi - 12 >= kBassLowest ? midi - 12 : midi;
        walkDirection_ = midi < 38 ? 1 : -1;
    } else if (beatsLeft <= 1.01) {
        // The last beat points at the next root: from a semitone away, or from its fifth.
        const int32_t target = nearestBass(next.bass, from);
        const float choice = uniform();
        if (choice < 0.55f) {
            midi = from <= target ? target - 1 : target + 1;
        } else if (choice < 0.8f) {
            midi = from <= target ? target + 1 : target - 1;
        } else {
            midi = target + 7 <= kBassHighest ? target + 7 : target - 5;
        }
        if (midi == from) midi = from <= target ? target + 1 : target - 1;
    } else {
        // Strong beats want a chord tone, weak ones any note of the scale.
        const ChordTones tones = chordTones(chord.kind);
        const uint32_t scale = chordScale(chord.kind);
        const bool strong = static_cast<int32_t>(std::lround(at - barStart_)) % 2 == 0;
        if (from + walkDirection_ * 5 > kBassHighest) walkDirection_ = -1;
        if (from + walkDirection_ * 5 < kBassLowest) walkDirection_ = 1;
        for (int32_t distance = 1; distance <= 7; ++distance) {
            const int32_t candidate = from + walkDirection_ * distance;
            const int32_t interval = (candidate - chord.root + 120) % 12;
            const bool isTone = interval == 0 || interval == tones.third || interval == tones.fifth || interval == tones.seventh;
            const bool inScale = ((scale >> interval) & 1u) != 0;
            if (strong ? isTone : inScale) {
                midi = candidate;
                break;
            }
        }
    }
    midi = std::clamp(midi, kBassLowest, kBassHighest);
    const float accent = chordChanged ? 0.74f : 0.64f;
    note(kBass, midi, accent * (0.92f + 0.16f * uniform()), at, kBassGate);
    // Sometimes a ghost of the same note, on the last triplet of the beat, kicks the line along.
    if (!chordChanged && uniform() < settings_.busy * 0.22f) {
        note(kBass, midi, 0.34f, at + 2.0 / 3.0, 0.3);
    }
    lastBass_ = midi;
}

void Band::beginBar() noexcept {
    const auto styles = bandStyles();
    const size_t index = static_cast<size_t>(std::clamp(settings_.style, 0, static_cast<int32_t>(styles.size()) - 1));
    guitarLevel_ = leadOn() ? 0.85f : 1.0f;
    if (style_ != &styles[index]) {
        style_ = &styles[index];
        compCursor_ = nullptr;
        bassCursor_ = nullptr;
        keysCursor_ = nullptr;
        chordSet_ = false;  // the new style takes its own grip on the chord
        replan_ = true;     // and a lesson its own bar length
    }
    if (compCursor_ == nullptr || *compCursor_ == '\0') compCursor_ = pick(style_->comp);
    if (bassCursor_ == nullptr || *bassCursor_ == '\0') bassCursor_ = pick(style_->bassPatterns);
    if (keysCursor_ == nullptr || *keysCursor_ == '\0') keysCursor_ = pick(style_->keys);
    compLength_ = compCursor_ != nullptr ? nextBar(compCursor_, compBar_) : 0;
    bassLength_ = bassCursor_ != nullptr ? nextBar(bassCursor_, bassBar_) : 0;
    keysLength_ = keysCursor_ != nullptr ? nextBar(keysCursor_, keysBar_) : 0;
    if (!style_->drums.empty()) {
        const int32_t groups = static_cast<int32_t>(style_->drums.size()) / (style_->drumPairs ? 2 : 1);
        const auto count = static_cast<float>(groups);
        const float at = settings_.busy * (count - 1.0f) + (uniform() - 0.5f) * 1.2f;
        const auto group = static_cast<int32_t>(std::clamp(at + 0.5f, 0.0f, count - 1.0f));
        const int32_t index = style_->drumPairs ? group * 2 + (bar_ & 1) : group;
        drumBar_ = &style_->drums[static_cast<size_t>(index)];
    } else {
        drumBar_ = nullptr;
    }

    if (startPending_) {
        startPending_ = false;
        lead_.reset(settings_.seed, settings_.lead);
        countLeft_ = std::max(0, settings_.countIn);
        // From the loop's first bar, as endBar comes back to it: a bar the chart has.
        int32_t first = 0, last = 0;
        loopBars(first, last);
        if (first > 0) bar_ = first;
        if (settings_.intro == 1 && arranges()) {
            introLeft_ = kArrangedBars;
            bar_ = chart_->bars - kArrangedBars;
        }
    }
    if (countLeft_ > 0) {
        // Sticks on every beat, whoever is muted, so you know where one is.
        for (int32_t beat = 0; beat < style_->beatsPerBar; ++beat) {
            note(kDrums, DrumKit::kSideStick, beat == 0 ? 0.8f : 0.6f, barStart_ + beat, 0.2);
        }
        return;
    }

    if (!endWanted_) return;
    if (settings_.ending == 1 && !tagging_ && introLeft_ == 0 && arranges()) {
        // A tag: finish this time round, then the last bars again before the last chord. Asked for
        // just as a time round begins, the round it closes is the one finished: tag now.
        endWanted_ = false;
        tagging_ = true;
        tagsLeft_ = kTagRepeats;
        if (bar_ == 0 && pass_ > 0) {
            --tagsLeft_;
            bar_ = chart_->bars - kArrangedBars;
            tagBars_ = true;
        }
        return;
    }
    // The last chord: the first of the chart, which is home, and held across a slow hand.
    endWanted_ = false;
    ending_ = true;
    leftSet_ = false;
    const BandChord home = chart_->slots[0].chord;
    voicing_ = voiceChord(home, style_->grips == GripFamily::Shell ? GripFamily::Jazz : style_->grips, handFret_);
    const double at = barStart_ + late();
    releaseGuitar(at);
    strum(at, 0, GuitarVoicing::kStrings - 1, true, 0.7f, 26.0f, 0.0);
    if (style_->bass != BassLine::None && hears(kBass)) note(kBass, nearestBass(home.bass, 34), 0.72f, at, style_->beatsPerBar * 1.4);
    if (hears(kDrums) && !style_->drums.empty()) {
        note(kDrums, DrumKit::kKick, 0.8f, at, 0.2);
        note(kDrums, DrumKit::kCrash, 0.7f, at, 0.2);
    }
    if (lessonOn()) {
        lesson_.dropUnsent(barStart_);
        lesson_.planEnding(barStart_, style_->beatsPerBar * 1.4, home, chart_->slots[0].name.data(),
                           settings_.compVoicing, pass_);
        planning_ = false;
    } else if (leadOn() && hears(kKeys)) {
        // The soloist's last note, over the band's last chord.
        const double length = style_->beatsPerBar * 1.4;
        const int32_t count = lead_.finish(home, at, length, leadNotes_);
        for (int32_t i = 0; i < count; ++i) {
            const LeadNote& n = leadNotes_[static_cast<size_t>(i)];
            note(kKeys, n.midi, n.velocity, n.at, n.length);
        }
        if (settings_.lead == LeadMode::TwoHands) leadShell(home, at, length, 0.4f);
    } else if (hears(kKeys) && !style_->keys.empty()) {
        voicePiano(home);
        for (const int32_t midi : pianoNotes_) note(kKeys, midi, 0.62f, at, style_->beatsPerBar * 1.4);
    }
    endAt_ = barStart_ + style_->beatsPerBar * 1.5;
}

void Band::playStep() noexcept {
    if (step_ == 0) beginBar();
    if (ending_ || countLeft_ > 0) return;

    const int32_t stepsPerBar = style_->beatsPerBar * style_->stepsPerBeat;
    const float through = static_cast<float>(step_) / static_cast<float>(stepsPerBar);
    BandChord chord, next;
    double beatsLeft = 0.0;
    currentChords(through, chord, next, beatsLeft);

    const bool changed = !chordSet_ || !(chord == chord_);
    const bool newBar = step_ == 0;
    if (changed) {
        chord_ = chord;
        chordSet_ = true;
        voicing_ = voiceChord(chord, style_->grips, handFret_);
        handFret_ = voicing_.fret;
    }

    const double at = stepTime(step_);
    const char compToken = step_ < compLength_ ? compBar_[step_] : '.';
    // The old chord stops at the change, or it would ring on over the new bass.
    if (changed && style_->gateBeats <= 0.0f) releaseGuitar(at);
    if (!isRest(compToken) && hears(kGuitar)) {
        double nextHit = barStart_ + style_->beatsPerBar;
        for (int32_t s = step_ + 1; s < compLength_; ++s) {
            if (!isRest(compBar_[s])) {
                nextHit = stepTime(s);
                break;
            }
        }
        comp(compToken, at + std::max(0.0, late()), nextHit);
    }

    if (changed || newBar) voicePiano(chord);
    if (newBar && leadOn()) planLead();
    const bool twoHands = leadOn() && settings_.lead == LeadMode::TwoHands && leadSection_ != LeadSection::Rest;
    // In a lesson the pianist plays the lesson's hits instead (playLesson). Under a lead the keys
    // play the tune, and a pianist's left hand keeps the comping in shells.
    if (!lessonOn() && keysLength_ > 0 && step_ < keysLength_ && hears(kKeys) && !isRest(keysBar_[step_])) {
        double nextHit = barStart_ + style_->beatsPerBar;
        for (int32_t s = step_ + 1; s < keysLength_; ++s) {
            if (!isRest(keysBar_[s])) {
                nextHit = stepTime(s);
                break;
            }
        }
        if (!leadOn() || (settings_.lead == LeadMode::TwoHands && leadSection_ == LeadSection::Rest)) {
            piano(keysBar_[step_], at + std::max(0.0, late()), nextHit);
        } else if (twoHands) {
            const double hit = at + std::max(0.0, late());
            leadShell(chord, hit, std::min(nextHit - hit, 1.6) * 0.8, keysBar_[step_] == 'C' ? 0.42f : 0.32f);
        }
    }
    if (twoHands && style_->keys.empty() && changed && hears(kKeys)) {
        leadShell(chord, at + std::max(0.0, late()), std::min(beatsLeft, 4.0) * 0.9, 0.36f);
    }
    if (drumBar_ != nullptr && hears(kDrums)) {
        // A fill leads into the top of the chart, from the end of the last bar.
        int32_t firstBar = 0, lastBar = 0;
        loopBars(firstBar, lastBar);
        const int32_t fillFrom = stepsPerBar - style_->stepsPerBeat * 2;
        if (step_ == fillFrom && chartBar_ == lastBar && uniform() < 0.3f + 0.6f * settings_.busy) crashNext_ = true;
        if (crashNext_ && step_ >= fillFrom && chartBar_ == lastBar) {
            drumFill(at);
        } else {
            drummer(at, stepTime(step_ + 1 < stepsPerBar ? step_ + 1 : step_) - stepTime(step_));
        }
    }

    if (!hears(kBass)) {
        // The line carries on silently, so the bass comes back in the right place when unmuted.
    } else if (style_->bass == BassLine::Walking) {
        if (step_ % style_->stepsPerBeat == 0) {
            const bool beatOne = changed || (newBar && beatsLeft >= style_->beatsPerBar);
            walk(at + late() * 0.5, chord, next, beatsLeft, beatOne);
        }
    } else if (style_->bass == BassLine::Pattern) {
        const char token = step_ < bassLength_ ? bassBar_[step_] : '.';
        if (!isRest(token)) {
            int32_t s = step_ + 1;
            while (s < bassLength_ && isRest(bassBar_[s])) ++s;
            const double length = stepTime(s) - stepTime(step_);
            bassPattern(token, at + late() * 0.5, length, chord, next);
        }
    }
}

void Band::drummer(double at, double length) noexcept {
    (void)length;
    const DrumBar& bar = *drumBar_;
    const auto lane = [&](const char* text) -> char {
        if (text == nullptr) return '.';
        for (int32_t i = 0; i < step_; ++i) {
            if (text[i] == '\0') return '.';
        }
        return text[step_];
    };
    const auto strength = [](char token) { return token == 'X' ? 0.85f : token == 'x' ? 0.6f : 0.3f; };
    const auto strike = [&](int32_t midi, float velocity) {
        note(kDrums, midi, velocity * (0.92f + 0.16f * uniform()), at + late() * 0.4, 0.1);
    };
    if (crashNext_ && step_ == 0) {
        strike(DrumKit::kCrash, 0.7f);
        strike(DrumKit::kKick, 0.8f);
        crashNext_ = false;
    }

    const char time = lane(bar.time);
    if (time == 'W') {
        const double left = barStart_ + style_->beatsPerBar - at;
        note(kDrums, DrumKit::kSwirl, 0.6f, at, left);
    } else if (time == 'O') {
        strike(DrumKit::kHatOpen, 0.6f);
    } else if (!isRest(time)) {
        strike(style_->timeNote, strength(time));
    }
    if (const char foot = lane(bar.foot); !isRest(foot)) strike(DrumKit::kHatPedal, 0.5f);
    switch (const char snare = lane(bar.snare)) {
        case 'r': strike(DrumKit::kRimShot, 0.8f); break;
        case 's': strike(DrumKit::kSideStick, 0.62f); break;
        case 'c': strike(DrumKit::kClave, 0.7f); break;
        case 'X': case 'x': case 'o': strike(DrumKit::kSnare, strength(snare)); break;
        default: break;
    }
    if (const char kick = lane(bar.kick); !isRest(kick)) strike(DrumKit::kKick, strength(kick));
    switch (lane(bar.perc)) {
        case 'c': strike(DrumKit::kClave, 0.7f); break;
        case 'b': strike(DrumKit::kCowbell, 0.6f); break;
        case 'h': strike(DrumKit::kCongaHigh, 0.65f); break;
        case 'l': strike(DrumKit::kCongaLow, 0.7f); break;
        case 'm': strike(DrumKit::kCongaMute, 0.6f); break;
        case 'g': strike(DrumKit::kBongoHigh, 0.6f); break;
        case 'j': strike(DrumKit::kBongoLow, 0.6f); break;
        case 's': strike(DrumKit::kShaker, 0.55f); break;
        case 't': strike(DrumKit::kTambourine, 0.5f); break;
        case 'k': strike(DrumKit::kBlock, 0.6f); break;
        default: break;
    }
}

void Band::drumFill(double at) noexcept {
    // Down the kit, snare to floor tom, with a rest now and then so it breathes.
    if (uniform() < 0.2f) return;
    const int32_t steps = style_->beatsPerBar * style_->stepsPerBeat;
    const float through = static_cast<float>(step_ - (steps - style_->stepsPerBeat * 2)) / static_cast<float>(style_->stepsPerBeat * 2);
    const int32_t midi = through < 0.35f ? DrumKit::kSnare : through < 0.6f ? DrumKit::kTomHigh : through < 0.8f ? DrumKit::kTomMid : DrumKit::kTomLow;
    note(kDrums, midi, (0.55f + 0.3f * through) * (0.92f + 0.16f * uniform()), at + late() * 0.4, 0.1);
    if (step_ % style_->stepsPerBeat == 0) note(kDrums, DrumKit::kKick, 0.6f, at, 0.1);
}

void Band::voicePiano(const BandChord& chord) noexcept {
    const ChordTones tones = chordTones(chord.kind);
    const bool jazz = style_->grips == GripFamily::Jazz || style_->grips == GripFamily::Shell;
    // Rootless, as a pianist plays beside a bass: the third, the seventh and colours. A plain style
    // keeps to a triad, which sounds right over open strings.
    int32_t ninth = 2;
    if (chord.kind == ChordKind::Dom7b9 || chord.kind == ChordKind::HalfDim) ninth = 1;
    if (chord.kind == ChordKind::Dom7s9) ninth = 3;
    const std::array<int32_t, 4> rootlessA = {tones.third, tones.fifth, tones.seventh, ninth + 12};
    const std::array<int32_t, 4> rootlessB = {tones.seventh, ninth + 12, tones.third + 12, tones.fifth + 12};
    const std::array<int32_t, 4> triad = {0, tones.third, tones.fifth, 12};

    int32_t best = 1 << 30;
    for (const auto* shape : {jazz ? &rootlessA : &triad, jazz ? &rootlessB : &triad}) {
        for (int32_t octave = 3; octave <= 5; ++octave) {
            const int32_t base = 12 * (octave + 1) + chord.root;
            const int32_t centre = base + ((*shape)[0] + (*shape)[3]) / 2;
            if (base + (*shape)[0] < 48 || base + (*shape)[3] > 79) continue;
            const int32_t distance = std::abs(centre - pianoCentre_);
            if (distance < best) {
                best = distance;
                for (size_t i = 0; i < 4; ++i) pianoNotes_[i] = base + (*shape)[i];
            }
        }
    }
    pianoCentre_ = (pianoNotes_[0] + pianoNotes_[3]) / 2;
}

void Band::piano(char token, double at, double nextHit) noexcept {
    const float velocity = token == 'C' ? 0.6f : 0.42f;
    const double length = std::min(nextHit - at, 1.6) * 0.8;
    for (size_t i = 0; i < pianoNotes_.size(); ++i) {
        note(kKeys, pianoNotes_[i], velocity * (0.92f + 0.16f * uniform()), at + 0.002 * static_cast<double>(i), length);
    }
}

void Band::endBar() noexcept {
    barStart_ += style_->beatsPerBar;
    step_ = 0;
    if (countLeft_ > 0) {
        --countLeft_;  // the chart has not started yet
        return;
    }
    if (introLeft_ > 0) {
        // The intro is the chart's end, played first: from its last bar to the top, not a time round.
        --introLeft_;
        bar_ = introLeft_ == 0 ? 0 : bar_ + 1;
        return;
    }
    bool round = false;
    const int32_t following = followingBar(bar_, round);
    if (round && tagging_) {
        if (tagsLeft_ > 0) {
            --tagsLeft_;
            bar_ = chart_->bars - kArrangedBars;
            tagBars_ = true;
        } else {
            bar_ = following;
            endWanted_ = true;  // the home chord, on the top
        }
        return;
    }
    if (round) {
        ++pass_;
        bar_ = following;
        if (settings_.choruses > 0 && pass_ >= settings_.choruses) {
            if (settings_.ending == 1 && arranges()) {
                // The last time round is done: straight into the tag, as the band would.
                tagging_ = true;
                tagsLeft_ = kTagRepeats - 1;
                bar_ = chart_->bars - kArrangedBars;
                tagBars_ = true;
            } else {
                endWanted_ = true;
            }
        }
    } else {
        ++bar_;
    }
}

void Band::fire(double position, Sink& sink) noexcept {
    int32_t kept = 0;
    for (int32_t i = 0; i < eventCount_; ++i) {
        const Event& event = events_[static_cast<size_t>(i)];
        if (event.at > position) {
            if (kept != i) events_[static_cast<size_t>(kept)] = event;
            ++kept;
            continue;
        }
        auto& owners = owner_[event.player];
        const auto midi = static_cast<size_t>(event.midi);
        switch (event.kind) {
            case EventKind::On:
                // A string is damped by the finger that plays it again.
                if (owners[midi] != 0) sink.noteOff(event.player, event.midi);
                sink.noteOn(event.player, event.midi, event.velocity);
                owners[midi] = event.id;
                break;
            case EventKind::Off:
                if (owners[midi] == event.id) {
                    sink.noteOff(event.player, event.midi);
                    owners[midi] = 0;
                }
                break;
            case EventKind::ReleaseAll:
                for (int32_t m = 0; m < kNotes; ++m) {
                    if (owners[static_cast<size_t>(m)] != 0) {
                        sink.noteOff(event.player, m);
                        owners[static_cast<size_t>(m)] = 0;
                    }
                }
                break;
        }
    }
    eventCount_ = kept;
}

void Band::tick(double beat, float tempo, const BandChart* chart, const BandSettings& settings, Sink& sink) noexcept {
    if (!playing_ || chart == nullptr || chart->count == 0) return;
    chart_ = chart;
    settings_ = settings;
    tempo_ = std::max(tempo, 20.0f);
    const double position = beat - origin_;

    if (ending_ && position >= endAt_) {
        stop(sink);
        return;
    }
    while (!ending_) {
        if (style_ == nullptr) {
            playStep();
        } else {
            if (step_ >= style_->beatsPerBar * style_->stepsPerBeat) endBar();
            if (stepTime(step_) > position + kLookahead) break;
            playStep();
        }
        if (!ending_) ++step_;
    }
    if (style_ != nullptr) {
        // What is shown goes by the bar `position` is in. The loop above has already moved barStart_,
        // the count-in and (a moment before the bar line) the chart bar on to the next one, and
        // counting from those showed beat one for the end of every bar.
        const bool begun = position >= barStart_;
        if (begun) {
            soundingStart_ = barStart_;
            soundingBeats_ = style_->beatsPerBar;
            shownBar_ = chartBar_;
            shownCounting_ = countLeft_ > 0;
        }
        // A last chord is held on its first beat, not counted through.
        const double into = ending_ && begun ? 0.0 : position - soundingStart_;
        shownBeat_ = std::clamp(static_cast<int32_t>(into), 0, soundingBeats_ - 1);
    }
    if (lessonOn() && style_ != nullptr) {
        const bool changed = chart_ != planChart_ || settings_.compVoicing != planVoicing_ ||
                             settings_.compRhythm != planRhythm_ || settings_.loopFirst != planLoopFirst_ ||
                             settings_.loopLast != planLoopLast_ || std::abs(lessonSwing() - planSwing_) > 1e-6;
        if (!ending_ && (!planning_ || replan_ || changed)) replanLesson();
        // Two bars ahead and a beat: enough to see a change coming and get a hand to it.
        if (planning_ && !ending_) planLesson(position + 2.0 * style_->beatsPerBar + 1.0);
    } else if (planning_ || lesson_.count() > 0) {
        lesson_.reset();
        planning_ = false;
    }
    playLesson(position);
    fire(position, sink);
}

// ---- The lead ---------------------------------------------------------------------------------

void Band::planLead() noexcept {
    if (lead_.mode() != settings_.lead) lead_.reset(settings_.seed, settings_.lead);
    LeadSection section = LeadSection::Head;
    int32_t soloChorus = 0;
    if (introLeft_ > 0) {
        section = LeadSection::Rest;  // a pianist's intro, or a soloist waiting for the top
    } else if (tagBars_) {
        section = LeadSection::Head;  // the tag repeats the tune's last bars
    } else if (settings_.choruses > 0) {
        // The head, solos, and the head again on the last time round.
        const bool head = pass_ == 0 || (settings_.choruses >= 2 && pass_ >= settings_.choruses - 1);
        section = head ? LeadSection::Head : LeadSection::Solo;
        soloChorus = std::max(0, pass_ - 1);
    } else {
        section = pass_ % kHeadEvery == 0 ? LeadSection::Head : LeadSection::Solo;
        soloChorus = std::max(0, pass_ % kHeadEvery - 1);
    }
    leadSection_ = section;

    LeadBar bar;
    bar.start = barStart_;
    bar.chartBar = chartBar_;
    bar.section = section;
    bar.soloChorus = soloChorus;
    bar.swing = style_->stepsPerBeat == 2 ? (settings_.swing >= 0.0f ? settings_.swing : style_->swing) : 0.5;
    bar.busy = settings_.busy;
    bar.feel = settings_.feel;
    bar.tempo = tempo_;
    bar.held = leftSet_ ? &leftChord_ : nullptr;
    // Planned whether heard or not, so a soloist unmuted comes back in its place in the tune.
    const int32_t count = lead_.planBar(bar, *style_, *chart_, leadNotes_);
    if (!hears(kKeys)) return;
    for (int32_t i = 0; i < count; ++i) {
        const LeadNote& n = leadNotes_[static_cast<size_t>(i)];
        note(kKeys, n.midi, n.velocity, n.at, n.length);
    }
}

void Band::leadShell(const BandChord& chord, double at, double length, float velocity) noexcept {
    std::array<int32_t, 3> notes{};
    const int32_t count = lead_.shell(chord, *style_, notes);
    for (int32_t i = 0; i < count; ++i) {
        note(kKeys, notes[static_cast<size_t>(i)], velocity * (0.92f + 0.16f * uniform()), at + 0.002 * static_cast<double>(i), length);
    }
}

// ---- Comping lessons --------------------------------------------------------------------------

void Band::loopBars(int32_t& first, int32_t& last) const noexcept {
    const int32_t bars = chart_->bars > 0 ? chart_->bars : 1;
    first = settings_.loopFirst >= 0 ? std::min(settings_.loopFirst, bars - 1) : 0;
    last = settings_.loopLast >= 0 ? std::min(settings_.loopLast, bars - 1) : bars - 1;
    // Back to front, the band has always gone round the first bar alone; say so, so that the fill
    // into the top of the loop looks for that bar and not for one it never reaches.
    if (last < first) last = first;
}

int32_t Band::followingBar(int32_t bar, bool& round) const noexcept {
    const int32_t bars = chart_->bars > 0 ? chart_->bars : 1;
    const int32_t at = (bar + 1) % bars;
    int32_t first = 0, last = 0;
    loopBars(first, last);
    // Off the end of the chart or the loop, and also from a bar before a loop set while it played:
    // going to the loop's first bar is a time round whichever side it is reached from.
    round = at == 0 || at > last || at < first;
    return round ? first : at;
}

int32_t Band::chordsOfBar(int32_t chartBar, std::span<CompChange> out) const noexcept {
    const BandChart& chart = *chart_;
    const auto beats = static_cast<double>(style_->beatsPerBar);
    int32_t found = 0;
    for (int32_t s = 0; s < chart.count; ++s) {
        const BandChart::Slot& slot = chart.slots[static_cast<size_t>(s)];
        if (slot.bar > chartBar || (slot.bar == chartBar && slot.position > 1e-4f)) break;
        found = s;
    }
    int32_t count = 0;
    const BandChart::Slot& start = chart.slots[static_cast<size_t>(found)];
    out[static_cast<size_t>(count++)] = {start.chord, 0.0, found, start.bar == chartBar};
    for (int32_t s = found + 1; s < chart.count && count < static_cast<int32_t>(out.size()); ++s) {
        const BandChart::Slot& slot = chart.slots[static_cast<size_t>(s)];
        if (slot.bar != chartBar) break;
        out[static_cast<size_t>(count++)] = {slot.chord, static_cast<double>(slot.position) * beats, s, true};
    }
    return count;
}

double Band::lessonSwing() const noexcept {
    // Eighths swing as the band does; a style in sixteenths keeps its eighths straight, and one in
    // triplets puts the off-beat on the last triplet.
    if (style_->stepsPerBeat == 3) return 2.0 / 3.0;
    if (style_->stepsPerBeat != 2) return 0.5;
    return settings_.swing >= 0.0f ? settings_.swing : style_->swing;
}

void Band::replanLesson() noexcept {
    const int32_t bars = chart_->bars > 0 ? chart_->bars : 1;
    // From the bar begun last: during a count-in, the chart's first bar after it.
    planStart_ = barStart_ + countLeft_ * style_->beatsPerBar;
    // That is the next bar once the last step of this one is worked out, and what this one still
    // has to play is kept: it goes with notes the band has already sent on their way.
    lesson_.dropUnsent(planStart_);
    planBar_ = bar_ % bars;
    planPass_ = pass_;
    planFirst_ = lesson_.lastSentAt() < planStart_ - 1.0;
    planChart_ = chart_;
    planVoicing_ = settings_.compVoicing;
    planRhythm_ = settings_.compRhythm;
    planLoopFirst_ = settings_.loopFirst;
    planLoopLast_ = settings_.loopLast;
    planSwing_ = lessonSwing();
    planning_ = true;
    replan_ = false;
}

void Band::planLesson(double until) noexcept {
    std::array<CompChange, 16> changes{};
    std::array<CompChange, 16> next{};
    const int32_t beats = style_->beatsPerBar;
    for (int32_t guard = 0; planStart_ < until && guard < 4; ++guard) {
        const int32_t count = chordsOfBar(planBar_, changes);
        bool round = false;
        const int32_t following = followingBar(planBar_, round);
        chordsOfBar(following, next);
        lesson_.planBar(planStart_, beats, std::span<const CompChange>(changes.data(), static_cast<size_t>(count)), next[0],
                        *chart_, settings_.compVoicing, settings_.compRhythm, planSwing_, planPass_, planFirst_);
        planFirst_ = false;
        if (round) ++planPass_;
        planBar_ = following;
        planStart_ += beats;
    }
}

void Band::playLesson(double position) noexcept {
    const bool pianist = hears(kKeys);
    lesson_.due(position + kLookahead, [&](const CompHit& hit) {
        if (!pianist) return;
        for (int32_t i = 0; i < hit.voice.count; ++i) {
            note(kKeys, hit.voice.notes[static_cast<size_t>(i)], hit.velocity, hit.at + 0.002 * static_cast<double>(i), hit.length);
        }
    });
    lesson_.judge(position, 60.0 / static_cast<double>(tempo_), !pianist);
}

void Band::hearComp(int32_t midi, bool down, double beat) noexcept {
    if (down && (!playing_ || !lessonOn())) return;
    lesson_.hear(midi, down, beat - origin_, 60.0 / static_cast<double>(tempo_));
}

int32_t Band::compHits(double beat, double ahead, CompHit* out, int32_t capacity, CompState& state) const noexcept {
    state = {};
    if (!playing_ || style_ == nullptr) return 0;
    const double position = beat - origin_;
    state.position = position;
    // The bar `position` is in, as the beat shown is: barStart_ may already be the next one.
    state.barStart = soundingStart_;
    state.beatsPerBar = soundingBeats_;
    state.tempo = tempo_;
    state.score = lesson_.score();
    state.lastScore = lesson_.lastScore();
    int32_t written = 0;
    for (int32_t i = 0; i < lesson_.count() && written < capacity; ++i) {
        const CompHit& hit = lesson_.hit(i);
        if (hit.at + hit.length < position - 3.0) continue;
        if (hit.at > position + ahead) break;
        out[written++] = hit;
    }
    return written;
}

}  // namespace hk
