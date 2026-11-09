/**
 * @file Performer.cpp
 * @brief Arpeggio stepping, strum timing and Chord Follow.
 */
#include "core/Performer.h"

#include <algorithm>
#include <cmath>

#include "core/ChordRoot.h"

namespace hk {

void Performer::reset() noexcept {
    heldCount_ = 0;
    keysDown_ = 0;
    pendingCount_ = 0;
    sounding_ = -1;
    followKeys_.fill(0.0f);
    followNotes_.fill(-1);
}

bool Performer::tracks(int32_t key) const noexcept {
    if (settings_.follow != Follow::Off) return followKeys_[static_cast<size_t>(key)] > 0.0f;
    if (settings_.arpeggiate) {
        for (int32_t i = 0; i < heldCount_; ++i) {
            if (held_[static_cast<size_t>(i)].key == key) return true;
        }
        return false;
    }
    return true;  // strum releases a key the same way whoever pressed it
}

void Performer::configure(const Settings& settings, PerformerSink& sink) noexcept {
    if (settings == settings_) return;
    const Settings before = settings_;
    const bool wasFollowing = before.follow != Follow::Off;
    const bool following = settings.follow != Follow::Off;

    // Switching the arpeggiator or Chord Follow changes which tool a key belongs to, and so which
    // one its release will reach. Everything the old arrangement holds is let go here, by the
    // route it came in on, or a chord left in the arpeggiator would run on with no key down.
    const bool rerouted = before.arpeggiate != settings.arpeggiate || wasFollowing != following;
    if (rerouted) {
        if (wasFollowing) {
            for (int32_t& note : followNotes_) {
                if (note >= 0) release(note, sink);
                note = -1;
            }
        }
        // A key waiting its turn in a strum sounds now. Its release may no longer come through
        // here, and whoever handles it can only stop a note that has started.
        flushPending(sink);
        if (before.arpeggiate) stopArpeggio(sink);
    }
    settings_ = settings;

    if (!following) {
        followKeys_.fill(0.0f);
    } else if (wasFollowing) {
        refreshFollow(sink);  // the same keys, by the new route or with the new notes
    }
    if (!rerouted && settings.arpeggiate) {
        if (before.hold && !settings.hold) dropReleased(sink);
        // The grid is counted in steps, so a new rate needs a new count. Without it a slower rate
        // waits for the clock to reach the old, larger number: the arpeggio stops for good.
        if (before.stepsPerBeat != settings.stepsPerBeat) {
            lastGrid_ = static_cast<int64_t>(std::floor(beat_ * settings.stepsPerBeat));
        }
    }
}

void Performer::flushPending(PerformerSink& sink) noexcept {
    for (int32_t i = 0; i < pendingCount_; ++i) {
        sink.noteOn(pending_[static_cast<size_t>(i)].key, pending_[static_cast<size_t>(i)].velocity);
    }
    pendingCount_ = 0;
}

void Performer::dropReleased(PerformerSink& sink) noexcept {
    int32_t kept = 0;
    for (int32_t i = 0; i < heldCount_; ++i) {
        if (held_[static_cast<size_t>(i)].down) held_[static_cast<size_t>(kept++)] = held_[static_cast<size_t>(i)];
    }
    heldCount_ = kept;
    if (heldCount_ == 0) stopArpeggio(sink);
}

void Performer::keyOn(int32_t key, float velocity, PerformerSink& sink) noexcept {
    if (settings_.follow != Follow::Off) {
        followKeys_[static_cast<size_t>(key)] = velocity;
        followVelocity_ = velocity;
        refreshFollow(sink);
    } else {
        press(key, velocity, sink);
    }
}

void Performer::keyOff(int32_t key, PerformerSink& sink) noexcept {
    if (settings_.follow != Follow::Off) {
        followKeys_[static_cast<size_t>(key)] = 0.0f;
        refreshFollow(sink);
    } else {
        release(key, sink);
    }
}

void Performer::press(int32_t key, float velocity, PerformerSink& sink) noexcept {
    if (settings_.arpeggiate) {
        // Under hold, a new chord after all keys were released replaces the old one.
        if (keysDown_ == 0 && settings_.hold) {
            heldCount_ = 0;
        }
        ++keysDown_;
        const bool starting = heldCount_ == 0 && sounding_ < 0;
        if (heldCount_ < kMaxHeld) held_[static_cast<size_t>(heldCount_++)] = {key, velocity};
        if (starting) {
            position_ = 0;
            direction_ = 1;
            lastGrid_ = std::llround(beat_ * settings_.stepsPerBeat);
            step(sink);
        }
        return;
    }
    if (settings_.strumSeconds > 0.0f) {
        strumCount_ = now_ - lastPress_ < kChordWindowSeconds + settings_.strumSeconds * strumCount_ ? strumCount_ + 1 : 0;
        lastPress_ = now_;
        if (strumCount_ == 0) {
            sink.noteOn(key, velocity);
        } else if (pendingCount_ < kMaxPending) {
            pending_[static_cast<size_t>(pendingCount_++)] = {key, velocity, now_ + settings_.strumSeconds * strumCount_};
        } else {
            sink.noteOn(key, velocity);
        }
        return;
    }
    sink.noteOn(key, velocity);
}

void Performer::release(int32_t key, PerformerSink& sink) noexcept {
    if (settings_.arpeggiate) {
        keysDown_ = std::max(0, keysDown_ - 1);
        if (settings_.hold) {
            // It stays in the chord, marked, so switching hold off knows to let it go.
            for (int32_t i = 0; i < heldCount_; ++i) {
                Held& held = held_[static_cast<size_t>(i)];
                if (held.key == key && held.down) {
                    held.down = false;
                    break;
                }
            }
            return;
        }
        for (int32_t i = 0; i < heldCount_; ++i) {
            if (held_[static_cast<size_t>(i)].key == key) {
                for (int32_t j = i + 1; j < heldCount_; ++j) held_[static_cast<size_t>(j - 1)] = held_[static_cast<size_t>(j)];
                --heldCount_;
                break;
            }
        }
        if (heldCount_ == 0) stopArpeggio(sink);
        return;
    }
    // Released before its turn in the strum: it never sounds.
    for (int32_t i = 0; i < pendingCount_; ++i) {
        if (pending_[static_cast<size_t>(i)].key == key) {
            for (int32_t j = i + 1; j < pendingCount_; ++j) pending_[static_cast<size_t>(j - 1)] = pending_[static_cast<size_t>(j)];
            --pendingCount_;
            return;
        }
    }
    sink.noteOff(key);
}

void Performer::refreshFollow(PerformerSink& sink) noexcept {
    uint32_t classes = 0;
    int32_t lowest = -1;
    for (int32_t k = 0; k < kNumKeys; ++k) {
        if (followKeys_[static_cast<size_t>(k)] > 0.0f) {
            classes |= 1u << ((k + 21) % 12);
            if (lowest < 0) lowest = k;
        }
    }
    std::array<int32_t, 3> notes{-1, -1, -1};
    if (lowest >= 0) {
        const int32_t rootClass = chordRoot(classes, (lowest + 21) % 12);
        // The root in the octave from E1, which is where a bass player lives.
        const int32_t base = kFollowLowest + ((rootClass + 12 - (kFollowLowest + 21) % 12) % 12);
        notes[0] = base;
        if (settings_.follow != Follow::Root) notes[1] = base + 7;
        if (settings_.follow == Follow::RootFifthOctave) notes[2] = base + 12;
    }
    if (notes == followNotes_) return;
    for (const int32_t note : followNotes_) {
        if (note >= 0 && std::find(notes.begin(), notes.end(), note) == notes.end()) release(note, sink);
    }
    for (const int32_t note : notes) {
        if (note >= 0 && std::find(followNotes_.begin(), followNotes_.end(), note) == followNotes_.end()) {
            press(note, followVelocity_, sink);
        }
    }
    followNotes_ = notes;
}

int32_t Performer::arpeggioLength() const noexcept { return heldCount_ * settings_.octaves; }

Performer::Held Performer::arpeggioNote(int32_t position) noexcept {
    // Sorted lowest first, except As Played. Small, so a straight insertion sort each step is fine.
    std::array<Held, kMaxHeld> order = held_;
    if (settings_.mode != Mode::AsPlayed) {
        for (int32_t i = 1; i < heldCount_; ++i) {
            const Held value = order[static_cast<size_t>(i)];
            int32_t j = i - 1;
            while (j >= 0 && order[static_cast<size_t>(j)].key > value.key) {
                order[static_cast<size_t>(j + 1)] = order[static_cast<size_t>(j)];
                --j;
            }
            order[static_cast<size_t>(j + 1)] = value;
        }
    }
    const Held note = order[static_cast<size_t>(position % heldCount_)];
    // An octave that would climb past the top key folds back down by octaves, so a chord held
    // high still fills every step. Skipping it left whole runs of silence in the pattern.
    int32_t key = note.key + 12 * (position / heldCount_);
    while (key >= kNumKeys) key -= 12;
    return {key, note.velocity, note.down};
}

void Performer::step(PerformerSink& sink) noexcept {
    if (sounding_ >= 0) {
        sink.noteOff(sounding_);
        sounding_ = -1;
    }
    const int32_t length = arpeggioLength();
    if (length == 0) return;

    int32_t position = 0;
    switch (settings_.mode) {
        case Mode::Up:
        case Mode::AsPlayed:
            position = position_ % length;
            ++position_;
            break;
        case Mode::Down:
            position = length - 1 - position_ % length;
            ++position_;
            break;
        case Mode::UpDown:
            position = std::clamp(position_, 0, length - 1);
            if (length > 1) {
                if (position_ >= length - 1) direction_ = -1;
                if (position_ <= 0) direction_ = 1;
                position_ += direction_;
            }
            break;
        case Mode::Random:
            random_ ^= random_ << 13;
            random_ ^= random_ >> 17;
            random_ ^= random_ << 5;
            position = static_cast<int32_t>(random_ % static_cast<uint32_t>(length));
            break;
    }
    const Held note = arpeggioNote(position);
    if (note.key >= kNumKeys) return;
    sink.noteOn(note.key, note.velocity);
    sounding_ = note.key;
    offBeat_ = beat_ + settings_.gate / settings_.stepsPerBeat;
}

void Performer::stopArpeggio(PerformerSink& sink) noexcept {
    if (sounding_ >= 0) sink.noteOff(sounding_);
    sounding_ = -1;
    heldCount_ = 0;
    keysDown_ = 0;
}

void Performer::tick(double beat, double seconds, PerformerSink& sink) noexcept {
    beat_ = beat;
    now_ = seconds;

    for (int32_t i = 0; i < pendingCount_;) {
        if (pending_[static_cast<size_t>(i)].due <= seconds) {
            sink.noteOn(pending_[static_cast<size_t>(i)].key, pending_[static_cast<size_t>(i)].velocity);
            for (int32_t j = i + 1; j < pendingCount_; ++j) pending_[static_cast<size_t>(j - 1)] = pending_[static_cast<size_t>(j)];
            --pendingCount_;
        } else {
            ++i;
        }
    }

    if (!settings_.arpeggiate) return;
    if (sounding_ >= 0 && beat >= offBeat_) {
        sink.noteOff(sounding_);
        sounding_ = -1;
    }
    if (heldCount_ == 0) return;
    const auto grid = static_cast<int64_t>(std::floor(beat * settings_.stepsPerBeat));
    if (grid > lastGrid_) {
        lastGrid_ = grid;
        step(sink);
    }
}

}  // namespace hk
