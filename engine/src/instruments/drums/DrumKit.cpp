/**
 * @file DrumKit.cpp
 * @brief The recipes of each drum, and rendering.
 */
#include "instruments/drums/DrumKit.h"

#include <algorithm>
#include <cmath>

#include "dsp/MathUtil.h"
#include "voice/ModalKernel.h"

namespace hk {
namespace {

constexpr float kOutputGain = 0.3f;  ///< Sets the library level (preset_levels.py).
constexpr float kSilent = 3e-5f;
constexpr float kGlideSeconds = 0.035f;
constexpr float kGlideEnd = 1e-3f;   ///< Under two cents: the head is taken as settled.
constexpr double kMaxModeRatio = 0.45;

/** A struck circular membrane, from its first mode. These are ratios of zeros of Bessel functions. */
constexpr std::array<double, 8> kMembrane = {1.0, 1.593, 2.135, 2.295, 2.653, 2.917, 3.155, 3.5};

/** What differs from one kit to the next. */
struct KitSpec {
    double kickHz, kickSeconds;
    float kickClick;
    double snareHz, snareSeconds;
    double tomScale, tomSeconds;
    double cymbalRing;
    double noiseTop;   ///< Top of the snare's noise band.
    bool brushes;
};
constexpr std::array<KitSpec, 6> kKits = {{
    {64, 0.28, 0.25f, 225, 0.11, 1.15, 0.28, 1.0, 7000, true},    // jazz brushes: a small kit, tuned high
    {64, 0.28, 0.45f, 225, 0.12, 1.15, 0.30, 1.0, 9000, false},   // jazz sticks
    {52, 0.24, 0.8f, 190, 0.13, 1.0, 0.34, 0.8, 10000, false},    // studio
    {47, 0.34, 1.0f, 170, 0.18, 0.85, 0.5, 1.0, 11000, false},    // rock: big drums, left open
    {58, 0.15, 1.0f, 240, 0.08, 1.1, 0.2, 0.5, 11000, false},     // tight funk
    {60, 0.36, 0.3f, 200, 0.16, 0.95, 0.42, 1.2, 6500, false},    // vintage: loose heads, soft top
}};

/** Where each sound sits, seen from the audience. */
float panOf(int32_t sound) noexcept {
    static constexpr std::array<float, 24> kPan = {
        0.0f, 0.02f, 0.02f, 0.02f, 0.02f, 0.3f, 0.1f, -0.15f, -0.32f, -0.32f, -0.32f, 0.4f, 0.4f,
        -0.5f, -0.2f, 0.25f, 0.2f, 0.28f, -0.2f, -0.25f, -0.3f, 0.15f, 0.3f, -0.15f,
    };
    return kPan[static_cast<size_t>(sound)];
}

const float kNoInput[256] = {};  ///< The kernel reads these whatever the input, one per mode.

}  // namespace

DrumKit::DrumKit(const ParameterStore& params, double sampleRate) : params_(params), fs_(sampleRate) {
    // Unevenly spaced partials, the same on every launch. Low ones ring on, and high ones go quickly.
    const auto build = [](std::vector<CymbalMode>& modes, uint64_t seed, size_t count, double lowHz, double highHz,
                          double lowRate, double highRate, double tilt) {
        Random shape(seed);
        modes.resize(count);
        for (size_t m = 0; m < count; ++m) {
            const double place = (static_cast<double>(m) + 0.5 + 0.45 * static_cast<double>(shape.bipolar())) / static_cast<double>(count);
            const double hz = lowHz * std::pow(highHz / lowHz, place);
            const double rate = lowRate * std::pow(highRate / lowRate, place);
            const double gain = (0.5 + 0.5 * static_cast<double>(shape.uniform())) * std::pow(lowHz / hz, tilt);
            modes[m] = {static_cast<float>(hz), static_cast<float>(gain), static_cast<float>(rate)};
        }
    };
    build(cymbals_[0], 0xA1DEu, kMaxModes, 320.0, 11500.0, 0.55, 3.2, 0.32);   // ride
    build(cymbals_[1], 0xC4A5u, kMaxModes, 280.0, 13000.0, 0.8, 2.5, 0.2);     // crash
    build(cymbals_[2], 0x4A7Fu, 48, 2600.0, 15000.0, 1.0, 1.0, 0.1);           // hi-hat
    build(cymbals_[3], 0x7A3Bu, 24, 3800.0, 13000.0, 7.0, 16.0, 0.0);          // tambourine jingles
}

DrumKit::Sound DrumKit::soundOf(int32_t midi) noexcept {
    while (midi < 35) midi += 12;
    while (midi > 81) midi -= 12;
    switch (midi) {
        case 35: case 36: return Sound::Kick;
        case 37: return Sound::SideStick;
        case 38: return Sound::Snare;
        case 39: return Sound::Swirl;
        case 40: return Sound::RimShot;
        case 41: case 43: return Sound::TomLow;
        case 42: return Sound::HatClosed;
        case 44: return Sound::HatPedal;
        case 45: case 47: return Sound::TomMid;
        case 46: return Sound::HatOpen;
        case 48: case 50: case 65: case 66: return Sound::TomHigh;
        case 49: case 52: case 55: case 57: return Sound::Crash;
        case 51: case 59: return Sound::Ride;
        case 53: return Sound::RideBell;
        case 54: return Sound::Tambourine;
        case 56: case 58: case 67: case 68: return Sound::Cowbell;
        case 60: return Sound::BongoHigh;
        case 61: return Sound::BongoLow;
        case 62: return Sound::CongaMute;
        case 63: return Sound::CongaHigh;
        case 64: return Sound::CongaLow;
        case 75: return Sound::Clave;
        case 76: case 77: return Sound::Block;
        default: return Sound::Shaker;
    }
}

double DrumKit::tuneRatio() const noexcept {
    return std::pow(2.0, static_cast<double>(params_.get(ParamId::DrumTune)) / 12.0);
}

void DrumKit::setMode(Voice& voice, size_t index, double hz, double rate, float gain, bool adding) noexcept {
    if (hz >= kMaxModeRatio * fs_ || index >= static_cast<size_t>(kMaxModes)) return;
    if (adding) {
        voice.zi[index] += gain;  // the plate is already moving: the stick adds to that
        return;
    }
    const double radius = std::exp(-rate / fs_);
    const double angle = kTwoPi * hz / fs_;
    voice.ar[index] = static_cast<float>(radius * std::cos(angle));
    voice.ai[index] = static_cast<float>(radius * std::sin(angle));
    voice.zr[index] = 0.0f;
    voice.zi[index] = gain;
}

void DrumKit::membrane(Voice& voice, double hz, double seconds, float gain, int32_t modes) noexcept {
    const double ring = static_cast<double>(params_.get(ParamId::DrumRing));
    const double rate = kLn1000 / (seconds * ring);
    // `hz` is where the head comes to rest. The blow has stretched it, so it starts above that by
    // the voice's glide, which must be set before this is called, and render lets it fall back.
    // Started at `hz` itself, a drum fell from its pitch instead of to it: a hard kick settled an
    // octave flat, and a soft one less, so the same drum had a different note at every velocity.
    const double struck = hz * (1.0 + static_cast<double>(voice.glide));
    for (int32_t m = 0; m < modes && m < static_cast<int32_t>(kMembrane.size()); ++m) {
        const auto i = static_cast<size_t>(m);
        // The higher modes are struck less at the usual spot off-centre, and lose energy to air faster.
        const float share = gain / (1.0f + 1.1f * static_cast<float>(m));
        setMode(voice, i, struck * kMembrane[i], rate * (1.0 + 0.7 * static_cast<double>(m)), share, false);
    }
    voice.padded = std::max(voice.padded, (modes + 3) & ~3);
}

void DrumKit::cymbal(Voice& voice, Sound sound, float gain, double ringScale, float strength, bool adding) noexcept {
    const size_t table = sound == Sound::Ride || sound == Sound::RideBell ? 0
                         : sound == Sound::Crash ? 1
                         : sound == Sound::Tambourine ? 3 : 2;
    const std::vector<CymbalMode>& modes = cymbals_[table];
    const double tune = std::sqrt(tuneRatio());
    // A harder stick shakes the plate into its upper modes.
    const double bright = 0.55 + 0.9 * static_cast<double>(strength) * (0.5 + static_cast<double>(params_.get(ParamId::DrumHardness)));
    for (size_t m = 0; m < modes.size(); ++m) {
        const CymbalMode& mode = modes[m];
        const double above = std::log2(static_cast<double>(mode.hz) / 500.0);
        const auto lift = static_cast<float>(std::pow(bright, std::max(0.0, above) * 0.5));
        setMode(voice, m, static_cast<double>(mode.hz) * tune, static_cast<double>(mode.rate) * ringScale, gain * mode.gain * lift, adding);
    }
    voice.padded = (static_cast<int32_t>(modes.size()) + 3) & ~3;
}

void DrumKit::noise(Voice& voice, float level, double seconds, double lowHz, double highHz, double attackSeconds) noexcept {
    voice.noise = std::max(voice.noise, level);
    voice.noiseDecay = static_cast<float>(std::exp(-kLn1000 / (seconds * fs_)));
    voice.lowCoef = static_cast<float>(1.0 - std::exp(-kTwoPi * highHz / fs_));
    voice.highCoef = static_cast<float>(1.0 - std::exp(-kTwoPi * lowHz / fs_));
    voice.noiseOpen = attackSeconds > 0.0 ? 0.0f : 1.0f;
    voice.noiseAttack = attackSeconds > 0.0 ? static_cast<float>(1.0 / (attackSeconds * fs_)) : 1.0f;
}

void DrumKit::hit(Voice& voice, Sound sound, float strength) noexcept {
    const auto kitIndex = static_cast<size_t>(params_.get(ParamId::DrumKit)) % kKits.size();
    const KitSpec& kit = kKits[kitIndex];
    const double tune = tuneRatio();
    const double ring = static_cast<double>(params_.get(ParamId::DrumRing));
    const auto hard = params_.get(ParamId::DrumHardness);
    const float wires = params_.get(ParamId::DrumWires);
    const auto db = [](float value) { return std::pow(10.0f, value / 20.0f); };
    const float kick = db(params_.get(ParamId::DrumKickLevel));
    const float snare = db(params_.get(ParamId::DrumSnareLevel));
    const float cymbals = db(params_.get(ParamId::DrumCymbalLevel));
    const float loud = 0.15f + 0.85f * strength;
    const Sound own = sound == Sound::RideBell ? Sound::Ride : sound;
    const bool adding = voice.active && voice.sound == own && sound >= Sound::HatOpen && sound <= Sound::Crash;
    if (!adding) {
        // Padding reaches past the modes in use, so nothing of the last sound may be left there.
        voice.zr.fill(0.0f);
        voice.zi.fill(0.0f);
        voice.ar.fill(0.0f);
        voice.ai.fill(0.0f);
        voice.padded = 0;
        voice.noise = 0.0f;
        voice.glide = 0.0f;
        voice.held = false;
    }
    voice.damping = 0.0f;

    switch (sound) {
        case Sound::Kick: {
            // The felt pushes the head out of tune, and it settles back within a few tens of milliseconds.
            voice.glide = 0.28f + 0.5f * strength;
            membrane(voice, kit.kickHz * tune, kit.kickSeconds, 1.1f * loud * kick, 5);
            noise(voice, (0.1f + 0.5f * hard) * kit.kickClick * loud * kick, 0.012, 600.0, 2500.0 + 5000.0 * static_cast<double>(hard));
            break;
        }
        case Sound::Snare:
            if (kit.brushes) {
                // Wire bristles spread over the head: more hiss than note, and it takes a moment to land.
                membrane(voice, kit.snareHz * tune, 0.07, 0.16f * loud * snare, 4);
                noise(voice, 0.55f * loud * snare, 0.1, 700.0, kit.noiseTop, 0.004);
            } else {
                voice.glide = 0.06f;
                membrane(voice, kit.snareHz * tune, kit.snareSeconds, 0.55f * loud * snare, 8);
                noise(voice, (0.15f + 0.85f * wires) * 0.7f * loud * snare, (0.06 + 0.18 * static_cast<double>(wires)) * ring, 1500.0, kit.noiseTop);
            }
            break;
        case Sound::RimShot:
            membrane(voice, kit.snareHz * tune, kit.snareSeconds, 0.7f * loud * snare, 8);
            setMode(voice, 8, 1750.0 * tune, 45.0, 0.5f * loud * snare, false);
            setMode(voice, 9, 3100.0 * tune, 60.0, 0.3f * loud * snare, false);
            voice.padded = 12;
            noise(voice, (0.2f + 0.9f * wires) * 0.7f * loud * snare, (0.06 + 0.14 * static_cast<double>(wires)) * ring, 1800.0, kit.noiseTop);
            break;
        case Sound::SideStick:
            setMode(voice, 0, 1250.0 * tune, 90.0, 0.7f * loud * snare, false);
            setMode(voice, 1, 2300.0 * tune, 130.0, 0.4f * loud * snare, false);
            setMode(voice, 2, kit.snareHz * 1.59 * tune, 60.0, 0.25f * loud * snare, false);
            voice.padded = 4;
            noise(voice, 0.25f * loud * snare, 0.006, 2000.0, 9000.0);
            break;
        case Sound::Swirl:
            noise(voice, 0.16f * (0.4f + 0.6f * strength) * snare, 0.25, 900.0, 7500.0, 0.05);
            voice.held = true;
            break;
        case Sound::TomLow: case Sound::TomMid: case Sound::TomHigh: {
            const double base = sound == Sound::TomLow ? 88.0 : sound == Sound::TomMid ? 124.0 : 168.0;
            voice.glide = 0.12f + 0.12f * strength;
            membrane(voice, base * kit.tomScale * tune, kit.tomSeconds, 0.95f * loud, 6);
            noise(voice, 0.1f * (0.3f + hard) * loud, 0.012, 500.0, 5000.0);
            break;
        }
        case Sound::HatClosed:
            cymbal(voice, sound, 0.009f * loud * cymbals, 62.0, strength, false);
            noise(voice, 0.09f * loud * cymbals, 0.05, 6000.0, 16000.0);
            break;
        case Sound::HatPedal:
            cymbal(voice, sound, 0.007f * loud * cymbals, 85.0, strength, false);
            noise(voice, 0.09f * loud * cymbals, 0.03, 700.0, 7000.0);
            break;
        case Sound::HatOpen:
            cymbal(voice, sound, 0.008f * loud * cymbals, 5.0 * kit.cymbalRing / ring, strength, adding);
            noise(voice, 0.07f * loud * cymbals, 0.3 * ring, 6000.0, 16000.0);
            break;
        case Sound::Ride:
            cymbal(voice, sound, 0.013f * loud * cymbals, kit.cymbalRing / ring, strength, adding);
            noise(voice, (0.03f + 0.08f * hard) * loud * cymbals, 0.02, 2800.0, 12000.0);  // the tip of the stick
            break;
        case Sound::RideBell:
            cymbal(voice, Sound::Ride, 0.012f * loud * cymbals, kit.cymbalRing / ring, strength, adding);
            noise(voice, 0.12f * loud * cymbals, 0.012, 2000.0, 9000.0);
            break;
        case Sound::Crash:
            cymbal(voice, sound, 0.018f * loud * cymbals, kit.cymbalRing / ring, strength, adding);
            noise(voice, 0.14f * loud * cymbals, 1.2 * ring, 3500.0, 15000.0, 0.002);
            break;
        case Sound::Tambourine:
            cymbal(voice, sound, 0.03f * loud * cymbals, 1.0, strength, false);
            noise(voice, 0.1f * loud * cymbals, 0.09, 5000.0, 14000.0);
            break;
        case Sound::Cowbell:
            setMode(voice, 0, 562.0 * tune, 16.0, 0.55f * loud, false);
            setMode(voice, 1, 845.0 * tune, 14.0, 0.5f * loud, false);
            setMode(voice, 2, 1680.0 * tune, 40.0, 0.12f * loud, false);
            voice.padded = 4;
            break;
        case Sound::BongoHigh: membrane(voice, 420.0 * tune, 0.11, 0.65f * loud, 5); noise(voice, 0.1f * loud, 0.005, 1500.0, 7000.0); break;
        case Sound::BongoLow: membrane(voice, 290.0 * tune, 0.14, 0.7f * loud, 5); noise(voice, 0.1f * loud, 0.005, 1200.0, 6000.0); break;
        case Sound::CongaHigh: membrane(voice, 300.0 * tune, 0.22, 0.75f * loud, 6); noise(voice, 0.08f * loud, 0.006, 900.0, 6000.0); break;
        case Sound::CongaLow: membrane(voice, 210.0 * tune, 0.3, 0.85f * loud, 6); noise(voice, 0.08f * loud, 0.006, 700.0, 5000.0); break;
        case Sound::CongaMute: membrane(voice, 310.0 * tune, 0.045, 0.75f * loud, 6); noise(voice, 0.15f * loud, 0.008, 1500.0, 8000.0); break;
        case Sound::Clave:
            setMode(voice, 0, 2450.0 * tune, 70.0, 0.75f * loud, false);
            setMode(voice, 1, 4900.0 * tune, 130.0, 0.1f * loud, false);
            voice.padded = 4;
            break;
        case Sound::Block:
            setMode(voice, 0, 1050.0 * tune, 75.0, 0.7f * loud, false);
            setMode(voice, 1, 2820.0 * tune, 110.0, 0.2f * loud, false);
            voice.padded = 4;
            break;
        case Sound::Shaker:
            noise(voice, 1.4f * loud, 0.05, 4500.0, 13000.0, 0.012);
            break;
        case Sound::Count: break;
    }
}

DrumKit::Voice* DrumKit::voiceFor(Sound sound) noexcept {
    // A cymbal keeps its one voice. Any other sound starts afresh and lets the last hit die away.
    if (sound >= Sound::HatOpen && sound <= Sound::Crash) {
        const Sound own = sound == Sound::RideBell ? Sound::Ride : sound;
        for (Voice& voice : voices_) {
            if (voice.active && voice.sound == own) return &voice;
        }
    }
    Voice* quietest = nullptr;
    float lowest = 1e9f;
    for (Voice& voice : voices_) {
        if (!voice.active) return &voice;
        if (voice.level < lowest) {
            lowest = voice.level;
            quietest = &voice;
        }
    }
    return quietest;
}

void DrumKit::cut(Voice& voice, float seconds) noexcept {
    voice.damping = std::max(voice.damping, 6.9f * static_cast<float>(kBlockSize / fs_) / seconds);
}

void DrumKit::noteOn(int32_t key, float velocity) noexcept {
    if (key < 0 || key >= kNumKeys) return;
    const Sound sound = soundOf(key + 21);
    const float strength = std::pow(std::clamp(velocity, 0.0f, 1.0f), params_.get(ParamId::VelocityCurve));

    // The two hi-hat plates closing stop what they were ringing.
    if (sound == Sound::HatClosed || sound == Sound::HatPedal) {
        for (Voice& voice : voices_) {
            if (voice.active && voice.sound == Sound::HatOpen) cut(voice, 0.03f);
        }
    }
    Sound stored = sound == Sound::RideBell ? Sound::Ride : sound;
    Voice* voice = voiceFor(sound);
    if (voice == nullptr) return;
    hit(*voice, sound, strength);

    const float width = params_.get(ParamId::DrumWidth);
    const float pan = std::clamp(panOf(static_cast<int32_t>(stored)) * 1.8f * width, -1.0f, 1.0f);
    voice->gainLeft = std::sqrt(0.5f * (1.0f - pan)) * 1.414f;
    voice->gainRight = std::sqrt(0.5f * (1.0f + pan)) * 1.414f;
    voice->key = key;
    voice->sound = stored;
    voice->level = 1.0f;
    voice->active = true;
}

void DrumKit::noteOff(int32_t key) noexcept {
    for (Voice& voice : voices_) {
        if (voice.active && voice.key == key && voice.held) {
            voice.held = false;
            cut(voice, 0.08f);
        }
    }
}

void DrumKit::allNotesOff() noexcept {
    for (Voice& voice : voices_) {
        voice.held = false;
        if (voice.active) cut(voice, 0.03f);
    }
}

int32_t DrumKit::shedVoices(int32_t count) noexcept {
    int32_t shed = 0;
    while (shed < count) {
        Voice* quietest = nullptr;
        float lowest = 1e9f;
        for (Voice& voice : voices_) {
            if (voice.active && voice.damping <= 0.0f && voice.level < lowest) {
                lowest = voice.level;
                quietest = &voice;
            }
        }
        if (quietest == nullptr) break;
        cut(*quietest, 0.02f);
        ++shed;
    }
    return shed;
}

void DrumKit::render(float* left, float* right) noexcept {
    const auto B = static_cast<size_t>(kBlockSize);
    std::fill_n(left, B, 0.0f);
    std::fill_n(right, B, 0.0f);
    const float glideDecay = std::exp(-static_cast<float>(kBlockSize) / (static_cast<float>(fs_) * kGlideSeconds));
    const float swirlStep = static_cast<float>(kTwoPi * 2.2 * kBlockSize / fs_);
    int32_t active = 0;

    for (Voice& voice : voices_) {
        if (!voice.active) continue;
        alignas(64) std::array<float, kBlockSize> out{};
        if (voice.padded > 0) {
            const ModeBankView bank{voice.zr.data(), voice.zi.data(), voice.ar.data(), voice.ai.data(), kNoInput, kNoInput, voice.padded};
            renderModes(bank, nullptr, out.data(), kBlockSize);
        }

        // A stretched head settles back to pitch: turn every mode by a little less each block. The
        // modes stand at 1 + glide times their pitch, so going to the next glide is a step of the
        // difference over that, and the last step takes what is left: the head ends on its pitch.
        if (voice.glide > 0.0f) {
            float next = voice.glide * glideDecay;
            if (next <= kGlideEnd) next = 0.0f;
            const float step = (next - voice.glide) / (1.0f + voice.glide);
            for (auto m = 0; m < voice.padded; ++m) {
                const auto i = static_cast<size_t>(m);
                const float angle = std::atan2(voice.ai[i], voice.ar[i]);
                const float ar = voice.ar[i];
                voice.ar[i] = ar - voice.ai[i] * angle * step;
                voice.ai[i] += ar * angle * step;
            }
            voice.glide = next;
        }

        if (voice.noise > 1e-5f) {
            float gain = 1.0f;
            if (voice.held) {
                // A brush going round: it sounds as it sweeps, and thins out at each turn.
                voice.swirl += swirlStep;
                if (voice.swirl > static_cast<float>(kTwoPi)) voice.swirl -= static_cast<float>(kTwoPi);
                gain = 0.65f + 0.35f * std::sin(voice.swirl);
            }
            for (size_t n = 0; n < B; ++n) {
                const float white = noise_.bipolar();
                voice.lowState += voice.lowCoef * (white - voice.lowState);
                voice.highState += voice.highCoef * (voice.lowState - voice.highState);
                voice.noiseOpen = std::min(1.0f, voice.noiseOpen + voice.noiseAttack);
                out[n] += gain * voice.noise * voice.noiseOpen * (voice.lowState - voice.highState);
                if (!voice.held) voice.noise *= voice.noiseDecay;
            }
        }

        float peak = 0.0f;
        for (size_t n = 0; n < B; ++n) {
            const float x = kOutputGain * out[n];
            peak = std::max(peak, std::abs(x));
            left[n] += x * voice.gainLeft;
            right[n] += x * voice.gainRight;
        }
        voice.level = peak;
        if (voice.damping > 0.0f) {
            if (voice.padded > 0) applyModeDamping(voice.zr.data(), voice.zi.data(), nullptr, voice.damping, voice.padded);
            voice.noise *= std::exp(-voice.damping);
        }
        const bool quiet = peak < kSilent && voice.noise < kSilent &&
                           (voice.padded == 0 || modeEnergy(voice.zr.data(), voice.zi.data(), voice.padded) < kSilent * kSilent);
        if (quiet && !voice.held) {
            voice.active = false;
            voice.key = -1;
            continue;
        }
        ++active;
    }
    activeVoices_ = active;
}

float DrumKit::keyLevel(int32_t key) const noexcept {
    float level = 0.0f;
    for (const Voice& voice : voices_) {
        if (voice.active && voice.key == key) level = std::max(level, voice.level);
    }
    return std::min(1.0f, std::sqrt(level));
}

}  // namespace hk
