/**
 * @file Particles.cpp
 * @brief Grain scheduling and rendering.
 */
#include "instruments/particles/Particles.h"

#include "core/LiveBuffer.h"

#include <algorithm>
#include <cmath>

#include "dsp/MathUtil.h"
#include "model/Temperament.h"

namespace hk {
namespace {

constexpr float kOutputGain = 0.14f;  ///< Sets the library level (preset_levels.py).
constexpr float kSustainThreshold = 0.5f;
constexpr float kSilent = 1e-4f;
constexpr double kMaxIncrement = 0.45;  ///< Grains above this would alias; they go silent instead.

/** Relative amplitude of harmonics 1, 2, 3, ... of each source. */
struct Harmonics {
    std::array<float, 8> amplitude;
};
constexpr std::array<Harmonics, 4> kHarmonics = {{
    {{1, 0, 0, 0, 0, 0, 0, 0}},                       // sine
    {{1, 0.6f, 0.4f, 0, 0.25f, 0, 0, 0.15f}},         // bell
    {{1, 0, 0, 0.4f, 0, 0, 0, 0.2f}},                 // glass
    {{1, 0, 0.33f, 0, 0.2f, 0, 0.14f, 0}},            // reed: odd harmonics
}};
constexpr int32_t kAirSource = 4;
constexpr double kLiveReferenceHz = 261.626;  ///< Middle C plays live sound back at its own pitch.
constexpr float kLiveGain = 6.0f;             ///< Live sound is quieter than the full-scale tables.
constexpr int32_t kAloneSource = 1;           ///< What a Live cloud is made of with no other part: bells.
constexpr double kShortestLiveGrain = 0.005;  ///< With less sound than this to read, a live grain is left out.

}  // namespace

Particles::Particles(const ParameterStore& params, double sampleRate) : params_(params), fs_(sampleRate) {
    tables_.assign(static_cast<size_t>((kTableSize + 1) * kNumSources), 0.0f);
    for (int32_t s = 0; s < kNumSources; ++s) {
        float* table = &tables_[static_cast<size_t>(s * (kTableSize + 1))];
        if (s == kAirSource) {
            // Smoothed noise: a pitched breath rather than a tone.
            Random rng(0xA12ull);
            float smooth = 0.0f;
            for (int32_t i = 0; i < kTableSize; ++i) {
                smooth += 0.25f * (rng.bipolar() - smooth);
                table[i] = 2.5f * smooth;
            }
        } else {
            const Harmonics& h = kHarmonics[static_cast<size_t>(s)];
            float peak = 0.0f;
            for (int32_t i = 0; i < kTableSize; ++i) {
                double x = 0.0;
                for (size_t n = 0; n < h.amplitude.size(); ++n) {
                    x += h.amplitude[n] * std::sin(kTwoPi * static_cast<double>(n + 1) * i / kTableSize);
                }
                table[i] = static_cast<float>(x);
                peak = std::max(peak, std::abs(table[i]));
            }
            for (int32_t i = 0; i < kTableSize; ++i) table[i] /= peak;
        }
        table[kTableSize] = table[0];
    }
    window_.resize(static_cast<size_t>(kWindowSize + 1));
    for (int32_t i = 0; i <= kWindowSize; ++i) {
        window_[static_cast<size_t>(i)] = static_cast<float>(0.5 * (1.0 - std::cos(kTwoPi * i / kWindowSize)));
    }
}

void Particles::noteOn(int32_t key, float velocity) noexcept {
    if (key < 0 || key >= kNumKeys) return;
    const auto k = static_cast<size_t>(key);
    const int32_t midi = key + 21;
    const double cents = temperamentCents(static_cast<int32_t>(params_.get(ParamId::Temperament)),
                                          static_cast<int32_t>(params_.get(ParamId::TemperamentKey)), midi);
    Cloud& cloud = clouds_[k];
    cloud.hz = midiToHz(static_cast<double>(midi), params_.get(ParamId::TuningA4)) * centsToRatio(cents);
    cloud.velocity = std::pow(std::clamp(velocity, 0.0f, 1.0f), params_.get(ParamId::VelocityCurve));
    cloud.held = true;
    if (!cloud.active) {
        cloud.active = true;
        cloud.level = 0.0f;
        cloud.pending = 1.0f;  // the first grain answers the key at once
    }
    keyDown_[k] = true;
}

void Particles::noteOff(int32_t key) noexcept {
    if (key < 0 || key >= kNumKeys) return;
    const auto k = static_cast<size_t>(key);
    keyDown_[k] = false;
    if (sustain_ < kSustainThreshold) clouds_[k].held = false;
}

void Particles::setPedal(Pedal pedal, float value) noexcept {
    if (pedal != Pedal::Sustain) return;
    sustain_ = value;
    if (value >= kSustainThreshold) return;
    for (size_t k = 0; k < clouds_.size(); ++k) {
        if (!keyDown_[k]) clouds_[k].held = false;
    }
}

void Particles::allNotesOff() noexcept {
    sustain_ = 0.0f;
    keyDown_.fill(false);
    for (Cloud& cloud : clouds_) cloud.held = false;
}

void Particles::spawn(const Cloud& cloud, float gain) noexcept {
    Grain* slot = nullptr;
    for (Grain& grain : grains_) {
        if (grain.increment == 0.0) {
            slot = &grain;
            break;
        }
    }
    if (slot == nullptr) return;  // the pool is full: this cloud is simply a little thinner

    const float spreadCents = params_.get(ParamId::ParticleSpread);
    double ratio = centsToRatio(spreadCents * rng_.bipolar()) * static_cast<double>(bend_.ratio());
    if (rng_.uniform() < params_.get(ParamId::ParticleShimmer)) ratio *= rng_.uniform() < 0.3 ? 4.0 : 2.0;
    auto source = static_cast<int32_t>(params_.get(ParamId::ParticleSource));
    if (source == kLiveSource && live_ != nullptr && !live_->fed) source = kAloneSource;  // or it would be silent
    const bool fromLive = source == kLiveSource && live_ != nullptr;
    const double increment = fromLive ? cloud.hz * ratio / kLiveReferenceHz : cloud.hz * ratio / fs_ * kTableSize;
    if (!fromLive && increment >= kMaxIncrement * kTableSize) return;

    const float scatter = params_.get(ParamId::ParticleScatter);
    const float pan = scatter * rng_.bipolar();
    float seconds = params_.get(ParamId::ParticleSize) * 1e-3f * (0.7f + 0.6f * static_cast<float>(rng_.uniform()));

    if (fromLive) {
        // The buffer is a ring: only the last `frames` written are in it, and fewer just after the
        // engine starts. A grain must stay inside them from its first sample to its last. Reading
        // past the write head, or so far back that the read wraps round to it, plays the newest
        // sound and the oldest end to end: a step in the middle of the grain, heard as a click.
        const double written = static_cast<double>(live_->position);
        const double history = std::min(written, static_cast<double>(live_->frames));
        // A high note reads many frames for each one it plays. If the grain needs more than there
        // are, it is shortened to what there is, which keeps its pitch. Two frames are kept spare:
        // interpolation reads one further, and the shortened time is rounded to a float.
        const double fits = (history - 2.0) / (fs_ * increment);  // seconds of grain there is sound for
        if (static_cast<double>(seconds) > fits) {
            if (fits < kShortestLiveGrain) return;
            seconds = static_cast<float>(fits);
        }
        // Far enough back that a grain playing forward cannot catch up with the writing.
        const double newest = written - seconds * fs_ * increment - 1.0;
        // A grain slower than the writing is caught up from behind instead: by its end the oldest
        // sound it could have started in has been written over.
        const double overtaken = std::max(0.0, seconds * fs_ * (1.0 - increment));
        const double oldest = std::max(0.0, written - static_cast<double>(live_->frames) + overtaken);
        // Memory reaches back from there, as far as the buffer goes.
        const double reach = std::min<double>(params_.get(ParamId::ParticleRegion) * fs_, std::max(0.0, newest - oldest));
        slot->phase = newest - rng_.uniform() * reach;
    } else {
        slot->phase = rng_.uniform() * kTableSize;
    }
    slot->increment = increment;
    slot->position = 0.0f;
    slot->step = 1.0f / (seconds * static_cast<float>(fs_));
    slot->left = gain * std::sqrt(0.5f * (1.0f - pan));
    slot->right = gain * std::sqrt(0.5f * (1.0f + pan));
    slot->source = source;
}

void Particles::render(float* left, float* right) noexcept {
    const auto B = static_cast<size_t>(kBlockSize);
    std::fill_n(left, B, 0.0f);
    std::fill_n(right, B, 0.0f);

    const float blockSeconds = kBlockSize / static_cast<float>(fs_);
    // Grains already sounding bend with the wheel; new ones start at its pitch (see spawn).
    const float bendRatio = bend_.step(std::exp(-blockSeconds / BendGlide::kSeconds));
    if (bendRatio != 1.0f) {
        for (Grain& grain : grains_) grain.increment *= static_cast<double>(bendRatio);
    }
    const float density = params_.get(ParamId::ParticleDensity);
    const float sizeSeconds = params_.get(ParamId::ParticleSize) * 1e-3f;
    const float attackStep = blockSeconds / std::max(params_.get(ParamId::ParticleBloom), 0.005f);
    const float fade = std::exp(-6.9f * blockSeconds / std::max(params_.get(ParamId::ParticleFade), 0.02f));
    const float overlap = std::max(1.0f, density * sizeSeconds);
    const float normal = kOutputGain / std::sqrt(overlap);

    int32_t clouds = 0;
    for (Cloud& cloud : clouds_) {
        if (!cloud.active) continue;
        if (cloud.held) {
            cloud.level = std::min(1.0f, cloud.level + attackStep);
        } else {
            cloud.level *= fade;
            if (cloud.level < kSilent) {
                cloud.active = false;
                continue;
            }
        }
        ++clouds;
        cloud.pending += density * blockSeconds;
        while (cloud.pending >= 1.0f) {
            cloud.pending -= 1.0f;
            spawn(cloud, normal * cloud.level * (0.3f + 0.7f * cloud.velocity));
        }
    }
    activeClouds_ = clouds;

    int32_t active = 0;
    for (Grain& grain : grains_) {
        if (grain.increment == 0.0) continue;
        ++active;
        const bool fromLive = grain.source == kLiveSource && live_ != nullptr;
        const float* table = fromLive ? nullptr : &tables_[static_cast<size_t>(std::min(grain.source, kNumSources - 1) * (kTableSize + 1))];
        double phase = grain.phase;
        float position = grain.position;
        for (size_t n = 0; n < B; ++n) {
            float x = 0.0f;
            if (fromLive) {
                x = kLiveGain * live_->read(phase);
            } else {
                const auto i = static_cast<int32_t>(phase);
                const float f = static_cast<float>(phase - i);
                x = table[i] + f * (table[i + 1] - table[i]);
            }
            const float w = position * kWindowSize;
            const auto j = std::min(static_cast<int32_t>(w), kWindowSize - 1);
            const float envelope = window_[static_cast<size_t>(j)] +
                                   (w - static_cast<float>(j)) * (window_[static_cast<size_t>(j + 1)] - window_[static_cast<size_t>(j)]);
            const float sample = x * envelope;
            left[n] += sample * grain.left;
            right[n] += sample * grain.right;
            phase += grain.increment;
            if (!fromLive && phase >= kTableSize) phase -= kTableSize;
            position += grain.step;
            if (position >= 1.0f) {
                grain.increment = 0.0;  // free the slot
                break;
            }
        }
        grain.phase = phase;
        grain.position = position;
    }
    activeGrains_ = active;
}

float Particles::keyLevel(int32_t key) const noexcept {
    if (key < 0 || key >= kNumKeys) return 0.0f;
    return clouds_[static_cast<size_t>(key)].level;
}

}  // namespace hk
