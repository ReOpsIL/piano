import Accelerate
import Foundation

/// Fixed-size Float scratch buffer allocated once (no per-frame allocation and
/// no Array copy-on-write checks in the hot loop). Owned by a single analyser.
private final class FloatBuffer {
    let pointer: UnsafeMutablePointer<Float>
    let count: Int

    init(count: Int, value: Float = 0) {
        self.count = count
        pointer = .allocate(capacity: count)
        pointer.initialize(repeating: value, count: count)
    }

    deinit { pointer.deallocate() }

    var buffer: UnsafeMutableBufferPointer<Float> { .init(start: pointer, count: count) }
}

/// Computes a smoothed, log-frequency magnitude spectrum and a stable
/// waveform snippet from the engine's scope buffer, once per display frame.
///
/// Pipeline per frame:
///  1. copy the newest `fftSize` mono samples (`hk_engine_read_scope`);
///  2. apply a Hann window (kills spectral leakage that would otherwise smear
///     every partial into a broad skirt);
///  3. real FFT via vDSP (`zrip`, packed format), squared magnitudes;
///  4. resample the linear bins onto `bandCount` log-spaced bands from
///     `minFrequency` to Nyquist/20 kHz, taking the max bin in each band (so
///     narrow piano partials are not averaged away in the treble) and
///     interpolating between bins in the bass where bands are narrower than a bin;
///  5. convert to dB, add a +3 dB/octave tilt (piano spectra fall ~3–6 dB/oct,
///     so without it the treble would hug the floor), map to 0...1;
///  6. ballistics: instant rise, constant-rate fall (`fallPerSecond`), the
///     classic analyser look that keeps transients visible.
@MainActor
final class SpectrumAnalyzer {
    static let fftSize = 4096
    static let bandCount = 192
    static let minFrequency: Double = 25
    static let floorDB: Float = -84
    static let ceilingDB: Float = -6

    /// Display values per band, 0...1.
    private(set) var bands = [Float](repeating: 0, count: SpectrumAnalyzer.bandCount)
    /// Recent waveform samples aligned to a rising zero crossing.
    private(set) var waveform = [Float](repeating: 0, count: 1024)
    /// True once nothing is moving (silence and fully decayed display).
    private(set) var isIdle = true

    private let log2n = vDSP_Length(12) // 4096
    private let fft: vDSP.FFT<DSPSplitComplex>?
    private let window: FloatBuffer
    private let samples = FloatBuffer(count: SpectrumAnalyzer.fftSize)
    private let real = FloatBuffer(count: SpectrumAnalyzer.fftSize / 2)
    private let imag = FloatBuffer(count: SpectrumAnalyzer.fftSize / 2)
    private let power = FloatBuffer(count: SpectrumAnalyzer.fftSize / 2)
    private var lastUpdate: Date?

    private static let fallPerSecond: Float = 0.9

    init() {
        fft = vDSP.FFT(log2n: log2n, radix: .radix2, ofType: DSPSplitComplex.self)
        window = FloatBuffer(count: Self.fftSize)
        vDSP_hann_window(window.pointer, vDSP_Length(Self.fftSize), Int32(vDSP_HANN_NORM))
    }

    /// Pulls fresh samples from `engine` and advances the display state.
    func update(engine: EngineHandle?, sampleRate: Double, now: Date) {
        let dt = Float(min(now.timeIntervalSince(lastUpdate ?? now), 0.1))
        lastUpdate = now
        let n = Self.fftSize

        var peak: Float = 0
        if let engine {
            engine.readScope(into: samples.pointer, count: n)
            vDSP_maxmgv(samples.pointer, 1, &peak, vDSP_Length(n))
        }

        if peak < 1e-5 {
            // Silence: just let the display fall; skip the FFT entirely.
            decay(dt: dt)
            if waveform.contains(where: { $0 != 0 }) {
                waveform = [Float](repeating: 0, count: waveform.count)
            }
            return
        }
        isIdle = false
        captureWaveform()
        computeSpectrum(sampleRate: sampleRate > 0 ? sampleRate : 48_000, dt: dt)
    }

    private func decay(dt: Float) {
        guard !isIdle else { return }
        var any = false
        for i in bands.indices where bands[i] > 0 {
            bands[i] = max(0, bands[i] - Self.fallPerSecond * dt)
            any = any || bands[i] > 0
        }
        isIdle = !any
    }

    /// Takes 1024 samples starting at a rising zero crossing in the newest
    /// part of the buffer, so a steady tone draws as a standing wave rather
    /// than scrolling.
    private func captureWaveform() {
        let n = Self.fftSize
        let length = waveform.count
        let searchStart = n - length * 2
        var start = n - length
        for i in searchStart..<(n - length) where samples.pointer[i - 1] <= 0 && samples.pointer[i] > 0 {
            start = i
            break
        }
        for i in 0..<length { waveform[i] = samples.pointer[start + i] }
    }

    private func computeSpectrum(sampleRate: Double, dt: Float) {
        guard let fft else { return }
        let n = Self.fftSize
        let half = n / 2

        vDSP_vmul(samples.pointer, 1, window.pointer, 1, samples.pointer, 1, vDSP_Length(n))

        var split = DSPSplitComplex(realp: real.pointer, imagp: imag.pointer)
        samples.pointer.withMemoryRebound(to: DSPComplex.self, capacity: half) { complex in
            vDSP_ctoz(complex, 2, &split, 1, vDSP_Length(half))
        }
        fft.forward(input: split, output: &split)
        // Packed format stores Nyquist in imag[0]; drop it so DC stays clean.
        imag.pointer[0] = 0
        vDSP_zvmags(&split, 1, power.pointer, 1, vDSP_Length(half))

        // Normalise so a full-scale sine reads ~0 dB: zrip output is 2× the DFT,
        // and the Hann window has a coherent gain of 0.5, so a sine of
        // amplitude A has |X| ≈ A·N/2.
        let normalisation = 20 * log10(Float(n) / 2)
        let binHz = sampleRate / Double(n)
        let maxFrequency = min(20_000, sampleRate / 2)
        let ratio = maxFrequency / Self.minFrequency
        let range = Self.ceilingDB - Self.floorDB

        for band in 0..<Self.bandCount {
            let f0 = Self.minFrequency * pow(ratio, Double(band) / Double(Self.bandCount))
            let f1 = Self.minFrequency * pow(ratio, Double(band + 1) / Double(Self.bandCount))
            let b0 = f0 / binHz, b1 = f1 / binHz
            var p: Float
            if b1 - b0 < 1 {
                // Band narrower than a bin: interpolate at the band centre.
                let centre = (b0 + b1) / 2
                let i = min(Int(centre), half - 2)
                let t = Float(centre - Double(i))
                p = power.pointer[i] * (1 - t) + power.pointer[i + 1] * t
            } else {
                let lo = max(Int(b0.rounded(.up)), 1), hi = min(Int(b1), half - 1)
                p = 0
                if lo <= hi {
                    for i in lo...hi { p = max(p, power.pointer[i]) }
                }
            }
            let centreHz = (f0 * f1).squareRoot()
            let tilt = Float(3 * log2(centreHz / 1000))
            let db = 10 * log10(max(p, 1e-20)) - normalisation + tilt
            let target = ((db - Self.floorDB) / range).clamped(to: 0...1)
            let fallen = bands[band] - Self.fallPerSecond * dt
            // Instant attack, linear release.
            bands[band] = max(target, fallen, 0)
        }
    }
}
