/**
 * @file DrumKit.h
 * @brief A modelled drum kit: membranes, wires and cymbals.
 *
 * Nothing here is sampled. A drum is a stretched membrane, whose modes are the zeros of Bessel
 * functions and so are not harmonic, plus a shell. A hit on the kick drops in pitch because the head
 * is stretched by the blow. The snare's buzz is the wires chattering on the bottom head, which comes
 * out as a burst of band-limited noise. A cymbal is dozens of inharmonic plate modes, where the low
 * ones ring for seconds and the high ones die quickly. Striking one that is already ringing adds to
 * what is there, as on a real ride, so a fast pattern builds a wash and costs no more voices.
 *
 * Keys follow the General MIDI drum map. Key 39 is a brush swirl on the snare, which lasts as long as
 * the key is held.
 */
#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "core/Parameters.h"
#include "dsp/Random.h"
#include "instruments/Instrument.h"

namespace hk {

class DrumKit final : public Instrument {
public:
    /** MIDI notes the band plays. They are the General MIDI ones, so a keyboard finds them too. */
    enum Note : int32_t {
        kKick = 36, kSideStick = 37, kSnare = 38, kSwirl = 39, kRimShot = 40, kTomLow = 41, kHatClosed = 42,
        kTomMid = 45, kHatPedal = 44, kHatOpen = 46, kTomHigh = 48, kCrash = 49, kRide = 51, kRideBell = 53,
        kTambourine = 54, kCowbell = 56, kBongoHigh = 60, kBongoLow = 61, kCongaMute = 62, kCongaHigh = 63,
        kCongaLow = 64, kShaker = 70, kClave = 75, kBlock = 76,
    };

    DrumKit(const ParameterStore& params, double sampleRate);

    void noteOn(int32_t key, float velocity) noexcept override;
    void noteOff(int32_t key) noexcept override;
    void allNotesOff() noexcept override;
    void render(float* left, float* right) noexcept override;
    int32_t shedVoices(int32_t count) noexcept override;
    bool isSilent() const noexcept override { return activeVoices_ == 0; }
    int32_t activeVoices() const noexcept override { return activeVoices_; }
    float keyLevel(int32_t key) const noexcept override;

    static constexpr int32_t kVoices = 14;
    static constexpr int32_t kMaxModes = 96;

private:
    enum class Sound : int32_t {
        Kick, Snare, RimShot, SideStick, Swirl, TomLow, TomMid, TomHigh, HatClosed, HatPedal, HatOpen, Ride, RideBell,
        Crash, Tambourine, Cowbell, BongoHigh, BongoLow, CongaMute, CongaHigh, CongaLow, Shaker, Clave, Block, Count
    };

    struct alignas(64) Voice {
        std::array<float, kMaxModes> zr{}, zi{}, ar{}, ai{};
        int32_t padded = 0;
        int32_t key = -1;
        Sound sound = Sound::Kick;
        float noise = 0.0f, noiseDecay = 0.0f;  ///< Band-limited noise: its level now and its fall each sample.
        float noiseAttack = 1.0f, noiseOpen = 1.0f;
        float lowCoef = 0.0f, highCoef = 0.0f;  ///< Corners of the noise band, as one-pole coefficients.
        float lowState = 0.0f, highState = 0.0f;
        float glide = 0.0f;                     ///< Pitch still to fall, as a ratio above 1.
        float gainLeft = 1.0f, gainRight = 1.0f;
        float level = 0.0f;
        float damping = 0.0f;                   ///< Decay per block from a hand or a closing hi-hat.
        float swirl = 0.0f;                     ///< Phase of the brush going round the head.
        bool held = false;                      ///< The swirl goes on until the key is released.
        bool active = false;
    };

    /** The modes of one cymbal, kept so that a hit costs a table read rather than a random draw. */
    struct CymbalMode {
        float hz, gain, rate;
    };

    static Sound soundOf(int32_t midi) noexcept;
    Voice* voiceFor(Sound sound) noexcept;
    void hit(Voice& voice, Sound sound, float strength) noexcept;
    void setMode(Voice& voice, size_t index, double hz, double rate, float gain, bool adding) noexcept;
    void membrane(Voice& voice, double hz, double seconds, float gain, int32_t modes) noexcept;
    void cymbal(Voice& voice, Sound sound, float gain, double ringScale, float strength, bool adding) noexcept;
    void noise(Voice& voice, float level, double seconds, double lowHz, double highHz, double attackSeconds = 0.0) noexcept;
    void cut(Voice& voice, float seconds) noexcept;
    double tuneRatio() const noexcept;

    const ParameterStore& params_;
    double fs_;
    Random noise_{0xD12B5u};
    std::array<Voice, kVoices> voices_{};
    std::array<std::vector<CymbalMode>, 4> cymbals_{};  ///< Ride, crash, hi-hat, tambourine.
    int32_t activeVoices_ = 0;
};

}  // namespace hk
