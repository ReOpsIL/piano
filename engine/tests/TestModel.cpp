/**
 * @file TestModel.cpp
 * @brief Tests for the physical model: scale design, unison eigen-solver, hammer, key models.
 */
#include <algorithm>
#include <cmath>

#include "TestFramework.h"
#include "dsp/MathUtil.h"
#include "model/Hammer.h"
#include "model/KeyDesign.h"
#include "model/KeyModel.h"
#include "model/Temperament.h"
#include "model/UnisonSolver.h"

TEST_CASE("key design: tuning, scaling and string counts") {
    hk::DesignParams p;
    p.stretch = 0.0;
    const hk::KeyDesign a4 = hk::designKey(48, p);  // A4
    CHECK_NEAR(a4.targetHz, 440.0, 1e-9);
    CHECK_NEAR(a4.f0 * std::sqrt(1.0 + a4.inharmonicity), 440.0, 1e-9);
    CHECK(hk::designKey(0, p).stringCount == 1);
    CHECK(hk::designKey(15, p).stringCount == 2);
    CHECK(hk::designKey(40, p).stringCount == 3);
    CHECK(hk::designKey(87, p).inharmonicity > hk::designKey(39, p).inharmonicity);
    CHECK(hk::designKey(0, p).lengthM > hk::designKey(87, p).lengthM);
    CHECK(!hk::designKey(87, p).hasDamper);
    CHECK(hk::designKey(39, p).hasDamper);
}

TEST_CASE("unison solver: eigenpairs satisfy A v = lambda v") {
    using hk::cplx;
    for (int S = 1; S <= 3; ++S) {
        for (double detune : {0.0, 0.3, 2.0}) {
            std::array<cplx, 3> d{};
            for (int s = 0; s < S; ++s) d[s] = cplx(-0.3, 1644.0 + detune * (s - 1));
            const cplx kappa(-0.6, -0.15);
            const hk::UnisonModes m = hk::solveUnison(S, d, kappa);
            CHECK(m.count == S);
            for (int k = 0; k < S; ++k) {
                cplx sum = 0.0;
                for (int s = 0; s < S; ++s) sum += m.vec[k][s];
                double residual = 0.0;
                for (int s = 0; s < S; ++s) {
                    // (A v)_s = d_s v_s + kappa * sum(v); compare with lambda v_s (d nudged by <1e-4).
                    const cplx av = d[s] * m.vec[k][s] + kappa * sum;
                    residual = std::max(residual, std::abs(av - m.lambda[k] * m.vec[k][s]));
                }
                CHECK(residual < 1e-3);
            }
        }
    }
}

TEST_CASE("unison: in-phase mode decays faster (prompt sound / aftersound)") {
    using hk::cplx;
    std::array<cplx, 3> d{cplx(-0.3, 1644.0), cplx(-0.3, 1644.001), cplx(-0.3, 1643.999)};
    const hk::UnisonModes m = hk::solveUnison(3, d, cplx(-0.5, 0.0));
    double fastest = 0.0, slowest = 1e9;
    for (int k = 0; k < 3; ++k) {
        fastest = std::max(fastest, -m.lambda[k].real());
        slowest = std::min(slowest, -m.lambda[k].real());
    }
    CHECK_NEAR(fastest, 0.3 + 3 * 0.5, 1e-2);  // in-phase: intrinsic + S * bridge loss
    CHECK_NEAR(slowest, 0.3, 1e-2);            // out-of-phase: intrinsic only
}

TEST_CASE("hammer: stiffness fit hits target contact time; louder is shorter and stronger") {
    hk::HammerSimulator sim(48000.0);
    hk::DesignParams p;
    // (Keys whose agraffe reflection returns before the target time cannot reach it on the first
    // contact; those rely on the neighbour smoothing tested below.)
    for (int idx : {39, 60, 75}) {
        hk::KeyDesign key = hk::designKey(idx, p);
        key.hammer.stiffness = sim.fitStiffness(key);
        hk::HammerStrike ref;
        ref.speed = 2.0;
        ref.struckStrings = key.stringCount;
        hk::ForcePulse pulse;
        sim.simulate(key, ref, pulse);
        CHECK_NEAR(pulse.firstContactMs, key.hammer.contactTimeMs, 0.05 * key.hammer.contactTimeMs + 0.01);
        CHECK(pulse.contactMs >= pulse.firstContactMs);
        CHECK(pulse.length > 0);

        hk::ForcePulse soft, loud;
        hk::HammerStrike s = ref, l = ref;
        s.speed = 0.5;
        l.speed = 5.0;
        sim.simulate(key, s, soft);
        sim.simulate(key, l, loud);
        CHECK(loud.peakForceN > soft.peakForceN * 4.0);
        CHECK(loud.firstContactMs < soft.firstContactMs);
    }
}

TEST_CASE("key model: first partial pole sits at the tuned frequency") {
    hk::HammerSimulator sim(48000.0);
    hk::DesignParams p;
    hk::StringParams sp;
    sp.unisonDetuneCents = 0.0;
    hk::KeyModel model;
    hk::buildKeyModel(model, 39, p, sp, 48000.0, sim);  // C4
    CHECK(model.strings.count > 10);
    CHECK(model.strings.count <= hk::kMaxModesPerKey);
    // The lowest-frequency pole should be within a few cents of the target pitch.
    double lowest = 1e9;
    for (int i = 0; i < model.strings.count; ++i) {
        const double angle = std::atan2(model.strings.ai[i], model.strings.ar[i]);
        lowest = std::min(lowest, angle * 48000.0 / hk::kTwoPi);
    }
    const double cents = 1200.0 * std::log2(lowest / model.design.targetHz);
    CHECK(std::abs(cents) < 3.0);
    CHECK(model.promptT60 < model.aftersoundT60);
    // Every pole must be stable.
    for (int i = 0; i < model.strings.count; ++i) {
        CHECK(std::hypot(model.strings.ar[i], model.strings.ai[i]) < 1.0f);
    }
}

TEST_CASE("hammer set: felt varies smoothly from key to key (no runaway fits)") {
    // Regression: a non-monotonic fit once gave single keys a ~1e7x harder felt (peak forces of
    // hundreds of newtons next to 16 N), which made those notes metallic and plinky.
    hk::HammerSimulator sim(48000.0);
    const auto felts = hk::fitHammerSet({}, sim);
    double previous = 0.0;
    int32_t previousStrings = 0;
    for (int i = 0; i < 88; ++i) {
        hk::KeyDesign key = hk::designKey(i, {});
        key.hammer.stiffness = felts[static_cast<size_t>(i)];
        hk::HammerStrike mf;
        mf.speed = 1.93;
        mf.struckStrings = key.stringCount;
        hk::ForcePulse pulse;
        sim.simulate(key, mf, pulse);
        CHECK(pulse.peakForceN > 5.0 && pulse.peakForceN < 80.0);
        // Under 1.4x between neighbours. Where the string count changes the hammer meets more
        // strings at once, and impedance predicts a real step of about sqrt(2).
        const double limit = key.stringCount == previousStrings ? 0.5 : 0.65;
        if (i > 0) CHECK(std::abs(std::log2(pulse.peakForceN / previous)) < limit);
        previous = pulse.peakForceN;
        previousStrings = key.stringCount;
    }
}

// ---- Temperaments ---------------------------------------------------------------------------

TEST_CASE("temperament: equal is zero and A never moves") {
    for (int midi = 21; midi <= 108; ++midi) CHECK_NEAR(hk::temperamentCents(0, 0, midi), 0.0, 1e-12);
    for (int t = 0; t < hk::kNumTemperaments; ++t) {
        CHECK_NEAR(hk::temperamentCents(t, 0, 69), 0.0, 1e-12);
        CHECK_NEAR(hk::temperamentCents(t, 5, 69), 0.0, 1e-12);
    }
}

TEST_CASE("temperament: intervals have their historical sizes") {
    const auto interval = [](int t, int low, int high) {
        return 100.0 * (high - low) + hk::temperamentCents(t, 0, high) - hk::temperamentCents(t, 0, low);
    };
    constexpr int kPythagorean = 1, kMeantone = 2, kWerckmeister = 3, kKirnberger = 4, kJust = 6;
    CHECK_NEAR(interval(kPythagorean, 60, 67), 702.0, 0.1);   // pure fifth
    CHECK_NEAR(interval(kMeantone, 60, 64), 386.3, 0.1);      // pure major third
    CHECK_NEAR(interval(kMeantone, 60, 67), 696.6, 0.1);      // narrow fifth
    CHECK_NEAR(interval(kWerckmeister, 60, 67), 696.1, 0.1);  // quarter-comma fifth
    CHECK_NEAR(interval(kKirnberger, 60, 64), 386.3, 0.1);    // pure C-E
    CHECK_NEAR(interval(kJust, 60, 64), 386.3, 0.1);
    CHECK_NEAR(interval(kJust, 60, 67), 702.0, 0.1);
}

TEST_CASE("temperament: the wolf fifth lands where meantone puts it") {
    const auto fifth = [](int key, int low) {
        return 700.0 + hk::temperamentCents(2, key, low + 7) - hk::temperamentCents(2, key, low);
    };
    CHECK_NEAR(fifth(0, 68), 737.6, 1.5);  // G#-Eb howls when tuned on C
    CHECK_NEAR(fifth(2, 70), 737.6, 1.5);  // and moves up with the key
}

TEST_CASE("key design: string layout follows the design parameters") {
    hk::DesignParams grand;
    CHECK(hk::designKey(0, grand).stringCount == 1);
    CHECK(hk::designKey(30, grand).stringCount == 3);
    hk::DesignParams oneRegister;
    oneRegister.singleStringsTop = 108;
    for (int k : {0, 30, 87}) CHECK(hk::designKey(k, oneRegister).stringCount == 1);
}

// ---- Bass hammers -----------------------------------------------------------------------------

TEST_CASE("hammers: bass felt follows a gentle trend, with no cliff between neighbours") {
    // The per-key fit once made the felt 28x softer over one octave, which left the bass with no
    // clang: it sounded like a wound guitar string.
    hk::HammerSimulator simulator(48000.0);
    const hk::DesignParams design;
    const std::array<double, 88> felts = hk::fitHammerSet(design, simulator);
    constexpr double kCompression = 4e-4;  // m
    const auto force = [&](int midi) {
        const hk::KeyDesign key = hk::designKey(midi - 21, design);
        return felts[static_cast<size_t>(midi - 21)] * std::pow(kCompression, key.hammer.exponent);
    };
    for (int midi = 21; midi < 45; ++midi) CHECK(force(midi + 1) / force(midi) < 1.2);
    CHECK(force(45) / force(21) < 2.5);
}

TEST_CASE("hammer: the force is smooth at fortissimo in the treble") {
    // The felt's damping depends on the string's velocity, which depends on the force. Solved a
    // step late, that loop is unstable once the force is large against the string's impedance:
    // from C5 up at full velocity the force flipped between zero and several times its value on
    // alternate steps of the simulation. A smooth pulse has almost the same peak before and after
    // averaging down to the audio rate (a contact lasts hundreds of steps). A flipping one loses
    // half of it.
    hk::HammerSimulator sim(48000.0);
    hk::DesignParams p;
    for (int idx = 39; idx < 88; idx += 4) {
        hk::KeyDesign key = hk::designKey(idx, p);
        key.hammer.stiffness = sim.fitStiffness(key);
        hk::HammerStrike played;
        played.speed = hk::calib::kHammerSpeedMax;
        played.struckStrings = key.stringCount;
        hk::HammerStrike hard = played;  // Hardness 1, Mass 2, Hardening 1
        hard.stiffnessScale = 6.3;
        hard.massScale = 2.0;
        hard.exponentOffset = 0.4;
        for (const hk::HammerStrike& strike : {played, hard}) {
            hk::ForcePulse pulse;
            sim.simulate(key, strike, pulse);
            const float heard = *std::max_element(pulse.force.begin(), pulse.force.begin() + pulse.length);
            CHECK(pulse.length > 0);
            CHECK(pulse.peakForceN < 1.15 * static_cast<double>(heard));
        }
    }
}
