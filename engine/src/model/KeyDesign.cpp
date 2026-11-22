/**
 * @file KeyDesign.cpp
 * @brief Derives the per-key scale design from the calibration curves.
 */
#include "model/Temperament.h"
#include "model/KeyDesign.h"

#include <algorithm>
#include <cmath>

#include "dsp/MathUtil.h"
#include "model/CalibrationData.h"

namespace hk {

double stretchCents(double midi) noexcept {
    return interpolateTable(calib::kStretchMidi, calib::kStretchCents, midi);
}

namespace {

double speakingLength(double midi) {
    using namespace calib;
    const double ideal = [&](double m) {
        return kTrebleLengthC8 * std::pow(kLengthRatioPerOctave, (108.0 - m) / 12.0);
    }(std::max(midi, kLengthBreakMidi));
    if (midi >= kLengthBreakMidi) return ideal;
    // Foreshortened bass: log-linear from the break point down to the A0 length.
    const double t = (kLengthBreakMidi - midi) / (kLengthBreakMidi - 21.0);
    return std::exp(lerp(std::log(ideal), std::log(kLengthA0), t));
}

}  // namespace

KeyDesign designKey(int32_t index, const DesignParams& params) {
    using namespace calib;
    KeyDesign k;
    k.index = std::clamp(index, 0, 87);
    k.midi = 21 + k.index;
    const double m = static_cast<double>(k.midi);

    // Tuning: the temperament + stretch, applied to partial 1.
    k.targetHz = midiToHz(m, params.a4Hz) *
                 centsToRatio(params.stretch * stretchCents(m) +
                              temperamentCents(params.temperament, params.temperamentKey, k.midi));
    const KeyVoicing* voicing = params.voicing;
    if (voicing != nullptr) k.targetHz *= centsToRatio(voicing->value(VoicingId::Tuning, k.index));

    k.stringCount = k.midi <= params.singleStringsTop ? 1 : (k.midi <= params.doubleStringsTop ? 2 : 3);
    k.lengthM = speakingLength(m);
    k.tensionN = interpolateTable(kTensionMidi, kTensionN, m) * params.tension;

    // Smaller instruments: the bass and middle strings get shorter (the treble barely changes).
    // At equal pitch and tension a shorter string of the same wire is stiffer: B ~ 1/L^2.
    const double sizeRatio = std::clamp(params.sizeM / kReferenceSizeM, 0.3, 1.2);
    const double sizeWeight = std::clamp((96.0 - m) / (96.0 - 48.0), 0.0, 1.0);
    const double lengthScale = lerp(1.0, std::pow(sizeRatio, 0.9) * params.stringLength, sizeWeight);
    k.lengthM *= lengthScale;
    k.lengthScale = lengthScale;
    const double stiffening = std::min(6.0, 1.0 / (lengthScale * lengthScale));

    k.inharmonicity = std::pow(10.0, interpolateTable(kInharmonicityMidi, kInharmonicityLog10, m)) *
                      stiffening * std::max(0.0, params.inharmonicity);
    if (voicing != nullptr) k.inharmonicity *= voicing->value(VoicingId::Inharmonicity, k.index);
    k.f0 = k.targetHz / std::sqrt(1.0 + k.inharmonicity);

    // T = mu (2 L f0)^2  ->  mu, and the characteristic impedance Z = sqrt(T mu) = T / (2 L f0).
    const double waveSpeed = 2.0 * k.lengthM * k.f0;
    k.densityKgM = k.tensionN / (waveSpeed * waveSpeed);
    k.impedance = k.tensionN / waveSpeed;

    const double strikeVoicing = voicing != nullptr ? voicing->value(VoicingId::StrikePoint, k.index) : 1.0;
    k.strikeRatio = std::clamp(interpolateTable(kStrikeMidi, kStrikeRatio, m) * params.strikePoint * strikeVoicing,
                               0.02, 0.45);
    k.hasDamper = k.midi < kFirstUndampedKey;
    k.pan = std::clamp((m - 64.5) / 43.5, -1.0, 1.0);

    k.hammer.massKg = interpolateTable(kHammerMidi, kHammerMassG, m) * 1e-3;
    k.hammer.exponent = interpolateTable(kHammerMidi, kHammerExponent, m);
    k.hammer.contactTimeMs = interpolateTable(kContactMidi, kContactMs, m);
    k.hammer.hysteresis = 0.15 * params.feltDamping;
    k.hammer.reflectionScale = params.waveReturn;
    // Stiffness is fitted later (HammerModel::fitStiffness) to hit the target contact time.
    return k;
}

}  // namespace hk
