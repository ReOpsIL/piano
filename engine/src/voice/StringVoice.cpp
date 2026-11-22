/**
 * @file StringVoice.cpp
 * @brief Per-key string vibration (see header).
 */
#include "voice/StringVoice.h"

#include <algorithm>
#include <cstring>

#include "model/CalibrationData.h"

namespace hk {
namespace {
constexpr float kSilenceEnergy = 1e-13f;  ///< ~ -130 dB re. a loud note: inaudible.
constexpr float kKillRate = 350.0f;       ///< 1/s: ~20 ms fade for stolen voices.
/**
 * A voice also ends once it has decayed 70 dB below its peak. With two-way coupling a decayed
 * string keeps receiving a tiny drive from the others and would otherwise never fall below the
 * absolute floor; at -70 dB it is inaudible, and if its damper is up the (cheaper) sympathetic
 * resonator of the key takes over.
 */
constexpr float kRelativeFloor = 1e-7f;
}  // namespace

void StringVoice::prepare(double sampleRate) {
    invSampleRate_ = static_cast<float>(1.0 / sampleRate);
    const auto n = static_cast<size_t>(padToSimd(kMaxModesPerKey));
    zr_.resize(n);
    zi_.resize(n);
    ar_.resize(n);
    ai_.resize(n);
    cr_.resize(n);
    ci_.resize(n);
    damperRate_.resize(n);
    dr_.resize(n);
    di_.resize(n);
}

void StringVoice::loadCoefficients(const KeyModel& model) noexcept {
    const ModeArrays& m = model.strings;
    padded_ = m.padded;
    const size_t bytes = static_cast<size_t>(padded_) * sizeof(float);
    std::memcpy(ar_.data(), m.ar.data(), bytes);
    std::memcpy(ai_.data(), m.ai.data(), bytes);
    std::memcpy(damperRate_.data(), model.damperRate.data(), bytes);
    std::memcpy(dr_.data(), model.driveR.data(), bytes);
    std::memcpy(di_.data(), model.driveI.data(), bytes);
    zr_.clear();
    zi_.clear();
    highpass_.setHighpass(0.5 * model.design.targetHz, 0.7071, 1.0 / invSampleRate_);
    highpass_.reset();
    outputGain_ = model.outputGain;
    phantomWeight_ = model.phantomWeight;
    phantomBroadband_ = model.phantomBroadband;
    longAr_ = model.longAr;
    longAi_ = model.longAi;
    longC_ = model.longC;
    longZr_.fill(0.0f);
    longZi_.fill(0.0f);
    squareDc_.setCutoff(20.0, 1.0 / invSampleRate_);
    squareDc_.reset();
}

void StringVoice::addPhantom(float* block, int32_t frames, float amount) noexcept {
    const float w = amount * phantomWeight_;
    if (w <= 0.0f || outputGain_ <= 0.0f) return;
    const float inv = 1.0f / outputGain_;
    const auto gain = static_cast<float>(calib::kPhantomGain) * w;
    const float broadband = phantomBroadband_;
    for (int32_t n = 0; n < frames; ++n) {
        const float y = block[n] * inv;                // normalised transverse motion (force proxy)
        const float s = squareDc_.process(y * y);      // tension modulation, DC removed
        float longitudinal = 0.0f;
        for (size_t i = 0; i < 2; ++i) {
            const float r = longAr_[i] * longZr_[i] - longAi_[i] * longZi_[i] + longC_[i] * s;
            const float im = longAr_[i] * longZi_[i] + longAi_[i] * longZr_[i];
            longZr_[i] = r;
            longZi_[i] = im;
            longitudinal += r;
        }
        block[n] += gain * outputGain_ * (broadband * s + longitudinal);
    }
}

void StringVoice::strike(const KeyModel& model, const ForcePulse& pulse, float unaCorda,
                         uint32_t generation) noexcept {
    if (!active_ || killing_ || keyIndex_ != model.design.index) {
        // Fresh strings (or a model rebuild while silent): take the newest coefficients.
        loadCoefficients(model);
        keyIndex_ = model.design.index;
        generation_ = generation;
        forcePos_ = forceLen_ = 0;
    }
    active_ = true;
    killing_ = false;
    peakEnergy_ = 0.0f;
    pan_ = static_cast<float>(model.design.pan);

    // Input weights: blend between "all strings" and "all but (part of) the last string".
    // With hammer weights h = [1, .., 1, 1-u] and the force shared by sum(h) = S - u:
    //   c = (S * c_all - u * c_last) / (S - u)
    const ModeArrays& m = model.strings;
    const float S = static_cast<float>(model.design.stringCount);
    const float u = (model.design.stringCount > 1) ? std::clamp(unaCorda, 0.0f, 1.0f) : 0.0f;
    const float inv = 1.0f / (S - u);
    for (int32_t i = 0; i < padded_ && i < m.padded; ++i) {
        cr_[static_cast<size_t>(i)] = (S * m.cr[static_cast<size_t>(i)] - u * model.cLastR[static_cast<size_t>(i)]) * inv;
        ci_[static_cast<size_t>(i)] = (S * m.ci[static_cast<size_t>(i)] - u * model.cLastI[static_cast<size_t>(i)]) * inv;
    }

    // Queue the pulse: compact the unread part to the front, then add the new pulse on top.
    const int32_t remaining = forceLen_ - forcePos_;
    if (remaining > 0 && forcePos_ > 0) {
        std::memmove(force_.data(), force_.data() + forcePos_, static_cast<size_t>(remaining) * sizeof(float));
    }
    forceLen_ = std::max(remaining, 0);
    forcePos_ = 0;
    const int32_t len = std::min<int32_t>(pulse.length, static_cast<int32_t>(force_.size()));
    for (int32_t i = forceLen_; i < len; ++i) force_[static_cast<size_t>(i)] = 0.0f;
    for (int32_t i = 0; i < len; ++i) force_[static_cast<size_t>(i)] += pulse.force[static_cast<size_t>(i)];
    forceLen_ = std::max(forceLen_, len);
}

void StringVoice::render(float* out, int32_t frames, float damperEngagement, float damperStrength,
                         const float* drive) noexcept {
    if (!active_) return;
    ModeBankView bank{zr_.data(), zi_.data(), ar_.data(), ai_.data(), cr_.data(), ci_.data(), padded_};

    int32_t n = 0;
    const int32_t forced = std::min(frames, forceLen_ - forcePos_);
    if (drive != nullptr) {
        // Two-way coupling: hammer force (if any) and the other keys' bridge motion together.
        alignas(16) float force[kMaxKernelFrames] = {};
        for (int32_t i = 0; i < forced; ++i) force[i] = force_[static_cast<size_t>(forcePos_ + i)];
        renderModesDriven(bank, dr_.data(), di_.data(), forced > 0 ? force : nullptr, drive, out, frames);
        forcePos_ += std::max(0, forced);
        n = frames;
    } else if (forced > 0) {
        renderModes(bank, force_.data() + forcePos_, out, forced);
        forcePos_ += forced;
        n = forced;
    }
    if (n < frames) renderModes(bank, nullptr, out + n, frames - n);

    // Dampers / kill fades act once per block (smooth enough at 64 samples, far cheaper).
    if (killing_) {
        applyModeDamping(zr_.data(), zi_.data(), nullptr, kKillRate * static_cast<float>(frames) * invSampleRate_, padded_);
    } else if (damperEngagement > 0.0f) {
        applyModeDamping(zr_.data(), zi_.data(), damperRate_.data(),
                         damperEngagement * damperStrength * static_cast<float>(frames), padded_);
    }

    energy_ = modeEnergy(zr_.data(), zi_.data(), padded_);
    peakEnergy_ = std::max(peakEnergy_, energy_);
    if (forcePos_ >= forceLen_ && (energy_ < kSilenceEnergy || energy_ < kRelativeFloor * peakEnergy_)) {
        active_ = false;
        killing_ = false;
        forcePos_ = forceLen_ = 0;
        energy_ = 0.0f;
    }
}

}  // namespace hk
