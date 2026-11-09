import Accelerate
import Foundation
import PianoEngine

/// Plays a sound offline and measures it, so the assistant can check its work without hearing it.
///
/// The sound is rendered on an engine of its own that no audio device drives (as Dream's Save to
/// File does), away from the main thread, so the instrument carries on playing meanwhile. The
/// phrase is a voiced chord held for a moment then released, which shows the attack, the sustain
/// and the tail; a drum kit gets kick, snare and hats instead.
enum AssistantAudition {
    struct Measurement: Sendable {
        /// Loudest sample, in dB below full scale.
        var peakDb: Float
        /// Average level while the chord is held, dBFS.
        var heldDb: Float
        /// Spectral centroid while held, Hz: higher is brighter.
        var brightnessHz: Float
        /// How far the level falls from the first moment to the end of the hold, dB.
        var sustainDropDb: Float
        /// Seconds from release until the sound is 40 dB down.
        var releaseSeconds: Float

        var isSilent: Bool { heldDb < -70 }
        var clips: Bool { peakDb > -0.1 }
    }

    private static let sampleRate = 48_000.0
    private static let blockFrames: Int32 = 512
    private static let holdSeconds = 1.6
    private static let tailSeconds = 3.0

    /// Renders the phrase with `values` (parameter index and value, Main's sound) and measures it.
    /// Runs on whatever thread calls it; call it off the main thread.
    static func measure(values: [(Int, Float)], drums: Bool) -> Measurement? {
        guard let engine = hk_engine_create(sampleRate, blockFrames) else { return nil }
        defer { hk_engine_destroy(engine) }
        for (index, value) in values { hk_engine_set_param(engine, Int32(index), value) }
        hk_engine_rebuild_now(engine)

        let holdFrames = Int(holdSeconds * sampleRate)
        let total = holdFrames + Int(tailSeconds * sampleRate)
        var left = [Float](repeating: 0, count: total)
        var right = [Float](repeating: 0, count: total)
        let notes = drums ? [36, 38, 42] : [48, 55, 64, 67, 72]

        // A short silence first, so the notes start on settled parameters.
        var scratchL = [Float](repeating: 0, count: Int(blockFrames))
        var scratchR = [Float](repeating: 0, count: Int(blockFrames))
        for _ in 0..<20 { hk_engine_render(engine, &scratchL, &scratchR, blockFrames) }

        for note in notes { hk_engine_note_on(engine, Int32(note), 0.7) }
        var done = 0
        left.withUnsafeMutableBufferPointer { l in
            right.withUnsafeMutableBufferPointer { r in
                guard let lBase = l.baseAddress, let rBase = r.baseAddress else { return }
                while done < total {
                    if done >= holdFrames, done - Int(blockFrames) < holdFrames {
                        for note in notes { hk_engine_note_off(engine, Int32(note)) }
                    }
                    let frames = min(Int(blockFrames), total - done)
                    hk_engine_render(engine, lBase + done, rBase + done, Int32(frames))
                    done += frames
                }
            }
        }
        var mono = [Float](repeating: 0, count: total)
        vDSP.add(left, right, result: &mono)
        vDSP.multiply(0.5, mono, result: &mono)
        return analyse(mono, holdFrames: holdFrames)
    }

    private static func db(_ value: Float) -> Float { 20 * log10(max(value, 1e-7)) }

    private static func rms(_ samples: ArraySlice<Float>) -> Float {
        guard !samples.isEmpty else { return 0 }
        return samples.withUnsafeBufferPointer { vDSP.rootMeanSquare($0) }
    }

    static func analyse(_ mono: [Float], holdFrames: Int) -> Measurement {
        let peak = mono.withUnsafeBufferPointer { vDSP.maximumMagnitude($0) }
        let held = rms(mono[0..<holdFrames])
        let window = Int(0.05 * sampleRate)
        let first = rms(mono[0..<min(window * 2, holdFrames)])
        let last = rms(mono[max(holdFrames - window * 2, 0)..<holdFrames])

        // Release: the first 50 ms window after the release that is 40 dB under the held level.
        var release = Float(tailSeconds)
        let floor = held * 0.01
        var start = holdFrames
        while start + window <= mono.count {
            if rms(mono[start..<(start + window)]) < floor {
                release = Float(start - holdFrames) / Float(sampleRate)
                break
            }
            start += window
        }
        return Measurement(peakDb: db(peak), heldDb: db(held),
                           brightnessHz: centroid(Array(mono[0..<holdFrames])),
                           sustainDropDb: db(first) - db(last), releaseSeconds: release)
    }

    /// The spectral centroid, averaged over frames weighted by their energy.
    static func centroid(_ samples: [Float]) -> Float {
        let size = 4096
        guard samples.count >= size,
              let dft = try? vDSP.DiscreteFourierTransform(previous: nil, count: size, direction: .forward,
                                                           transformType: .complexComplex, ofType: Float.self)
        else { return 0 }
        let hann = vDSP.window(ofType: Float.self, usingSequence: .hanningDenormalized, count: size, isHalfWindow: false)
        let zeros = [Float](repeating: 0, count: size)
        let binHz = Float(sampleRate) / Float(size)
        var weighted: Float = 0
        var energy: Float = 0
        var offset = 0
        while offset + size <= samples.count {
            let frame = vDSP.multiply(Array(samples[offset..<(offset + size)]), hann)
            let (real, imaginary) = dft.transform(real: frame, imaginary: zeros)
            for bin in 1..<(size / 2) {
                let magnitude = (real[bin] * real[bin] + imaginary[bin] * imaginary[bin]).squareRoot()
                weighted += magnitude * Float(bin) * binHz
                energy += magnitude
            }
            offset += size / 2
        }
        return energy > 0 ? weighted / energy : 0
    }
}
