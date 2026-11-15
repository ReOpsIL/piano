/**
 * @file TestSynth.cpp
 * @brief The synthesizer's voice features: each does what its control says, and none can run away.
 */
#include <algorithm>
#include <cmath>
#include <complex>
#include <memory>
#include <utility>
#include <vector>

#include "TestFramework.h"
#include "core/Parameters.h"
#include "instruments/synth/Synthesizer.h"

namespace {

using P = hk::ParamId;
constexpr double kRate = 48000.0;
constexpr int32_t kC4 = 39;  // key index
constexpr double kC4Hz = 261.626;

struct Signal {
    std::vector<float> l, r;
    double energy(size_t from = 0, size_t to = 0) const {
        double e = 0.0;
        if (to == 0 || to > l.size()) to = l.size();
        for (size_t i = from; i < to; ++i) e += l[i] * l[i] + r[i] * r[i];
        return e;
    }
};

/** A synth with its parameters, played from the test. */
class Rig {
public:
    explicit Rig(std::vector<std::pair<P, float>> overrides) {
        for (const auto& [id, value] : overrides) store_.set(id, value);
        synth_ = std::make_unique<hk::Synthesizer>(store_, kRate);
    }
    hk::Synthesizer& synth() { return *synth_; }
    hk::ParameterStore& store() { return store_; }

    /** Renders whole blocks and appends them. */
    void run(double seconds) {
        const auto blocks = static_cast<int32_t>(seconds * kRate / hk::kBlockSize);
        std::vector<float> left(static_cast<size_t>(hk::kBlockSize)), right(left);
        for (int32_t b = 0; b < blocks; ++b) {
            synth_->render(left.data(), right.data());
            out.l.insert(out.l.end(), left.begin(), left.end());
            out.r.insert(out.r.end(), right.begin(), right.end());
        }
    }
    Signal out;

private:
    hk::ParameterStore store_;
    std::unique_ptr<hk::Synthesizer> synth_;
};

/** Energy at one frequency, over a stretch of the signal. */
double tone(const Signal& s, double from, double to, double hz) {
    std::complex<double> sum = 0.0;
    const auto first = static_cast<size_t>(from * kRate);
    const auto last = std::min(static_cast<size_t>(to * kRate), s.l.size());
    for (size_t i = first; i < last; ++i) {
        const double t = static_cast<double>(i - first) / static_cast<double>(last - first);
        const double window = 0.5 - 0.5 * std::cos(2.0 * M_PI * t);
        sum += window * (s.l[i] + s.r[i]) * std::polar(1.0, -2.0 * M_PI * hz * static_cast<double>(i) / kRate);
    }
    return std::norm(sum);
}

/** Pitch from upward zero crossings of the left channel, over a stretch. */
double pitch(const Signal& s, double from, double to) {
    const auto first = static_cast<size_t>(from * kRate);
    const auto last = std::min(static_cast<size_t>(to * kRate), s.l.size());
    double start = -1.0, end = -1.0;
    int32_t crossings = 0;
    for (size_t i = first + 1; i < last; ++i) {
        if (s.l[i - 1] < 0.0f && s.l[i] >= 0.0f) {
            const double at = static_cast<double>(i - 1) + s.l[i - 1] / (s.l[i - 1] - s.l[i]);
            if (start < 0.0) {
                start = at;
            } else {
                end = at;
                ++crossings;
            }
        }
    }
    return crossings > 0 ? kRate * crossings / (end - start) : 0.0;
}

/** A plain sine, for measuring pitch without harmonics crossing zero. */
const std::vector<std::pair<P, float>> kPure = {{P::SynthWave1, 3.0f}, {P::SynthOsc2Mix, 0.0f}, {P::SynthCutoff, 16000.0f}};

std::vector<std::pair<P, float>> pure(std::vector<std::pair<P, float>> extra) {
    auto all = kPure;
    all.insert(all.end(), extra.begin(), extra.end());
    return all;
}

double held(std::vector<std::pair<P, float>> overrides, double seconds = 0.6) {
    Rig rig(std::move(overrides));
    rig.synth().noteOn(kC4, 0.8f);
    rig.run(seconds);
    return rig.out.energy(static_cast<size_t>(0.1 * kRate));
}

}  // namespace

TEST_CASE("synth: filter types shape the spectrum as named") {
    auto share = [](std::vector<std::pair<P, float>> o, double hz) {
        o.emplace_back(P::SynthFilterEnv, 0.0f);
        o.emplace_back(P::SynthCutoff, 1000.0f);
        o.emplace_back(P::SynthKeyTrack, 0.0f);
        o.emplace_back(P::SynthVelocity, 0.0f);
        Rig rig(std::move(o));
        rig.synth().noteOn(kC4, 0.8f);
        rig.run(0.6);
        return tone(rig.out, 0.2, 0.6, hz);
    };
    const double harmonic = 8.0 * kC4Hz;  // about 2.1 kHz, an octave above the cutoff
    const double two = share({{P::SynthFilterType, 0.0f}}, harmonic);
    const double four = share({{P::SynthFilterType, 1.0f}}, harmonic);
    CHECK(four < 0.5 * two);
    // High-pass keeps that harmonic and drops the fundamental, and low-pass does the reverse.
    CHECK(share({{P::SynthFilterType, 3.0f}}, kC4Hz) < 0.2 * share({{P::SynthFilterType, 0.0f}}, kC4Hz));
    CHECK(share({{P::SynthFilterType, 3.0f}}, harmonic) > 2.0 * two);
    // A notch at the cutoff removes what sits on it.
    auto atCutoff = [&](float type) {
        Rig rig({{P::SynthFilterType, type}, {P::SynthFilterEnv, 0.0f}, {P::SynthCutoff, static_cast<float>(4.0 * kC4Hz)},
                 {P::SynthKeyTrack, 0.0f}, {P::SynthVelocity, 0.0f}, {P::SynthResonance, 0.0f}});
        rig.synth().noteOn(kC4, 0.8f);
        rig.run(0.6);
        return tone(rig.out, 0.2, 0.6, 4.0 * kC4Hz);
    };
    CHECK(atCutoff(4.0f) < 0.1 * atCutoff(3.0f));
}

TEST_CASE("synth: the filter envelope keeps its own time, not the amplifier's") {
    // Brightness: the eighth harmonic (an octave and more above the cutoff) over the fundamental,
    // which leaves the amplifier's level out of it.
    auto brightness = [](std::vector<std::pair<P, float>> o, double from, double to) {
        o.insert(o.end(), {{P::SynthCutoff, 300.0f}, {P::SynthKeyTrack, 0.0f}, {P::SynthVelocity, 0.0f},
                           {P::SynthFilterEnv, 0.7f}, {P::SynthSustain, 1.0f}});
        Rig rig(std::move(o));
        rig.synth().noteOn(kC4, 0.8f);
        rig.run(to + 0.05);
        return tone(rig.out, from, to, 8.0 * kC4Hz) / tone(rig.out, from, to, kC4Hz);
    };
    // A slow sweep under a quick amplifier keeps opening long after the amplifier is at full level.
    // It once stopped where the amplifier's attack did, so every filter attack past it sounded alike.
    const std::vector<std::pair<P, float>> sweep = {{P::SynthAttack, 0.005f}, {P::SynthFilterAttack, 2.0f},
                                                    {P::SynthFilterDecay, 10.0f}, {P::SynthFilterSustain, 0.0f}};
    CHECK(brightness(sweep, 1.7, 2.0) > 10.0 * brightness(sweep, 0.2, 0.5));
    auto quicker = sweep;
    quicker[1].second = 0.2f;
    CHECK(brightness(quicker, 0.3, 0.6) > 10.0 * brightness(sweep, 0.3, 0.6));
    // A quick filter blip under a slow amplifier is over before the amplifier peaks. It was once held
    // fully open until the amplifier's attack ended.
    const std::vector<std::pair<P, float>> blip = {{P::SynthAttack, 1.2f}, {P::SynthFilterAttack, 0.01f},
                                                   {P::SynthFilterDecay, 0.15f}, {P::SynthFilterSustain, 0.0f}};
    CHECK(brightness(blip, 0.8, 1.1) < 0.1 * brightness(quicker, 0.3, 0.6));  // held open, it would match
}

TEST_CASE("synth: a pulse wave stays centred at any width") {
    Rig rig({{P::SynthWave1, 1.0f}, {P::SynthOsc2Mix, 0.0f}, {P::SynthPulseWidth, 0.1f}, {P::SynthCutoff, 16000.0f}});
    rig.synth().noteOn(kC4, 0.8f);
    rig.run(0.6);
    double sum = 0.0, level = 0.0;
    const size_t cycles = static_cast<size_t>(0.4 * kRate);
    for (size_t i = static_cast<size_t>(0.1 * kRate); i < static_cast<size_t>(0.1 * kRate) + cycles; ++i) {
        sum += rig.out.l[i];
        level += std::abs(rig.out.l[i]);
    }
    CHECK(std::abs(sum) < 0.02 * level);
}

TEST_CASE("synth: sync locks the note to Osc 2") {
    // Osc 1 alone sits a fifth above. Synced, the fundamental is Osc 2's whatever Osc 1 does.
    auto fundamental = [](float sync) {
        Rig rig({{P::SynthOsc2Semitones, -7.0f}, {P::SynthDetune, 0.0f}, {P::SynthOsc2Mix, 0.0f}, {P::SynthSync, sync},
                 {P::SynthCutoff, 16000.0f}});
        rig.synth().noteOn(kC4, 0.8f);
        rig.run(0.6);
        return tone(rig.out, 0.2, 0.6, kC4Hz * std::pow(2.0, -7.0 / 12.0));
    };
    CHECK(fundamental(1.0f) > 100.0 * fundamental(0.0f));
}

TEST_CASE("synth: sync stays band-limited at high pitch") {
    // Energy between the harmonics of the note is aliasing: it should be far below the harmonics.
    Rig rig({{P::SynthOsc2Semitones, -5.0f}, {P::SynthDetune, 0.0f}, {P::SynthOsc2Mix, 0.0f}, {P::SynthSync, 1.0f},
             {P::SynthCutoff, 18000.0f}, {P::SynthFilterEnv, 0.0f}, {P::SynthKeyTrack, 0.0f}, {P::SynthVelocity, 0.0f}});
    const int32_t c7 = 75;
    rig.synth().noteOn(c7, 0.8f);
    rig.run(0.6);
    const double f = 2093.0 * std::pow(2.0, -5.0 / 12.0);
    const double harmonics = tone(rig.out, 0.2, 0.6, f) + tone(rig.out, 0.2, 0.6, 2.0 * f);
    double between = 0.0;
    for (int32_t n = 1; n < 8; ++n) between = std::max(between, tone(rig.out, 0.2, 0.6, (n + 0.5) * f));
    CHECK(10.0 * std::log10(between / harmonics) < -40.0);
}

TEST_CASE("synth: Poly Mod reaches each destination") {
    Rig env(pure({{P::SynthPolyEnv, 0.25f}, {P::SynthFilterAttack, 0.001f}, {P::SynthFilterDecay, 30.0f}, {P::SynthFilterSustain, 1.0f}}));
    env.synth().noteOn(kC4, 0.8f);
    env.run(0.5);
    // A quarter of 48 semitones is an octave up, with the envelope fully open.
    CHECK_NEAR(pitch(env.out, 0.2, 0.5) / (2.0 * kC4Hz), 1.0, 0.03);

    // From Osc 2: sidebands appear around the note.
    Rig fm({{P::SynthWave1, 3.0f}, {P::SynthWave2, 3.0f}, {P::SynthOsc2Semitones, 7.0f}, {P::SynthDetune, 0.0f}, {P::SynthOsc2Mix, 0.0f},
            {P::SynthPolyOsc, 0.2f}, {P::SynthCutoff, 16000.0f}});
    fm.synth().noteOn(kC4, 0.8f);
    fm.run(0.6);
    const double modulator = kC4Hz * std::pow(2.0, 7.0 / 12.0);
    CHECK(tone(fm.out, 0.2, 0.6, kC4Hz + modulator) > 0.01 * tone(fm.out, 0.2, 0.6, kC4Hz));

    // To the filter, at audio rate: the sound changes and stays finite.
    const double swept = held({{P::SynthPolyDest, 2.0f}, {P::SynthPolyOsc, 0.8f}, {P::SynthCutoff, 500.0f}, {P::SynthWave2, 3.0f}});
    const double still = held({{P::SynthCutoff, 500.0f}, {P::SynthWave2, 3.0f}});
    CHECK(std::isfinite(swept));
    CHECK(std::abs(10.0 * std::log10(swept / still)) > 0.5);
}

TEST_CASE("synth: glide travels from the last note") {
    Rig rig(pure({{P::SynthGlide, 0.4f}}));
    rig.synth().noteOn(kC4, 0.8f);
    rig.run(0.3);
    rig.synth().noteOff(kC4);
    rig.run(0.1);
    const int32_t c5 = kC4 + 12;
    rig.synth().noteOn(c5, 0.8f);
    rig.run(1.5);
    const double early = pitch(rig.out, 0.42, 0.47);
    const double late = pitch(rig.out, 1.7, 1.9);
    CHECK(early < 1.5 * kC4Hz);
    CHECK_NEAR(late / (2.0 * kC4Hz), 1.0, 0.01);
}

TEST_CASE("synth: mono plays one voice and returns to the last key held") {
    Rig rig(pure({{P::SynthVoiceMode, 1.0f}}));
    const int32_t g4 = kC4 + 7;
    rig.synth().noteOn(kC4, 0.8f);
    rig.run(0.2);
    rig.synth().noteOn(g4, 0.8f);
    rig.run(0.3);
    CHECK(rig.synth().activeVoices() == 1);
    CHECK_NEAR(pitch(rig.out, 0.3, 0.5) / (kC4Hz * std::pow(2.0, 7.0 / 12.0)), 1.0, 0.01);
    rig.synth().noteOff(g4);
    rig.run(0.3);
    CHECK(rig.synth().activeVoices() == 1);
    CHECK_NEAR(pitch(rig.out, 0.6, 0.8) / kC4Hz, 1.0, 0.01);
    rig.synth().noteOff(kC4);
    rig.run(1.5);
    CHECK(rig.synth().activeVoices() == 0);
}

TEST_CASE("synth: legato restarts only after a gap") {
    auto attackEnergy = [](float mode) {
        Rig rig({{P::SynthVoiceMode, mode}, {P::SynthAttack, 0.05f}, {P::SynthDecay, 0.1f}, {P::SynthSustain, 0.3f}});
        rig.synth().noteOn(kC4, 0.8f);
        rig.run(0.5);
        rig.synth().noteOn(kC4 + 2, 0.8f);  // first still held
        rig.run(0.2);
        const auto start = static_cast<size_t>(0.5 * kRate);
        return rig.out.energy(start, start + static_cast<size_t>(0.1 * kRate));
    };
    CHECK(attackEnergy(1.0f) > 2.0 * attackEnergy(2.0f));
}

TEST_CASE("synth: leaving poly with notes held cannot strand them") {
    Rig rig({});
    rig.synth().noteOn(kC4, 0.8f);
    rig.synth().noteOn(kC4 + 4, 0.8f);
    rig.run(0.1);
    rig.store().set(P::SynthVoiceMode, 1.0f);
    rig.synth().noteOff(kC4);
    rig.synth().noteOff(kC4 + 4);
    rig.run(2.0);
    CHECK(rig.synth().activeVoices() == 0);
}

TEST_CASE("synth: the pedal holds a mono note") {
    Rig rig({{P::SynthVoiceMode, 1.0f}});
    rig.synth().setPedal(hk::Pedal::Sustain, 1.0f);
    rig.synth().noteOn(kC4, 0.8f);
    rig.run(0.1);
    rig.synth().noteOff(kC4);
    rig.run(1.0);
    CHECK(rig.synth().activeVoices() == 1);
    rig.synth().setPedal(hk::Pedal::Sustain, 0.0f);
    rig.run(2.0);
    CHECK(rig.synth().activeVoices() == 0);
}

TEST_CASE("synth: Vintage separates the keys and is off by default") {
    auto ratio = [](float vintage) {
        Rig a(pure({{P::SynthVintage, vintage}}));
        a.synth().noteOn(kC4, 0.8f);
        a.run(0.5);
        return pitch(a.out, 0.1, 0.5) / kC4Hz;
    };
    CHECK_NEAR(ratio(0.0f), 1.0, 0.0005);
    const double cents = 1200.0 * std::log2(ratio(1.0f));
    CHECK(std::abs(cents) > 0.2);
    CHECK(std::abs(cents) < 15.0);
}

TEST_CASE("synth: delayed LFO arrives after the attack") {
    auto swing = [](double from, double to) {
        Rig rig(pure({{P::SynthVibrato, 1.0f}, {P::SynthLfoRate, 6.0f}, {P::SynthLfoDelay, 1.0f}}));
        rig.synth().noteOn(kC4, 0.8f);
        rig.run(1.6);
        double low = 1e9, high = 0.0;
        for (double t = from; t + 0.04 < to; t += 0.02) {
            const double p = pitch(rig.out, t, t + 0.04);
            low = std::min(low, p);
            high = std::max(high, p);
        }
        return high / low;
    };
    CHECK(swing(0.05, 0.2) < 1.02);
    CHECK(swing(1.1, 1.5) > 1.03);
}

TEST_CASE("synth: Pan Spread places notes apart, and leaves them centred at zero") {
    auto balance = [](float spread) {
        Rig rig({{P::SynthPanSpread, spread}});
        rig.synth().noteOn(kC4, 0.8f);  // the first slot is hard left
        rig.run(0.3);
        double l = 0.0, r = 0.0;
        for (size_t i = 0; i < rig.out.l.size(); ++i) {
            l += rig.out.l[i] * rig.out.l[i];
            r += rig.out.r[i] * rig.out.r[i];
        }
        return r / l;
    };
    CHECK_NEAR(balance(0.0f), 1.0, 1e-6);
    CHECK(balance(1.0f) < 0.01);
}

TEST_CASE("synth: extreme settings stay finite and bounded") {
    const std::vector<std::vector<std::pair<P, float>>> corners = {
        {{P::SynthSync, 1.0f}, {P::SynthPolyEnv, 1.0f}, {P::SynthPolyOsc, 1.0f}, {P::SynthFilterSustain, 1.0f}, {P::SynthResonance, 1.0f}},
        {{P::SynthPolyDest, 2.0f}, {P::SynthPolyOsc, 1.0f}, {P::SynthPolyEnv, 1.0f}, {P::SynthResonance, 1.0f}, {P::SynthCutoff, 15000.0f}, {P::SynthFilterType, 1.0f}},
        {{P::SynthPolyDest, 1.0f}, {P::SynthPolyOsc, 1.0f}, {P::SynthWave1, 1.0f}, {P::SynthPulseWidth, 0.95f}, {P::SynthLfoPulse, 1.0f}},
        {{P::SynthDrive, 1.0f}, {P::SynthFilterType, 2.0f}, {P::SynthResonance, 1.0f}, {P::SynthUnison, 5.0f}, {P::SynthVintage, 1.0f}, {P::SynthGlide, 2.0f}},
    };
    for (const auto& corner : corners) {
        Rig rig(corner);
        for (const int32_t key : {0, 39, 87}) rig.synth().noteOn(key, 1.0f);
        rig.run(1.0);
        float peak = 0.0f;
        bool finite = true;
        for (size_t i = 0; i < rig.out.l.size(); ++i) {
            finite = finite && std::isfinite(rig.out.l[i]) && std::isfinite(rig.out.r[i]);
            peak = std::max({peak, std::abs(rig.out.l[i]), std::abs(rig.out.r[i])});
        }
        CHECK(finite);
        CHECK(peak < 8.0f);
    }
}
