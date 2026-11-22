/**
 * @file TestVoicing.cpp
 * @brief Per-key voicing: neutral changes nothing, each quantity is heard on its key, it stays on
 *        that key, it moves the physics the right way, and it travels with the parameters.
 */
#include <array>
#include <cmath>
#include <cstring>
#include <vector>

#include "TestFramework.h"
#include "core/Engine.h"
#include "core/Parameters.h"
#include "core/Presets.h"
#include "hk_engine.h"
#include "model/Hammer.h"
#include "model/KeyModel.h"
#include "model/KeyVoicing.h"

namespace {

constexpr double kFs = 48000.0;

/** A voicing with `amount` of one quantity on one key (0 = A0) and nothing else. */
hk::KeyVoicing single(hk::VoicingId id, int32_t key, float amount) {
    hk::KeyVoicing v;
    v.amount[static_cast<size_t>(id)][static_cast<size_t>(key)] = amount;
    return v;
}

bool sameBuffer(const hk::AlignedBuffer& a, const hk::AlignedBuffer& b) {
    return a.size() == b.size() && std::memcmp(a.data(), b.data(), a.size() * sizeof(float)) == 0;
}

/** True when two key models would sound the same, coefficient for coefficient. */
bool sameModel(const hk::KeyModel& a, const hk::KeyModel& b) {
    const hk::KeyDesign& x = a.design;
    const hk::KeyDesign& y = b.design;
    return x.targetHz == y.targetHz && x.inharmonicity == y.inharmonicity && x.strikeRatio == y.strikeRatio &&
           x.hammer.stiffness == y.hammer.stiffness && x.hammer.stiffnessTrim == y.hammer.stiffnessTrim &&
           x.hammer.exponentTrim == y.hammer.exponentTrim && x.hammer.massTrim == y.hammer.massTrim &&
           a.outputGain == b.outputGain && a.phantomWeight == b.phantomWeight && a.strings.count == b.strings.count &&
           sameBuffer(a.strings.ar, b.strings.ar) && sameBuffer(a.strings.ai, b.strings.ai) &&
           sameBuffer(a.strings.cr, b.strings.cr) && sameBuffer(a.strings.ci, b.strings.ci) &&
           sameBuffer(a.cLastR, b.cLastR) && sameBuffer(a.damperRate, b.damperRate) &&
           sameBuffer(a.driveR, b.driveR) && sameBuffer(a.sympathetic.ar, b.sympathetic.ar) &&
           sameBuffer(a.sympatheticDamperRate, b.sympatheticDamperRate);
}

hk::KeyModel build(int32_t key, const hk::KeyVoicing* voicing, hk::HammerSimulator& sim) {
    hk::DesignParams design;
    design.voicing = voicing;
    hk::KeyModel m;
    hk::buildKeyModel(m, key, design, hk::StringParams{}, kFs, sim, 1e9);
    return m;
}

/** Renders middle C: held for two seconds, then released, three seconds in all (stereo interleaved). */
std::vector<float> renderC4(const hk::KeyVoicing* voicing) {
    hk::Engine engine(kFs, hk::kBlockSize);
    if (voicing != nullptr) {
        for (int32_t q = 0; q < hk::kVoicingCount; ++q) {
            engine.params().setVoicing(static_cast<hk::VoicingId>(q), voicing->amount[static_cast<size_t>(q)].data(),
                                       hk::kVoicingKeys);
        }
    }
    engine.rebuildNow();
    const auto total = static_cast<size_t>(3.0 * kFs);
    std::vector<float> l(total), r(total), out;
    for (size_t pos = 0; pos < total; pos += hk::kBlockSize) {
        if (pos == static_cast<size_t>(0.2 * kFs) / hk::kBlockSize * hk::kBlockSize) engine.noteOn(60, 0.7f);
        if (pos == static_cast<size_t>(2.2 * kFs) / hk::kBlockSize * hk::kBlockSize) engine.noteOff(60);
        engine.render(l.data() + pos, r.data() + pos, hk::kBlockSize);
    }
    out.reserve(2 * total);
    for (size_t i = 0; i < total; ++i) {
        out.push_back(l[i]);
        out.push_back(r[i]);
    }
    return out;
}

double energy(const std::vector<float>& a) {
    double e = 1e-30;
    for (const float s : a) e += static_cast<double>(s) * s;
    return e;
}

double differenceDb(const std::vector<float>& a, const std::vector<float>& b) {
    double num = 0.0;
    for (size_t i = 0; i < a.size(); ++i) num += (static_cast<double>(a[i]) - b[i]) * (static_cast<double>(a[i]) - b[i]);
    return 10.0 * std::log10(num / energy(b) + 1e-30);
}

}  // namespace

TEST_CASE("voicing: amounts map to the table's values, exactly neutral at zero") {
    for (int32_t q = 0; q < hk::kVoicingCount; ++q) {
        const auto id = static_cast<hk::VoicingId>(q);
        const hk::VoicingSpec& s = hk::voicingTable()[static_cast<size_t>(q)];
        CHECK(hk::voicingValue(id, 0.0f) == static_cast<double>(s.neutral));
        CHECK_NEAR(hk::voicingValue(id, -1.0f), s.low, 1e-5 * (std::abs(s.low) + 1.0));
        CHECK_NEAR(hk::voicingValue(id, 1.0f), s.high, 1e-5 * (std::abs(s.high) + 1.0));
        CHECK(hk::voicingValue(id, 2.0f) == hk::voicingValue(id, 1.0f));  // clamped
        CHECK(hk::voicingValue(id, 0.5f) > s.neutral);
        CHECK(hk::voicingValue(id, -0.5f) < s.neutral);
        CHECK(s.low < s.neutral && s.neutral < s.high);
        if (s.log) CHECK(s.low > 0.0f);
    }
}

TEST_CASE("voicing: a neutral voicing builds exactly the unvoiced model") {
    hk::HammerSimulator sim(kFs);
    const hk::KeyVoicing neutral;
    CHECK(neutral.neutral());
    for (const int32_t key : {0, 20, 39, 70, 87}) {
        CHECK(sameModel(build(key, nullptr, sim), build(key, &neutral, sim)));
    }
}

TEST_CASE("voicing: every quantity changes its key's model and no other key's") {
    hk::HammerSimulator sim(kFs);
    const hk::KeyModel voicedPlain = build(39, nullptr, sim);  // C4
    const hk::KeyModel farPlain = build(75, nullptr, sim);
    for (int32_t q = 0; q < hk::kVoicingCount; ++q) {
        const hk::KeyVoicing v = single(static_cast<hk::VoicingId>(q), 39, 1.0f);
        CHECK(!sameModel(build(39, &v, sim), voicedPlain));
        CHECK(sameModel(build(75, &v, sim), farPlain));
    }
}

TEST_CASE("voicing: every quantity is heard on the voiced note") {
    // The far end of each range must be clearly audible. The near end of a lopsided range (Felt
    // Wear, Unison Width: from a little to none) is a small step, so it only has to change the sound.
    const std::vector<float> plain = renderC4(nullptr);
    for (int32_t q = 0; q < hk::kVoicingCount; ++q) {
        const hk::VoicingSpec& s = hk::voicingTable()[static_cast<size_t>(q)];
        const double up = s.log ? std::log(s.high / s.neutral) : s.high - s.neutral;
        const double down = s.log ? std::log(s.neutral / s.low) : s.neutral - s.low;
        for (const float amount : {-1.0f, 1.0f}) {
            const bool far = (amount > 0.0f) == (up >= down);
            const hk::KeyVoicing v = single(static_cast<hk::VoicingId>(q), 39, amount);
            const double db = differenceDb(renderC4(&v), plain);
            const double needed = far ? -50.0 : -80.0;
            if (db < needed) std::printf("    %s at %+.0f: difference %.1f dB\n", s.id, static_cast<double>(amount), db);
            CHECK(db > needed);
        }
    }
}

TEST_CASE("voicing: physics move the right way") {
    hk::HammerSimulator sim(kFs);
    const hk::KeyModel plain = build(39, nullptr, sim);
    auto voiced = [&](hk::VoicingId id, float amount) {
        const hk::KeyVoicing v = single(id, 39, amount);
        return build(39, &v, sim);
    };
    // Tuning: +1 is +50 cents.
    CHECK_NEAR(voiced(hk::VoicingId::Tuning, 1.0f).design.targetHz / plain.design.targetHz, std::exp2(50.0 / 1200.0), 1e-9);
    // Level: +1 is +12 dB.
    CHECK_NEAR(20.0 * std::log10(voiced(hk::VoicingId::Level, 1.0f).outputGain / plain.outputGain), 12.0, 1e-3);
    // Stiffer strings, more sustain, more coupling (prompt sound dies sooner).
    CHECK(voiced(hk::VoicingId::Inharmonicity, 1.0f).design.inharmonicity > plain.design.inharmonicity * 3.9);
    CHECK(voiced(hk::VoicingId::Sustain, 1.0f).aftersoundT60 > plain.aftersoundT60 * 1.5);
    CHECK(voiced(hk::VoicingId::Coupling, 1.0f).promptT60 < plain.promptT60 * 0.7);
    // Harder felt: shorter contact at mezzo-forte.
    hk::KeyDesign hard = voiced(hk::VoicingId::Hardness, 1.0f).design;
    hk::KeyDesign soft = plain.design;
    hard.hammer.stiffness = soft.hammer.stiffness = sim.fitStiffness(plain.design);
    hk::HammerStrike strike;
    strike.struckStrings = 3;
    hk::ForcePulse a, b;
    sim.simulate(hard, strike, a);
    sim.simulate(soft, strike, b);
    CHECK(a.firstContactMs < b.firstContactMs);
}

TEST_CASE("voicing: the parameter store keeps, copies and clears it") {
    hk::ParameterStore a;
    std::array<float, hk::kVoicingKeys> amounts{};
    amounts[39] = 0.5f;
    amounts[40] = 3.0f;  // clamped to 1
    const uint32_t before = a.generation(hk::ParamScope::KeyModel);
    a.setVoicing(hk::VoicingId::Sustain, amounts.data(), hk::kVoicingKeys);
    CHECK(a.generation(hk::ParamScope::KeyModel) != before);
    CHECK(a.voicing(hk::VoicingId::Sustain, 39) == 0.5f);
    CHECK(a.voicing(hk::VoicingId::Sustain, 40) == 1.0f);
    CHECK(!a.voicingSnapshot().neutral());

    // Setting the same amounts again is not a change.
    const uint32_t same = a.generation(hk::ParamScope::KeyModel);
    a.setVoicing(hk::VoicingId::Sustain, amounts.data(), hk::kVoicingKeys);
    CHECK(a.generation(hk::ParamScope::KeyModel) == same);

    hk::ParameterStore b;
    b.copyChangedFrom(a);
    CHECK(b.voicing(hk::VoicingId::Sustain, 39) == 0.5f);
    const uint32_t copied = b.generation(hk::ParamScope::KeyModel);
    b.copyChangedFrom(a);  // nothing new: no rebuild
    CHECK(b.generation(hk::ParamScope::KeyModel) == copied);

    a.resetToDefaults();
    CHECK(a.voicingSnapshot().neutral());
    b.copyChangedFrom(a);
    CHECK(b.voicingSnapshot().neutral());

    // A factory preset is a whole patch: it clears the voicing.
    b.setVoicing(hk::VoicingId::Level, amounts.data(), hk::kVoicingKeys);
    CHECK(hk::applyPreset(b, 0));
    CHECK(b.voicingSnapshot().neutral());
}

TEST_CASE("voicing: the C API sets, reads and describes a part's keys") {
    hk_engine* engine = hk_engine_create(kFs, 256);
    CHECK(engine != nullptr);
    CHECK(hk_voicing_count() == hk::kVoicingCount);
    hk_voicing_info info{};
    CHECK(hk_voicing_get_info(7, &info));
    CHECK(std::strcmp(info.id, "tuning") == 0);
    CHECK(!hk_voicing_get_info(hk::kVoicingCount, &info));
    CHECK_NEAR(hk_voicing_value(7, 0.5f), 25.0f, 1e-4);

    hk_key_physics before{};
    CHECK(hk_engine_describe_key(engine, HK_PART_MAIN, 39, &before));
    CHECK(before.midi == 60);
    CHECK(before.string_count == 3);
    CHECK(before.prompt_t60 > 0.0f && before.aftersound_t60 > before.prompt_t60);
    CHECK(before.contact_ms > 0.5f && before.contact_ms < 5.0f);

    std::array<float, hk::kVoicingKeys> amounts{}, back{};
    amounts[39] = 0.2f;  // +10 cents
    hk_engine_set_part_voicing(engine, HK_PART_MAIN, 7, amounts.data(), hk::kVoicingKeys);
    CHECK(hk_engine_get_part_voicing(engine, HK_PART_MAIN, 7, back.data(), hk::kVoicingKeys) == hk::kVoicingKeys);
    CHECK(back[39] == 0.2f && back[38] == 0.0f);

    hk_key_physics after{};
    CHECK(hk_engine_describe_key(engine, HK_PART_MAIN, 39, &after));
    CHECK_NEAR(1200.0 * std::log2(after.frequency_hz / before.frequency_hz), 10.0, 0.01);
    hk_engine_destroy(engine);
}
