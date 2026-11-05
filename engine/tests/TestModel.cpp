/**
 * @file TestModel.cpp
 * @brief Tests for the physical model: scale design, unison eigen-solver, hammer, key models.
 */
#include <cmath>

#include "TestFramework.h"
#include "dsp/MathUtil.h"
#include "model/Hammer.h"
#include "model/KeyDesign.h"
#include "model/KeyModel.h"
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
    for (int idx : {12, 39, 75}) {
        hk::KeyDesign key = hk::designKey(idx, p);
        key.hammer.stiffness = sim.fitStiffness(key);
        hk::HammerStrike ref;
        ref.speed = 2.0;
        ref.struckStrings = key.stringCount;
        hk::ForcePulse pulse;
        sim.simulate(key, ref, pulse);
        CHECK_NEAR(pulse.contactMs, key.hammer.contactTimeMs, 0.05 * key.hammer.contactTimeMs + 0.01);
        CHECK(pulse.length > 0);

        hk::ForcePulse soft, loud;
        hk::HammerStrike s = ref, l = ref;
        s.speed = 0.5;
        l.speed = 5.0;
        sim.simulate(key, s, soft);
        sim.simulate(key, l, loud);
        CHECK(loud.peakForceN > soft.peakForceN * 4.0);
        CHECK(loud.contactMs < soft.contactMs);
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
