/**
 * @file BandChart.cpp
 * @brief Reads chord symbols and charts.
 */
#include "band/BandChart.h"

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

namespace hk {
namespace {

constexpr std::array<const char*, 12> kRootNames = {"C", "Db", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"};

/** Every spelling of a chord, as written after its root. */
constexpr std::array<std::pair<std::string_view, ChordKind>, 44> kSpellings = {{
    {"", ChordKind::Major},        {"maj", ChordKind::Major},      {"M", ChordKind::Major},
    {"add9", ChordKind::Major},    {"5", ChordKind::Major},        {"m", ChordKind::Minor},
    {"min", ChordKind::Minor},     {"-", ChordKind::Minor},        {"7", ChordKind::Dom7},
    {"maj7", ChordKind::Maj7},     {"M7", ChordKind::Maj7},        {"\xCE\x94", ChordKind::Maj7},
    {"\xCE\x94" "7", ChordKind::Maj7},
    {"m7", ChordKind::Min7},       {"min7", ChordKind::Min7},      {"-7", ChordKind::Min7},
    {"6", ChordKind::Maj6},        {"69", ChordKind::Maj6},        {"m6", ChordKind::Min6},
    {"-6", ChordKind::Min6},       {"m7b5", ChordKind::HalfDim},   {"min7b5", ChordKind::HalfDim},
    {"-7b5", ChordKind::HalfDim},  {"\xC3\xB8", ChordKind::HalfDim}, {"dim", ChordKind::Dim7},
    {"dim7", ChordKind::Dim7},     {"o", ChordKind::Dim7},         {"o7", ChordKind::Dim7},
    {"\xC2\xB0", ChordKind::Dim7}, {"sus", ChordKind::Sus4},       {"sus4", ChordKind::Sus4},
    {"7sus", ChordKind::Dom7Sus4}, {"7sus4", ChordKind::Dom7Sus4}, {"+", ChordKind::Aug},
    {"aug", ChordKind::Aug},       {"mM7", ChordKind::MinMaj7},    {"mmaj7", ChordKind::MinMaj7},
    {"9", ChordKind::Dom9},        {"13", ChordKind::Dom13},       {"7b9", ChordKind::Dom7b9},
    {"7#9", ChordKind::Dom7s9},    {"7alt", ChordKind::Dom7s9},    {"maj9", ChordKind::Maj9},
    {"m9", ChordKind::Min9},
}};

/** Reads a note name at the start of `text`. Returns the characters used, or 0. */
size_t readNote(std::string_view text, int32_t& pitchClass) {
    if (text.empty()) return 0;
    static constexpr std::array<int32_t, 7> kNatural = {9, 11, 0, 2, 4, 5, 7};  // A to G
    if (text[0] < 'A' || text[0] > 'G') return 0;
    pitchClass = kNatural[static_cast<size_t>(text[0] - 'A')];
    size_t used = 1;
    if (text.size() > 1 && text[1] == '#') {
        pitchClass = (pitchClass + 1) % 12;
        used = 2;
    } else if (text.size() > 1 && text[1] == 'b') {
        pitchClass = (pitchClass + 11) % 12;
        used = 2;
    }
    return used;
}

constexpr bool isSpace(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == ','; }

std::vector<std::string_view> splitBars(std::string_view text) {
    std::vector<std::string_view> bars;
    size_t start = 0;
    for (size_t i = 0; i <= text.size(); ++i) {
        if (i == text.size() || text[i] == '|') {
            bars.push_back(text.substr(start, i - start));
            start = i + 1;
        }
    }
    return bars;
}

std::vector<std::string_view> splitWords(std::string_view text) {
    std::vector<std::string_view> words;
    size_t i = 0;
    while (i < text.size()) {
        while (i < text.size() && isSpace(text[i])) ++i;
        const size_t start = i;
        while (i < text.size() && !isSpace(text[i])) ++i;
        if (i > start) words.push_back(text.substr(start, i - start));
    }
    return words;
}

bool addSlot(BandChart& chart, const BandChord& chord, const std::string& name, int32_t bar, float position) {
    if (chart.count >= BandChart::kMaxSlots) return false;
    BandChart::Slot& slot = chart.slots[static_cast<size_t>(chart.count++)];
    slot.chord = chord;
    slot.bar = bar;
    slot.position = position;
    slot.name.fill('\0');
    std::copy_n(name.begin(), std::min(name.size(), slot.name.size() - 1), slot.name.begin());
    return true;
}

/**
 * The fewest equal cells a bar can be printed in with every one of its chords starting on a cell.
 *
 * The chords are slots `first` to `first + words - 1`. A chart is read with a bar's words sharing
 * it evenly, so its chords sit at i/n for the n words it was written with, and n always fits; a
 * smaller count that fits prints the same bar shorter ("C . G ." as "C G"). It has to fit all of
 * them at once: taking each chord's own grid and the largest of those drops any chord the largest
 * does not divide, such as a half beside a third, and any on a grid that was not thought of.
 */
int32_t cellsOf(const BandChart& chart, int32_t first, int32_t words) noexcept {
    for (int32_t cells = 1; cells <= BandChart::kMaxSlots; ++cells) {
        bool fits = true;
        for (int32_t s = first; s < first + words && fits; ++s) {
            const float scaled = chart.slots[static_cast<size_t>(s)].position * static_cast<float>(cells);
            // Off a cell it misses by 1/n at least, and n is at most kMaxSlots: well clear of this.
            fits = std::abs(scaled - std::round(scaled)) < 1e-3f;
        }
        if (fits) return cells;
    }
    return 1;
}

}  // namespace

ChordTones chordTones(ChordKind kind) noexcept {
    switch (kind) {
        case ChordKind::Minor: case ChordKind::Min7: case ChordKind::Min9: return {3, 7, 10};
        case ChordKind::Min6: return {3, 7, 9};
        case ChordKind::MinMaj7: return {3, 7, 11};
        case ChordKind::HalfDim: return {3, 6, 10};
        case ChordKind::Dim7: return {3, 6, 9};
        case ChordKind::Maj7: case ChordKind::Maj9: case ChordKind::Major: return {4, 7, 11};
        case ChordKind::Maj6: return {4, 7, 9};
        case ChordKind::Sus4: case ChordKind::Dom7Sus4: return {5, 7, 10};
        case ChordKind::Aug: return {4, 8, 10};
        default: return {4, 7, 10};
    }
}

uint32_t chordScale(ChordKind kind) noexcept {
    const auto bits = [](std::initializer_list<int32_t> steps) {
        uint32_t mask = 0;
        for (const int32_t step : steps) mask |= 1u << step;
        return mask;
    };
    switch (kind) {
        case ChordKind::Minor: case ChordKind::Min7: case ChordKind::Min9: case ChordKind::Min6:
            return bits({0, 2, 3, 5, 7, 9, 10});  // Dorian
        case ChordKind::MinMaj7: return bits({0, 2, 3, 5, 7, 9, 11});
        case ChordKind::HalfDim: return bits({0, 1, 3, 5, 6, 8, 10});  // Locrian
        case ChordKind::Dim7: return bits({0, 2, 3, 5, 6, 8, 9, 11});
        case ChordKind::Major: case ChordKind::Maj7: case ChordKind::Maj9: case ChordKind::Maj6:
            return bits({0, 2, 4, 5, 7, 9, 11});  // Ionian
        case ChordKind::Dom7b9: case ChordKind::Dom7s9: return bits({0, 1, 3, 4, 6, 7, 9, 10});  // half-whole
        case ChordKind::Aug: return bits({0, 2, 4, 6, 8, 10});
        default: return bits({0, 2, 4, 5, 7, 9, 10});  // Mixolydian
    }
}

uint32_t rotateClasses(uint32_t steps, int32_t root) noexcept {
    const auto r = static_cast<uint32_t>(((root % 12) + 12) % 12);
    steps &= 0xFFFu;
    return ((steps << r) | (steps >> (12u - r))) & 0xFFFu;
}

uint32_t chordClasses(const BandChord& chord) noexcept {
    const auto bits = [](std::initializer_list<int32_t> steps) {
        uint32_t mask = 0;
        for (const int32_t step : steps) mask |= 1u << step;
        return mask;
    };
    uint32_t steps = 0;
    switch (chord.kind) {
        case ChordKind::Major: steps = bits({0, 4, 7}); break;
        case ChordKind::Minor: steps = bits({0, 3, 7}); break;
        case ChordKind::Dom7: steps = bits({0, 4, 7, 10}); break;
        case ChordKind::Maj7: steps = bits({0, 4, 7, 11}); break;
        case ChordKind::Min7: steps = bits({0, 3, 7, 10}); break;
        case ChordKind::Maj6: steps = bits({0, 4, 7, 9}); break;
        case ChordKind::Min6: steps = bits({0, 3, 7, 9}); break;
        case ChordKind::HalfDim: steps = bits({0, 3, 6, 10}); break;
        case ChordKind::Dim7: steps = bits({0, 3, 6, 9}); break;
        case ChordKind::Sus4: steps = bits({0, 5, 7}); break;
        case ChordKind::Dom7Sus4: steps = bits({0, 5, 7, 10}); break;
        case ChordKind::Aug: steps = bits({0, 4, 8}); break;
        case ChordKind::MinMaj7: steps = bits({0, 3, 7, 11}); break;
        case ChordKind::Dom9: steps = bits({0, 2, 4, 7, 10}); break;
        case ChordKind::Dom13: steps = bits({0, 2, 4, 7, 9, 10}); break;
        case ChordKind::Dom7b9: steps = bits({0, 1, 4, 7, 10}); break;
        case ChordKind::Dom7s9: steps = bits({0, 3, 4, 7, 10}); break;
        case ChordKind::Maj9: steps = bits({0, 2, 4, 7, 11}); break;
        case ChordKind::Min9: steps = bits({0, 2, 3, 7, 10}); break;
        case ChordKind::Count: break;
    }
    const auto bass = static_cast<uint32_t>(((chord.bass % 12) + 12) % 12);
    return rotateClasses(steps, chord.root) | (1u << bass);
}

ChordKind chordKindOf(uint32_t classes, int32_t root) noexcept {
    const auto has = [&](int32_t interval) { return ((classes >> ((root + interval) % 12)) & 1u) != 0; };
    if (has(4)) {
        if (has(10)) return has(2) ? ChordKind::Dom9 : has(9) ? ChordKind::Dom13 : ChordKind::Dom7;
        if (has(11)) return has(2) ? ChordKind::Maj9 : ChordKind::Maj7;
        if (has(9)) return ChordKind::Maj6;
        if (has(8) && !has(7)) return ChordKind::Aug;
        return ChordKind::Major;
    }
    if (has(3)) {
        if (has(6) && has(9) && !has(7)) return ChordKind::Dim7;
        if (has(6) && has(10)) return ChordKind::HalfDim;
        if (has(10)) return has(2) ? ChordKind::Min9 : ChordKind::Min7;
        if (has(11)) return ChordKind::MinMaj7;
        if (has(9)) return ChordKind::Min6;
        return ChordKind::Minor;
    }
    if (has(5)) return has(10) ? ChordKind::Dom7Sus4 : ChordKind::Sus4;
    if (has(10)) return ChordKind::Dom7;
    if (has(11)) return ChordKind::Maj7;
    return ChordKind::Major;
}

bool parseChord(std::string_view symbol, int32_t transpose, BandChord& chord, std::string* name) {
    int32_t root = 0;
    const size_t used = readNote(symbol, root);
    if (used == 0) return false;
    std::string_view suffix = symbol.substr(used);

    int32_t bass = root;
    bool slash = false;
    if (const size_t mark = suffix.rfind('/'); mark != std::string_view::npos) {
        const std::string_view note = suffix.substr(mark + 1);
        if (readNote(note, bass) != note.size() || note.empty()) return false;
        suffix = suffix.substr(0, mark);
        slash = true;
    }
    const auto* found = std::find_if(kSpellings.begin(), kSpellings.end(),
                                     [&](const auto& spelling) { return spelling.first == suffix; });
    if (found == kSpellings.end()) return false;

    const int32_t shift = ((transpose % 12) + 12) % 12;
    chord.root = (root + shift) % 12;
    chord.bass = (bass + shift) % 12;
    chord.kind = found->second;
    if (name != nullptr) {
        *name = kRootNames[static_cast<size_t>(chord.root)];
        name->append(suffix);
        if (slash) {
            name->push_back('/');
            name->append(kRootNames[static_cast<size_t>(chord.bass)]);
        }
    }
    return true;
}

bool parseChart(std::string_view text, int32_t transpose, BandChart& chart) {
    chart.count = 0;
    chart.bars = 0;
    std::vector<std::string_view> bars = splitBars(text);
    if (bars.size() == 1) {
        bars = splitWords(text);  // no bar lines: each chord takes a bar
    }

    std::vector<std::string_view> previous;
    bool heard = false;
    // Empty bars not yet counted. One between chords holds the chord before it. With nothing after
    // them they are only the bar line that closes the chart ("C | G |"), which is how a chart is
    // usually written and must not make the form a bar longer.
    int32_t empty = 0;
    for (const std::string_view bar : bars) {
        std::vector<std::string_view> words = splitWords(bar);
        if (words.empty()) {
            if (heard) ++empty;  // and nothing before the first bar line
            continue;
        }
        chart.bars += empty;
        empty = 0;
        if (words.size() == 1 && words[0] == "%") words = previous;
        const auto slots = static_cast<float>(words.size());
        for (size_t i = 0; i < words.size(); ++i) {
            if (words[i] == "." || words[i] == "/") continue;
            BandChord chord;
            std::string name;
            if (!parseChord(words[i], transpose, chord, &name)) return false;
            const float position = static_cast<float>(i) / slots;
            if (!addSlot(chart, chord, name, chart.bars, position)) return false;
            heard = true;
        }
        if (!words.empty()) previous = words;
        if (heard) ++chart.bars;
    }
    return chart.count > 0;
}

std::string chartText(const BandChart& chart) {
    std::string text;
    int32_t slot = 0;
    for (int32_t bar = 0; bar < chart.bars; ++bar) {
        if (bar > 0) text += " | ";
        bool first = true;
        int32_t words = 0;
        for (int32_t s = slot; s < chart.count && chart.slots[static_cast<size_t>(s)].bar == bar; ++s) ++words;
        // Slots a bar's chords do not start on come back as dots, so the timing survives.
        const int32_t cells = cellsOf(chart, slot, words);
        for (int32_t cell = 0; cell < cells; ++cell) {
            const float at = static_cast<float>(cell) / static_cast<float>(cells);
            const BandChart::Slot* here = nullptr;
            for (int32_t s = slot; s < slot + words; ++s) {
                if (std::abs(chart.slots[static_cast<size_t>(s)].position - at) < 1e-3f) {
                    here = &chart.slots[static_cast<size_t>(s)];
                }
            }
            if (here == nullptr && words == 0) continue;
            if (!first) text += ' ';
            text += here != nullptr ? here->name.data() : ".";
            first = false;
        }
        if (first) text += '.';
        slot += words;
    }
    return text;
}

}  // namespace hk
