/**
 * @file GuitarInstrument.h
 * @brief A plucked guitar, modelled string by string.
 *
 * A guitar has six strings, and that shapes how it sounds. Each string sounds one note at a time,
 * so a new note on it stops the last one, and a chord lands across different strings. Every key is
 * therefore placed on a string and a fret, as a player would, and a shorter fretted length moves the
 * pluck relative to the string, which changes the tone of the note.
 *
 * Each partial is a decaying mode, in two polarisations. A string moving against the top couples
 * strongly to it: loud, and quick to fade. Moving along the top it barely couples and rings on. The
 * pluck feeds both, which gives the fast initial decay and the long quiet tail of a real note.
 * Nylon loses its highs quickly, and wound basses more so. A hard pluck stretches the string, so the
 * note starts slightly sharp and settles.
 *
 * The strings drive a body: a bank of resonances that stands in for the air in the box and the top
 * plate. Notes that land on one of those resonances sound stronger and die sooner, because the body
 * takes their energy, which is real and gives a guitar its uneven, lively feel. The body also rings
 * at each pluck, and open strings answer the notes that share their partials.
 *
 * What reaches a microphone is not the bridge force. Above a few hundred hertz the top breaks up
 * into many small regions moving out of step, so each ear gets a different mix of them, and the highs
 * arrive softened and spread. A dense bank of resonances with unrelated left and right gains stands
 * in for that. The bare force at the bridge is what a piezo pickup hears, quacky and hard, so the Mic
 * control blends from one to the other.
 *
 * Values are typical of the instrument, taken from the published acoustics. They are not a
 * measurement of one guitar.
 */
#pragma once

#include <array>
#include <cstdint>

#include "core/Parameters.h"
#include "dsp/PitchBend.h"
#include "dsp/Random.h"
#include "instruments/Instrument.h"

namespace hk {

class GuitarInstrument final : public Instrument {
public:
    GuitarInstrument(const ParameterStore& params, double sampleRate);

    void noteOn(int32_t key, float velocity) noexcept override;
    void noteOff(int32_t key) noexcept override;
    void setPedal(Pedal pedal, float value) noexcept override;
    /** Bends the fretted strings. The open strings ringing in sympathy stay where they are. */
    void setPitchBend(float semitones) noexcept override { bend_.setTarget(semitones); }
    void allNotesOff() noexcept override;
    void render(float* left, float* right) noexcept override;
    int32_t shedVoices(int32_t count) noexcept override;
    bool isSilent() const noexcept override { return activeVoices_ == 0 && bodyLevel_ < 1e-5f; }
    int32_t activeVoices() const noexcept override { return activeVoices_; }
    float keyLevel(int32_t key) const noexcept override;

    static constexpr int32_t kStrings = 6;
    /** The string a note lands on, 0 (low E) to 5 (high E), given which strings are in use. */
    static int32_t chooseString(int32_t midi, const std::array<bool, kStrings>& busy, int32_t type = 0) noexcept;

    static constexpr int32_t kBodyTypeCount = 9;  ///< Each instrument of the Type control.
    static constexpr int32_t kLowBodyModes = 14;  ///< Named resonances of the box and top.
    static constexpr int32_t kBodyModes = 62;     ///< With the dense radiation above them.

private:
    static constexpr int32_t kMaxPartials = 64;
    static constexpr int32_t kMaxModes = 2 * kMaxPartials;  ///< One for each polarisation.
    /** Every string, plus room for the notes they have just cut off to fade. */
    static constexpr int32_t kVoices = 10;
    static constexpr int32_t kOpenPartials = 6;
    static constexpr int32_t kOpenModes = kStrings * kOpenPartials;

    struct alignas(64) Voice {
        std::array<float, kMaxModes> zr{}, zi{}, ar{}, ai{};
        int32_t padded = 0;
        int32_t string = -1;
        int32_t key = -1;
        float level = 0.0f;      ///< Recent peak, for meters and stealing.
        float damping = 0.0f;    ///< Decay exponent per block from a finger; 0 while ringing.
        float glide = 0.0f;      ///< Pitch still to settle, as a ratio above 1.
        float touch = 0.0f;      ///< Noise of the finger on the string, decaying.
        float thump = 0.0f;      ///< The push on the top as the string lets go, decaying.
        float noiseState = 0.0f;
        bool held = false;
        bool active = false;
    };

    struct BodyMode {
        float b1 = 0.0f, b2 = 0.0f, gain = 0.0f, left = 0.0f, right = 0.0f;  ///< Two-pole resonator.
    };

    void pluck(Voice& voice, int32_t midi, int32_t string, float velocity) noexcept;
    void wakeOpenStrings(double hz, double inharmonicity, int32_t string, float strength) noexcept;
    Voice* freeVoice() noexcept;
    void fingerOff(Voice& voice) noexcept;
    void cut(Voice& voice, float seconds) noexcept;
    double bodyPull(double hz) const noexcept;
    double tuned(int32_t midi) const noexcept;
    /** Sets the open strings ringing in sympathy to those of an instrument, at the tuning in use. */
    void tuneOpenStrings(size_t type) noexcept;
    /** False once A4 or the temperament has moved since the open strings were tuned. */
    bool openStringsInTune() const noexcept;

    const ParameterStore& params_;
    double fs_;
    std::array<Voice, kVoices> voices_{};
    BendGlide bend_;
    std::array<int32_t, kStrings> stringVoice_{};
    std::array<int32_t, kNumKeys> keyVoice_{};
    std::array<bool, kNumKeys> keyHeld_{};
    float pedal_ = 0.0f;
    size_t openType_ = 0;
    float openA4_ = 0.0f, openTemperament_ = 0.0f, openTemperamentKey_ = 0.0f;  ///< What the open strings are tuned to.

    alignas(64) std::array<float, kOpenModes + 4> openZr_{}, openZi_{}, openAr_{}, openAi_{};
    std::array<std::array<BodyMode, kBodyModes>, kBodyTypeCount> body_{};
    std::array<std::array<float, 2>, kBodyModes> bodyState_{};
    float bodyLevel_ = 0.0f;
    float bassLow_ = 0.0f;
    std::array<float, 2> airLow_{};  ///< Distance from the guitar softens the very top.
    int32_t activeVoices_ = 0;
    Random noise_{0x6A17ull};
};

}  // namespace hk
