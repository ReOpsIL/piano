/**
 * @file Looper.cpp
 * @brief The loop's state machine, event storage and overdub merging.
 */
#include "core/Looper.h"

#include <algorithm>

namespace hk {

void Looper::add(uint8_t kind, int32_t part, int32_t key, float value) noexcept {
    if (state_ == State::Recording) {
        if (count_ < kMaxEvents) {
            events_[static_cast<size_t>(count_++)] = {position_, static_cast<uint8_t>(part), kind, static_cast<uint8_t>(key), value};
        }
    } else if (overdubCount_ < kMaxEvents) {
        overdub_[static_cast<size_t>(overdubCount_++)] = {position_, static_cast<uint8_t>(part), kind, static_cast<uint8_t>(key), value};
    }
}

void Looper::recordNoteOn(int32_t part, int32_t key, float velocity) noexcept {
    if (state_ == State::Armed) {
        state_ = State::Recording;
        position_ = 0;
        count_ = 0;
    }
    if (!capturing()) return;
    held_[static_cast<size_t>(part)][static_cast<size_t>(key)] = true;
    add(0, part, key, velocity);
}

void Looper::recordNoteOff(int32_t part, int32_t key) noexcept {
    if (!capturing()) return;
    bool& held = held_[static_cast<size_t>(part)][static_cast<size_t>(key)];
    if (!held) return;  // pressed before the loop began
    held = false;
    add(1, part, key, 0.0f);
}

void Looper::recordSustain(float value) noexcept {
    if (capturing()) add(2, 0, 0, value);
}

void Looper::closeLoop() noexcept {
    length_ = std::max<uint32_t>(position_, 1);
    // A note still down when the loop closes ends with it. Otherwise it would hang until the
    // player happens to let go.
    for (int32_t p = 0; p < kParts; ++p) {
        for (int32_t k = 0; k < kKeys; ++k) {
            bool& held = held_[static_cast<size_t>(p)][static_cast<size_t>(k)];
            if (held && count_ < kMaxEvents) {
                events_[static_cast<size_t>(count_++)] = {length_ - 1, static_cast<uint8_t>(p), 1, static_cast<uint8_t>(k), 0.0f};
            }
            held = false;
        }
    }
    position_ = 0;
    next_ = 0;
    state_ = State::Playing;
}

void Looper::endOverdub() noexcept {
    // As when the loop closes: a key still down when the overdub ends would be a note with no end,
    // struck again on every pass and never let go, because its release comes after the recording.
    for (int32_t p = 0; p < kParts; ++p) {
        for (int32_t k = 0; k < kKeys; ++k) {
            bool& held = held_[static_cast<size_t>(p)][static_cast<size_t>(k)];
            if (held) add(1, p, k, 0.0f);
            held = false;
        }
    }
}

void Looper::mergeOverdub() noexcept {
    if (overdubCount_ == 0) return;
    // Both lists are in time order: an overdub only ever moves forward through one pass.
    int32_t a = 0, b = 0, out = 0;
    while (out < kMaxEvents && (a < count_ || b < overdubCount_)) {
        const bool takeOld = b >= overdubCount_ ||
                             (a < count_ && events_[static_cast<size_t>(a)].frame <= overdub_[static_cast<size_t>(b)].frame);
        merged_[static_cast<size_t>(out++)] = takeOld ? events_[static_cast<size_t>(a++)] : overdub_[static_cast<size_t>(b++)];
    }
    std::copy_n(merged_.begin(), out, events_.begin());
    count_ = out;
    overdubCount_ = 0;
}

void Looper::send(const Event& event, Sink& sink) noexcept {
    switch (event.kind) {
        case 0:
            sounding_[event.part][event.key] = true;
            sink.noteOn(event.part, event.key, event.value);
            break;
        case 1:
            if (sounding_[event.part][event.key]) {
                sounding_[event.part][event.key] = false;
                sink.noteOff(event.part, event.key);
            }
            break;
        default:
            sustainDown_ = event.value >= 0.5f;
            sink.sustain(event.value);
            break;
    }
}

void Looper::releaseSounding(Sink& sink) noexcept {
    for (int32_t p = 0; p < kParts; ++p) {
        for (int32_t k = 0; k < kKeys; ++k) {
            bool& sounding = sounding_[static_cast<size_t>(p)][static_cast<size_t>(k)];
            if (sounding) sink.noteOff(p, k);
            sounding = false;
        }
    }
    if (sustainDown_) sink.sustain(0.0f);
    sustainDown_ = false;
}

void Looper::command(Command command, Sink& sink) noexcept {
    switch (command) {
        case Command::None:
            break;
        case Command::Next:
            switch (state_) {
                case State::Empty: state_ = State::Armed; break;
                case State::Armed: state_ = State::Empty; break;
                case State::Recording: closeLoop(); break;
                case State::Playing: state_ = State::Overdubbing; break;
                case State::Overdubbing:
                    endOverdub();
                    state_ = State::Playing;
                    break;
                case State::Stopped:
                    position_ = 0;
                    next_ = 0;
                    state_ = State::Playing;
                    break;
            }
            break;
        case Command::Stop:
            if (state_ == State::Recording) closeLoop();
            if (state_ == State::Playing || state_ == State::Overdubbing) {
                if (state_ == State::Overdubbing) endOverdub();
                mergeOverdub();
                releaseSounding(sink);
                state_ = State::Stopped;
            }
            break;
        case Command::Clear:
            releaseSounding(sink);
            for (auto& part : held_) part.fill(false);
            state_ = State::Empty;
            count_ = overdubCount_ = 0;
            length_ = position_ = 0;
            next_ = 0;
            break;
    }
}

void Looper::process(int32_t frames, Sink& sink) noexcept {
    const auto step = static_cast<uint32_t>(frames);
    if (state_ == State::Recording) {
        position_ += step;
        if (position_ >= maxFrames_) closeLoop();
        return;
    }
    if (state_ != State::Playing && state_ != State::Overdubbing) return;

    const uint32_t end = position_ + step;
    while (next_ < count_ && events_[static_cast<size_t>(next_)].frame < end) {
        send(events_[static_cast<size_t>(next_)], sink);
        ++next_;
    }
    position_ = end;
    if (position_ >= length_) {
        // Round again. New notes join the loop here, between passes.
        position_ = 0;
        next_ = 0;
        mergeOverdub();
    }
}

}  // namespace hk
