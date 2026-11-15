/**
 * @file Perception.cpp
 * @brief The listener model behind hk_audibility (see Perception.h for the reasoning).
 */
#include "Perception.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

#include "dsp/Fft.h"

namespace hk::audit {

namespace {

constexpr size_t kFftSize = 2048;   // 43 ms window: resolves the 63 Hz third-octave band.
constexpr size_t kHop = 512;        // 10.7 ms: about the ear's temporal resolution.
constexpr size_t kPitchFft = 4096;  // 85 ms: 11.7 Hz bins, refined by interpolation.
constexpr size_t kPitchHop = 2048;
constexpr size_t kPeaksPerFrame = 16;
constexpr int kModulationBands = 12;  // third octaves, 2 to 25 Hz: a rate change of a quarter is heard

/**
 * K-weighting at `f` as a power gain (ITU-R BS.1770, the loudness standard): a high-pass near 38 Hz
 * and a 4 dB shelf above about 1.5 kHz. A-weighting would model a quiet listener and turn the bass
 * down by 20 dB or more, so a 16' drawbar or a body resonance would count for almost nothing; at
 * playing levels the ear is close to flat, which is what K-weighting assumes.
 */
double kWeight(double f) {
    const double f2 = f * f, corner = 38.0 * 38.0, shelf = (f / 1500.0) * (f / 1500.0);
    const double highPass = f2 * f2 / (f2 * f2 + corner * corner);
    return highPass * (1.0 + shelf * std::pow(10.0, 0.4)) / (1.0 + shelf);
}

double toDb(double power) { return 10.0 * std::log10(std::max(power, 1e-30)); }

/** Which band each FFT bin belongs to, or -1 outside the bands. */
const std::vector<int>& binBands() {
    static const std::vector<int> table = [] {
        const auto& centres = bandCentres();
        std::vector<int> bins(kFftSize / 2 + 1, -1);
        const double edge = std::pow(2.0, 1.0 / 6.0);
        for (size_t k = 1; k < bins.size(); ++k) {
            const double f = static_cast<double>(k) * kFs / kFftSize;
            for (size_t b = 0; b < centres.size(); ++b) {
                if (f >= centres[b] / edge && f < centres[b] * edge) bins[k] = static_cast<int>(b);
            }
        }
        return bins;
    }();
    return table;
}

}  // namespace

const std::vector<float>& bandCentres() {
    static const std::vector<float> centres = [] {
        std::vector<float> c;
        for (int i = -15; i <= 12; ++i) c.push_back(static_cast<float>(1000.0 * std::pow(2.0, i / 3.0)));  // 31 Hz .. 16 kHz
        // Keep only bands at least one FFT bin wide.
        std::vector<float> kept;
        const double binHz = kFs / kFftSize;
        for (float f : c) {
            if (f * (std::pow(2.0, 1.0 / 6.0) - std::pow(2.0, -1.0 / 6.0)) >= binHz) kept.push_back(f);
        }
        return kept;
    }();
    return centres;
}

namespace {

/** Each band's level fluctuation in each third-octave modulation band, its slow shape (the notes) removed. */
std::vector<float> motionOf(const std::vector<float>& cells, int frames, int bands) {
    double loudest = -300.0;
    for (float c : cells) loudest = std::max<double>(loudest, c);
    // Levels sit on a floor 50 dB under the loudest cell, so silence and faint noise do not fluctuate.
    const double floorDb = loudest - 50.0;
    const double frameRate = kFs / kHop;
    size_t length = 8;
    while (length < static_cast<size_t>(frames)) length *= 2;
    hk::RealFft fft(length);
    std::vector<float> series(length), re(fft.numBins()), im(fft.numBins());
    constexpr int kHalf = 25;  // a 51-frame (~540 ms) moving average is the notes' own shape
    std::vector<float> motion(static_cast<size_t>(bands) * kModulationBands, 0.0f);
    std::vector<double> level(static_cast<size_t>(frames));
    for (int b = 0; b < bands; ++b) {
        for (int f = 0; f < frames; ++f) level[static_cast<size_t>(f)] = std::max<double>(cells[static_cast<size_t>(f * bands + b)], floorDb);
        std::fill(series.begin(), series.end(), 0.0f);
        double running = 0.0;
        int lo = 0, hi = -1;
        for (int f = 0; f < frames; ++f) {
            while (hi < std::min(frames - 1, f + kHalf)) running += level[static_cast<size_t>(++hi)];
            while (lo < f - kHalf) running -= level[static_cast<size_t>(lo++)];
            series[static_cast<size_t>(f)] = static_cast<float>(level[static_cast<size_t>(f)] - running / (hi - lo + 1));
        }
        fft.forward(series.data(), re.data(), im.data());
        for (int o = 0; o < kModulationBands; ++o) {
            const double centre = 2.0 * std::pow(2.0, o / 3.0);
            const double from = centre * std::pow(2.0, -1.0 / 6.0), to = centre * std::pow(2.0, 1.0 / 6.0);
            double power = 0.0;
            for (size_t k = 1; k < re.size(); ++k) {
                const double f = static_cast<double>(k) * frameRate / static_cast<double>(length);
                if (f >= from && f < to) power += static_cast<double>(re[k]) * re[k] + static_cast<double>(im[k]) * im[k];
            }
            // Parseval: the mean square, over the render, of this band's part of the fluctuation.
            const double meanSquare = 2.0 * power / (static_cast<double>(length) * std::max(frames, 1));
            motion[static_cast<size_t>(b * kModulationBands + o)] = static_cast<float>(std::sqrt(meanSquare));
        }
    }
    return motion;
}

}  // namespace

Portrait portray(const Audio& audio) {
    Portrait p;
    p.samples = audio.samples;
    const size_t blocks = audio.samples.size() / (2 * hk::kBlockSize);
    const size_t n = blocks * hk::kBlockSize;
    std::vector<float> left(n), right(n);
    for (size_t b = 0; b < blocks; ++b) {
        const float* block = audio.samples.data() + b * 2 * hk::kBlockSize;
        std::copy(block, block + hk::kBlockSize, left.begin() + static_cast<long>(b * hk::kBlockSize));
        std::copy(block + hk::kBlockSize, block + 2 * hk::kBlockSize, right.begin() + static_cast<long>(b * hk::kBlockSize));
    }

    double mid = 0.0, side = 0.0, all = 0.0;
    for (size_t i = 0; i < n; ++i) {
        const double m = 0.5 * (left[i] + right[i]), s = 0.5 * (left[i] - right[i]);
        mid += m * m;
        side += s * s;
        all += 0.5 * (static_cast<double>(left[i]) * left[i] + static_cast<double>(right[i]) * right[i]);
    }
    p.sideToMidDb = toDb(side) - toDb(mid);
    p.rms = std::sqrt(all / std::max<size_t>(n, 1));

    const auto& centres = bandCentres();
    const auto& bins = binBands();
    p.bands = static_cast<int>(centres.size());
    std::vector<double> weight(bins.size(), 0.0);
    for (size_t k = 1; k < bins.size(); ++k) weight[k] = kWeight(static_cast<double>(k) * kFs / kFftSize);

    std::vector<float> window(kFftSize);
    for (size_t i = 0; i < kFftSize; ++i) window[i] = static_cast<float>(0.5 - 0.5 * std::cos(2.0 * std::numbers::pi * i / kFftSize));
    hk::RealFft fft(kFftSize);
    std::vector<float> frame(kFftSize), re(fft.numBins()), im(fft.numBins());
    std::vector<double> bandPower(centres.size());
    std::vector<double> longTerm(centres.size(), 0.0);
    std::array<std::vector<double>, 2> framePower;
    double total = 0.0;

    // Each ear on its own: a tremolo that pans keeps the sum steady, but each side rises and falls.
    for (size_t start = 0; start + kFftSize <= n; start += kHop) {
        for (size_t c = 0; c < 2; ++c) {
            const std::vector<float>& channel = c == 0 ? left : right;
            std::fill(bandPower.begin(), bandPower.end(), 0.0);
            double weighted = 0.0;
            for (size_t i = 0; i < kFftSize; ++i) frame[i] = channel[start + i] * window[i];
            fft.forward(frame.data(), re.data(), im.data());
            for (size_t k = 1; k < bins.size(); ++k) {
                const double power = 0.5 * weight[k] * (static_cast<double>(re[k]) * re[k] + static_cast<double>(im[k]) * im[k]);
                weighted += power;
                if (bins[k] >= 0) bandPower[static_cast<size_t>(bins[k])] += power;
            }
            for (size_t b = 0; b < centres.size(); ++b) {
                p.cells[c].push_back(static_cast<float>(toDb(2.0 * bandPower[b])));
                longTerm[b] += bandPower[b];
            }
            framePower[c].push_back(2.0 * weighted);
            total += weighted;
        }
        ++p.frames;
    }

    // Envelope: power averaged over 25 frames (about 270 ms). This is the shape of the notes, their
    // swell, decay and release; anything faster (tremolo, beating, a rhythm) is motion's to judge,
    // which does not care where in its cycle a modulation happens to be.
    for (size_t c = 0; c < 2; ++c) {
        const std::vector<double>& power = framePower[c];
        constexpr size_t kHalf = 12;
        for (size_t f = 0; f < power.size(); ++f) {
            double sum = 0.0;
            int count = 0;
            for (size_t g = f > kHalf ? f - kHalf : 0; g <= std::min(f + kHalf, power.size() - 1); ++g, ++count) sum += power[g];
            p.envelope[c].push_back(static_cast<float>(toDb(sum / count)));
        }
        p.motion[c] = motionOf(p.cells[c], p.frames, p.bands);
    }
    double centroidWeight = 0.0, centroidSum = 0.0;
    for (size_t b = 0; b < centres.size(); ++b) {
        p.spectrum.push_back(static_cast<float>(toDb(longTerm[b])));
        centroidSum += longTerm[b] * std::log2(centres[b]);
        centroidWeight += longTerm[b];
    }
    p.levelDb = toDb(total);
    p.centroidHz = centroidWeight > 0.0 ? std::pow(2.0, centroidSum / centroidWeight) : 0.0;

    // Pitch: the strongest peaks of each frame of the mid signal, interpolated between bins.
    hk::RealFft pitchFft(kPitchFft);
    std::vector<float> pitchWindow(kPitchFft), pitchFrame(kPitchFft), pre(pitchFft.numBins()), pim(pitchFft.numBins());
    std::vector<double> mag(pitchFft.numBins());
    for (size_t i = 0; i < kPitchFft; ++i) pitchWindow[i] = static_cast<float>(0.5 - 0.5 * std::cos(2.0 * std::numbers::pi * i / kPitchFft));
    const double binHz = kFs / kPitchFft;
    const auto lowBin = static_cast<size_t>(40.0 / binHz), highBin = static_cast<size_t>(5000.0 / binHz);
    for (size_t start = 0; start + kPitchFft <= n; start += kPitchHop) {
        for (size_t i = 0; i < kPitchFft; ++i) pitchFrame[i] = 0.5f * (left[start + i] + right[start + i]) * pitchWindow[i];
        pitchFft.forward(pitchFrame.data(), pre.data(), pim.data());
        double top = -300.0;
        for (size_t k = 0; k < mag.size(); ++k) {
            mag[k] = toDb(static_cast<double>(pre[k]) * pre[k] + static_cast<double>(pim[k]) * pim[k]);
            if (k >= lowBin && k <= highBin) top = std::max(top, mag[k]);
        }
        std::vector<Peak> found;
        for (size_t k = std::max<size_t>(lowBin, 1); k <= highBin && k + 1 < mag.size(); ++k) {
            if (mag[k] < top - 30.0 || mag[k] <= mag[k - 1] || mag[k] < mag[k + 1]) continue;
            const double alpha = mag[k - 1], beta = mag[k], gamma = mag[k + 1];
            const double denom = alpha - 2.0 * beta + gamma;
            const double shift = denom < 0.0 ? std::clamp(0.5 * (alpha - gamma) / denom, -0.5, 0.5) : 0.0;
            const double f = (static_cast<double>(k) + shift) * binHz;
            found.push_back({static_cast<float>(1200.0 * std::log2(f)), static_cast<float>(beta - top)});
        }
        std::sort(found.begin(), found.end(), [](const Peak& x, const Peak& y) { return x.db > y.db; });
        if (found.size() > kPeaksPerFrame) found.resize(kPeaksPerFrame);
        p.peaks.push_back(std::move(found));
        p.peakFrameDb.push_back(static_cast<float>(top));
    }
    return p;
}

Difference compare(const Portrait& a, const Portrait& b, const Thresholds& t) {
    Difference d;

    // The sample null, as hk_param_audit measures it.
    double signal = 0.0, diff = 0.0;
    const size_t n = std::min(a.samples.size(), b.samples.size());
    for (size_t i = 0; i < n; ++i) {
        signal += static_cast<double>(a.samples[i]) * a.samples[i];
        const double e = static_cast<double>(a.samples[i]) - b.samples[i];
        diff += e * e;
    }
    d.nullDb = static_cast<float>(10.0 * std::log10((diff + 1e-30) / (signal + 1e-30)));

    const double silence = std::max(a.levelDb, b.levelDb);
    if (silence < -150.0) return d;  // both silent

    d.level = static_cast<float>(b.levelDb - a.levelDb);
    // A render that falls silent (or wakes) is as audible as it gets.
    if (std::min(a.levelDb, b.levelDb) < silence - 60.0) {
        d.score = 99.0f;
        d.strongest = "level";
        return d;
    }
    const double offset = d.level;

    // Timbre: each band's change with the level change removed, weighted by its audibility.
    const size_t bands = a.spectrum.size();
    double top = -300.0;
    for (size_t k = 0; k < bands; ++k) top = std::max<double>(top, std::max(a.spectrum[k], b.spectrum[k]));
    for (size_t k = 0; k < bands; ++k) {
        const double loud = std::max(a.spectrum[k], b.spectrum[k]);
        const double w = std::clamp(1.0 - (top - loud) / 40.0, 0.0, 1.0);
        d.timbre = std::max(d.timbre, static_cast<float>(w * std::abs(b.spectrum[k] - a.spectrum[k] - offset)));
    }
    d.brightness = a.centroidHz > 0.0 ? static_cast<float>(100.0 * (b.centroidHz / a.centroidHz - 1.0)) : 0.0f;

    // Time: the envelope's shape in each ear, over frames either render makes audible.
    double peak = -300.0;
    for (size_t c = 0; c < 2; ++c) {
        const size_t frames = std::min(a.envelope[c].size(), b.envelope[c].size());
        for (size_t f = 0; f < frames; ++f) peak = std::max<double>(peak, std::max(a.envelope[c][f], b.envelope[c][f]));
    }
    const double floor = peak - 50.0;
    for (size_t c = 0; c < 2; ++c) {
        const std::vector<float>& ea = a.envelope[c];
        const std::vector<float>& eb = b.envelope[c];
        double sum = 0.0, sumSq = 0.0;
        int active = 0;
        for (size_t f = 0; f < std::min(ea.size(), eb.size()); ++f) {
            if (std::max(ea[f], eb[f]) < floor) continue;
            const double e = std::clamp(std::max<double>(eb[f], floor) - std::max<double>(ea[f], floor) - offset, -20.0, 20.0);
            sum += e;
            sumSq += e * e;
            ++active;
        }
        if (active > 0) {
            // Remove what is left of the level change, so a pure gain does not count twice.
            const double mean = sum / active;
            d.time = std::max(d.time, static_cast<float>(std::sqrt(std::max(0.0, sumSq / active - mean * mean))));
        }
    }

    // Width: only matters as far as there is side to hear.
    const double sideLevel = std::max(a.sideToMidDb, b.sideToMidDb);
    const double widthWeight = std::clamp((sideLevel + 30.0) / 20.0, 0.0, 1.0);
    d.width = static_cast<float>(widthWeight * std::abs(b.sideToMidDb - a.sideToMidDb));

    // Texture: the spectrogram of each ear, each cell weighted by how far it sits below its frame's
    // loudest band (what is far below it is masked).
    const int cellFrames = std::min(a.frames, b.frames);
    for (size_t c = 0; c < 2; ++c) {
        double weighted = 0.0, weights = 0.0;
        for (int f = 0; f < cellFrames; ++f) {
            const float* ra = &a.cells[c][static_cast<size_t>(f) * bands];
            const float* rb = &b.cells[c][static_cast<size_t>(f) * bands];
            double frameTop = -300.0;
            for (size_t k = 0; k < bands; ++k) frameTop = std::max<double>(frameTop, std::max(ra[k], rb[k]));
            if (frameTop < floor) continue;
            const double cellFloor = std::max(frameTop - 40.0, floor - 10.0);
            for (size_t k = 0; k < bands; ++k) {
                const double loud = std::max(ra[k], rb[k]);
                const double w = std::clamp(1.0 - (frameTop - loud) / 30.0, 0.0, 1.0);
                if (w <= 0.0) continue;
                const double e = std::max<double>(rb[k], cellFloor) - std::max<double>(ra[k], cellFloor) - offset;
                weighted += w * std::min(std::abs(e), 20.0);
                weights += w;
            }
        }
        if (weights > 0.0) d.texture = std::max(d.texture, static_cast<float>(weighted / weights));
    }

    // Pitch: each strong peak of a, matched with the nearest peak of b within half a semitone.
    double loudestFrame = -300.0;
    const size_t pitchFrames = std::min(a.peaks.size(), b.peaks.size());
    for (size_t f = 0; f < pitchFrames; ++f) loudestFrame = std::max<double>(loudestFrame, std::max(a.peakFrameDb[f], b.peakFrameDb[f]));
    double moved = 0.0, moveWeights = 0.0;
    for (size_t f = 0; f < pitchFrames; ++f) {
        if (std::max(a.peakFrameDb[f], b.peakFrameDb[f]) < loudestFrame - 40.0) continue;
        // A frame's own loudness counts: a quiet tail's peaks matter less than the notes.
        const double frameWeight = std::pow(10.0, (std::min(a.peakFrameDb[f], b.peakFrameDb[f]) - loudestFrame) / 20.0);
        for (const Peak& pa : a.peaks[f]) {
            double nearest = 1e9;
            for (const Peak& pb : b.peaks[f]) nearest = std::min(nearest, static_cast<double>(std::abs(pb.cents - pa.cents)));
            if (nearest > 50.0) continue;  // gone or new: timbre and texture judge that
            const double w = frameWeight * std::pow(10.0, pa.db / 20.0);
            moved += w * std::min(nearest, 30.0);
            moveWeights += w;
        }
    }
    if (moveWeights > 0.0) d.pitch = static_cast<float>(moved / moveWeights);

    // Motion: per band and ear, the largest change of fluctuation in one modulation band,
    // weighted by the band's audibility as for timbre.
    for (size_t c = 0; c < 2; ++c) {
        if (a.motion[c].size() != b.motion[c].size() || a.motion[c].empty()) continue;
        double sumMotion = 0.0, sumWeights = 0.0;
        for (size_t k = 0; k < bands; ++k) {
            const double loud = std::max(a.spectrum[k], b.spectrum[k]);
            const double w = std::clamp(1.0 - (top - loud) / 30.0, 0.0, 1.0);
            if (w <= 0.0) continue;
            double change = 0.0;
            for (int o = 0; o < kModulationBands; ++o) {
                const size_t at = k * kModulationBands + static_cast<size_t>(o);
                change = std::max(change, static_cast<double>(std::abs(b.motion[c][at] - a.motion[c][at])));
            }
            sumMotion += w * change;
            sumWeights += w;
        }
        if (sumWeights > 0.0) d.motion = std::max(d.motion, static_cast<float>(sumMotion / sumWeights));
    }

    return combine(d, Difference{.nullDb = -330.0f}, t);
}

Difference combine(const Difference& x, const Difference& y, const Thresholds& t) {
    Difference d;
    d.level = std::abs(x.level) >= std::abs(y.level) ? x.level : y.level;
    d.brightness = std::abs(x.brightness) >= std::abs(y.brightness) ? x.brightness : y.brightness;
    d.timbre = std::max(x.timbre, y.timbre);
    d.time = std::max(x.time, y.time);
    d.width = std::max(x.width, y.width);
    d.texture = std::max(x.texture, y.texture);
    d.pitch = std::max(x.pitch, y.pitch);
    d.motion = std::max(x.motion, y.motion);
    d.nullDb = std::max(x.nullDb, y.nullDb);
    if (x.score >= 99.0f || y.score >= 99.0f) {  // one of them fell silent
        d.score = 99.0f;
        d.strongest = "level";
        return d;
    }
    const std::pair<float, const char*> measures[] = {
        {std::abs(d.level) / t.level, "level"}, {d.timbre / t.timbre, "timbre"}, {d.time / t.time, "time"},
        {d.width / t.width, "width"}, {d.texture / t.texture, "texture"}, {d.pitch / t.pitch, "pitch"},
        {d.motion / t.motion, "motion"},
    };
    for (const auto& [score, name] : measures) {
        if (score > d.score) {
            d.score = score;
            d.strongest = name;
        }
    }
    return d;
}

}  // namespace hk::audit
