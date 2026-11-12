import AVFoundation
import Foundation
import PianoEngine

/// One dream rendered to an audio file, away from the main thread and the audio thread.
///
/// It has an engine of its own that no audio device drives, so it can render as fast as the
/// machine allows (an hour takes a few minutes) while the app's own engine carries on playing.
/// The dream ends with its timer's fade, and the file keeps a few seconds after for the room.
package final class DreamExport: @unchecked Sendable {
    private let lock = NSLock()
    private var cancelled = false

    private static let sampleRate = 48_000.0
    private static let blockFrames: Int32 = 512
    private static let chunkFrames: AVAudioFrameCount = 16_384
    private static let tailSeconds = 4.0
    private static let aacBitRate = 256_000

    package init() {}

    package func cancel() {
        lock.lock()
        cancelled = true
        lock.unlock()
    }

    private var isCancelled: Bool {
        lock.lock()
        defer { lock.unlock() }
        return cancelled
    }

    /// Renders `seconds` of the dream into `url` as AAC. A cancelled or failed export leaves no
    /// file behind. `progress` is called now and then with 0...1, from this thread.
    /// - Returns: True if the file was written in full.
    package func render(settings: hk_dream_settings, seconds: Double, to url: URL,
                progress: (Double) -> Void) -> Bool {
        guard let engine = hk_engine_create(Self.sampleRate, Self.blockFrames) else { return false }
        defer { hk_engine_destroy(engine) }
        var settings = settings
        hk_engine_dream_set_settings(engine, &settings)
        hk_engine_dream_play(engine)
        hk_engine_rebuild_now(engine)

        let fileSettings: [String: Any] = [
            AVFormatIDKey: kAudioFormatMPEG4AAC,
            AVSampleRateKey: Self.sampleRate,
            AVNumberOfChannelsKey: 2,
            AVEncoderBitRateKey: Self.aacBitRate,
        ]
        try? FileManager.default.removeItem(at: url)
        var written = false
        defer { if !written { try? FileManager.default.removeItem(at: url) } }
        do {
            let file = try AVAudioFile(forWriting: url, settings: fileSettings, commonFormat: .pcmFormatFloat32,
                                       interleaved: false)
            guard let buffer = AVAudioPCMBuffer(pcmFormat: file.processingFormat, frameCapacity: Self.chunkFrames),
                  let channels = buffer.floatChannelData else { return false }
            let total = Int((seconds + Self.tailSeconds) * Self.sampleRate)
            var done = 0
            var reported = -1
            while done < total {
                if isCancelled { return false }
                let chunk = min(Int(Self.chunkFrames), total - done)
                var filled = 0
                while filled < chunk {
                    let frames = min(Int(Self.blockFrames), chunk - filled)
                    hk_engine_render(engine, channels[0] + filled, channels[1] + filled, Int32(frames))
                    filled += frames
                }
                buffer.frameLength = AVAudioFrameCount(chunk)
                try file.write(from: buffer)
                done += chunk
                let percent = done * 100 / total
                if percent != reported {
                    reported = percent
                    progress(Double(done) / Double(total))
                }
            }
            written = true
            return true
        } catch {
            return false
        }
    }
}
