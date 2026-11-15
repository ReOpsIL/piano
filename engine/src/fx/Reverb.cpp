/**
 * @file Reverb.cpp
 * @brief FDN reverberator implementation.
 */
#include "fx/Reverb.h"

#include <cmath>

#include "dsp/MathUtil.h"

namespace hk {
namespace {
// Mutually prime-ish base delays (ms) for size = 1; scaled down for smaller rooms.
constexpr std::array<float, 8> kBaseMs = {31.7f, 37.9f, 43.3f, 47.1f, 53.9f, 61.3f, 67.1f, 73.9f};
constexpr std::array<float, 4> kDiffuserMs = {4.77f, 3.59f, 2.73f, 1.87f};
constexpr float kMaxSizeScale = 1.6f;
constexpr float kModDepthSamplesAt48k = 6.0f;
/**
 * Where the room's absorption begins. Air and soft surfaces take the treble out of a tail from a
 * few kilohertz up, so damping is a shelf: below this the decay is the room's own, above it the
 * decay is shortened by the damping ratio. Matching the ratio at Nyquist instead (a one-pole
 * low-pass, as Jot's first-order design does) left everything under 10 kHz untouched, and the
 * control did nothing anyone could hear.
 */
constexpr double kDampingCornerHz = 2500.0;

/**
 * What each type changes in the same network. A plate is dense and bright at once, so it has very
 * short lines and heavy diffusion. A chamber is a small hard room. A spring is a few short echoes
 * smeared in time, which is the job of the allpass chain on its output: low notes go through it
 * more slowly than high ones, and that delay across pitch is the chirp of a real spring.
 */
struct ReverbType {
    float lengthScale;
    float diffusion;
    float hfScale;  ///< Multiplies the ratio of high to low decay.
};
constexpr std::array<ReverbType, 4> kTypes = {{
    {1.0f, 0.62f, 1.0f},
    {0.38f, 0.74f, 1.6f},
    {0.62f, 0.68f, 0.85f},
    {0.3f, 0.5f, 0.7f},
}};
constexpr int32_t kSpringType = 3;
constexpr float kSpringCoefficient = 0.58f;

float sizeToScale(float size) noexcept { return 0.25f + (kMaxSizeScale - 0.25f) * size * size; }
}  // namespace

void Reverb::prepare(double sampleRate) {
    fs_ = sampleRate;
    const double msToSamples = sampleRate / 1000.0;
    predelay_.allocate(static_cast<size_t>(100.0 * msToSamples) + 4);
    for (int i = 0; i < kDiffusers; ++i) {
        diffusers_[i].length = std::max<size_t>(1, static_cast<size_t>(kDiffuserMs[i] * msToSamples));
        diffusers_[i].delay.allocate(diffusers_[i].length + 1);
        diffusers_[i].gain = 0.62f;
    }
    const float modDepth = kModDepthSamplesAt48k * static_cast<float>(sampleRate / 48000.0);
    for (int i = 0; i < kLines; ++i) {
        baseLengthMs_[i] = kBaseMs[i];
        lines_[i].allocate(static_cast<size_t>(kBaseMs[i] * kMaxSizeScale * msToSamples + modDepth + 8));
        modRate_[i] = static_cast<float>(kTwoPi * (0.11 + 0.037 * i) / sampleRate);
        modPhase_[i] = static_cast<float>(i) * 0.7f;
    }
    lengthSmoothing_ = onePoleCoefficient(0.25, sampleRate);
    shelfCoeff_ = static_cast<float>(1.0 - std::exp(-kTwoPi * kDampingCornerHz / sampleRate));
    setSettings(settings_);
    for (int i = 0; i < kLines; ++i) currentLength_[i] = targetLength_[i];
    reset();
}

void Reverb::reset() noexcept {
    predelay_.clear();
    for (auto& d : diffusers_) d.delay.clear();
    for (auto& l : lines_) l.clear();
    lpState_.fill(0.0f);
    springL_.fill(0.0f);
    springR_.fill(0.0f);
}

void Reverb::setSettings(const ReverbSettings& s) noexcept {
    settings_ = s;
    const ReverbType& type = kTypes[static_cast<size_t>(std::clamp(s.type, 0, 3))];
    const float scale = sizeToScale(std::clamp(s.size, 0.0f, 1.0f)) * type.lengthScale;
    diffusion_ = type.diffusion;
    hfScale_ = type.hfScale;
    springCoefficient_ = s.type == kSpringType ? kSpringCoefficient : 0.0f;
    for (int i = 0; i < kLines; ++i) {
        targetLength_[i] = static_cast<float>(baseLengthMs_[i] * scale * fs_ / 1000.0);
    }
    predelaySamples_ = std::clamp(s.predelayMs, 0.0f, 99.0f) * static_cast<float>(fs_ / 1000.0);
    updateLineGains();
}

void Reverb::updateLineGains() noexcept {
    // Per-line gain g = 10^(-3 d / (T60 fs)) gives the requested RT60 for a line of length d.
    // The absorbent shelf makes high frequencies decay faster: above kDampingCornerHz a pass
    // through the line loses gHf instead of g, so the HF RT60 is the low one times hfRatio.
    const float t60 = std::max(0.1f, settings_.decaySec);
    const float hfRatio = std::min(1.0f, hfScale_ * (1.0f - 0.85f * std::clamp(settings_.damping, 0.0f, 1.0f)));  // T60(HF)/T60(LF)
    for (int i = 0; i < kLines; ++i) {
        const float d = targetLength_[i];
        const float g = std::pow(10.0f, -3.0f * d / (t60 * static_cast<float>(fs_)));
        const float gHf = std::pow(10.0f, -3.0f * d / (t60 * hfRatio * static_cast<float>(fs_)));
        feedbackGain_[i] = g;
        // The shelf passes the band below the corner at unity and what is above it at gHf/g.
        shelfGain_[i] = std::clamp(gHf / g, 0.01f, 1.0f);
    }
}

void Reverb::process(const float* inL, const float* inR, float* outL, float* outR, size_t frames) noexcept {
    const float modDepth = kModDepthSamplesAt48k * static_cast<float>(fs_ / 48000.0);
    constexpr float kHouseholder = 2.0f / static_cast<float>(kLines);

    for (size_t n = 0; n < frames; ++n) {
        // Pre-delay and input diffusion on the mono sum (stereo image comes from the taps).
        predelay_.push(0.5f * (inL[n] + inR[n]));
        float x = predelaySamples_ >= 1.0f ? predelay_.readFractional(predelaySamples_) : predelay_.read(1);
        for (auto& ap : diffusers_) {
            ap.gain = diffusion_;
            x = ap.process(x);
        }

        // Read the delay lines (modulated, smoothed lengths) and apply absorbent filters.
        std::array<float, kLines> y{};
        float sum = 0.0f;
        for (int i = 0; i < kLines; ++i) {
            currentLength_[i] = targetLength_[i] + lengthSmoothing_ * (currentLength_[i] - targetLength_[i]);
            modPhase_[i] += modRate_[i];
            if (modPhase_[i] > static_cast<float>(kTwoPi)) modPhase_[i] -= static_cast<float>(kTwoPi);
            const float len = currentLength_[i] + modDepth * (1.0f + std::sin(modPhase_[i]));
            const float raw = lines_[i].readFractional(std::max(2.0f, len)) * feedbackGain_[i];
            // First-order shelf: the low band through, the rest scaled. Its gain never exceeds one,
            // so no setting can make the loop grow.
            lpState_[i] += shelfCoeff_ * (raw - lpState_[i]);
            y[i] = lpState_[i] + shelfGain_[i] * (raw - lpState_[i]);
            sum += y[i];
        }

        // Householder feedback: f_i = y_i - (2/N) sum(y), plus input with alternating signs.
        const float h = kHouseholder * sum;
        for (int i = 0; i < kLines; ++i) {
            const float sign = (i & 1) ? -1.0f : 1.0f;
            lines_[i].push(y[i] - h + sign * x);
        }

        float wetL = 0.35f * (y[0] - y[2] + y[4] - y[6]);
        float wetR = 0.35f * (y[1] - y[3] + y[5] - y[7]);
        if (springCoefficient_ != 0.0f) {
            const float a = springCoefficient_;
            for (size_t stage = 0; stage < kSpringStages; ++stage) {
                const float outLeft = springL_[stage] - a * wetL;
                springL_[stage] = wetL + a * outLeft;
                wetL = outLeft;
                const float outRight = springR_[stage] - a * wetR;
                springR_[stage] = wetR + a * outRight;
                wetR = outRight;
            }
        }
        outL[n] = wetL;
        outR[n] = wetR;
    }
}

}  // namespace hk
