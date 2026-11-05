/**
 * @file SympatheticBank.cpp
 * @brief Sympathetic resonance processing (see header).
 */
#include "voice/SympatheticBank.h"

#include <cmath>
#include <cstring>

#include "voice/ModalKernel.h"

namespace hk {
namespace {
constexpr float kSilence = 1e-14f;
}

void SympatheticBank::prepare() {
    const auto n = static_cast<size_t>(padToSimd(kMaxSympatheticModes));
    for (KeyState& k : keys_) {
        k.zr.resize(n);
        k.zi.resize(n);
        k.ar.resize(n);
        k.ai.resize(n);
        k.cr.resize(n);
        k.ci.resize(n);
        k.damperRate.resize(n);
        k.padded = 0;
    }
}

void SympatheticBank::setModel(const ModelSet& models) noexcept {
    for (size_t i = 0; i < keys_.size(); ++i) {
        KeyState& k = keys_[i];
        const KeyModel& m = models.keys[i];
        k.padded = m.sympathetic.padded;
        const size_t bytes = static_cast<size_t>(k.padded) * sizeof(float);
        std::memcpy(k.ar.data(), m.sympathetic.ar.data(), bytes);
        std::memcpy(k.ai.data(), m.sympathetic.ai.data(), bytes);
        std::memcpy(k.cr.data(), m.sympathetic.cr.data(), bytes);
        std::memcpy(k.ci.data(), m.sympathetic.ci.data(), bytes);
        std::memcpy(k.damperRate.data(), m.sympatheticDamperRate.data(), bytes);
        k.pan = static_cast<float>(m.design.pan);
        k.zr.clear();
        k.zi.clear();
        k.energy = 0.0f;
    }
}

void SympatheticBank::reset() noexcept {
    for (KeyState& k : keys_) {
        k.zr.clear();
        k.zi.clear();
        k.energy = 0.0f;
    }
}

void SympatheticBank::process(const float* drive, int32_t frames, const std::array<float, 88>& damper,
                              const std::array<bool, 88>& voiceActive, float damperStrength, float* outL,
                              float* outR, float width) noexcept {
    alignas(16) float keyOut[kMaxKernelFrames];
    openKeys_ = 0;
    for (size_t i = 0; i < keys_.size(); ++i) {
        KeyState& k = keys_[i];
        if (k.padded == 0) continue;
        if (voiceActive[i]) {
            if (k.energy > 0.0f) {
                k.zr.clear();
                k.zi.clear();
                k.energy = 0.0f;
            }
            continue;
        }
        const bool open = damper[i] < 0.98f;
        if (!open && k.energy < kSilence) continue;
        ++openKeys_;

        std::memset(keyOut, 0, sizeof(float) * static_cast<size_t>(frames));
        ModeBankView bank{k.zr.data(), k.zi.data(), k.ar.data(), k.ai.data(), k.cr.data(), k.ci.data(), k.padded};
        // Damped keys are not driven: they only ring out their residual energy.
        renderModes(bank, open ? drive : nullptr, keyOut, frames);
        if (damper[i] > 0.0f) {
            applyModeDamping(k.zr.data(), k.zi.data(), k.damperRate.data(),
                             damper[i] * damperStrength * static_cast<float>(frames), k.padded);
        }
        k.energy = modeEnergy(k.zr.data(), k.zi.data(), k.padded);

        const float p = std::clamp(k.pan * width, -1.0f, 1.0f);
        const float gl = std::sqrt(0.5f * (1.0f - p));
        const float gr = std::sqrt(0.5f * (1.0f + p));
        for (int32_t n = 0; n < frames; ++n) {
            outL[n] += gl * keyOut[n];
            outR[n] += gr * keyOut[n];
        }
    }
}

}  // namespace hk
