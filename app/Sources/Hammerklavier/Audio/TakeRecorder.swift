import AVFoundation
import PianoEngine

/// Formats a take is saved in. Several may be on at once.
struct TakeFormats: Codable, Equatable, Sendable {
    var wav = true
    var aac = false
    var midi = true

    var isEmpty: Bool { !wav && !aac && !midi }
}

/// What a finished take left on disk.
struct SavedTake: Sendable {
    /// The take's files, without an extension.
    let baseURL: URL
    let formats: TakeFormats
    /// Audio frames lost because writing fell behind; 0 in a clean take.
    let droppedFrames: UInt32

    var midiURL: URL { baseURL.appendingPathExtension("mid") }
}

/// Writes a take to disk off the audio thread.
///
/// The audio always goes to a 32-bit float WAV first, because an AAC encoder
/// has no place running alongside a live instrument. If AAC was asked for, it
/// is made from that WAV when the take ends, and the WAV is removed if it was
/// not asked for itself.
///
/// All file work stays on `queue`, which reads the engine's rings about ten
/// times a second: often enough that they cannot fill.
final class TakeRecorder: @unchecked Sendable {
    private static let pollInterval: DispatchTimeInterval = .milliseconds(100)
    private static let chunkFrames = 8192
    private static let aacBitRate = 256_000

    private let engine: EngineHandle
    private let baseURL: URL
    private let formats: TakeFormats
    /// The click the take was played to, from its first beat, or nil for free time.
    private let click: (bpm: Double, beatsPerBar: Int)?
    private let queue = DispatchQueue(label: "Hammerklavier.take", qos: .userInitiated)
    private var timer: DispatchSourceTimer?
    private var file: AVAudioFile?
    private var midi: [hk_midi_event] = []
    private var writeFailed = false

    private var wavURL: URL { baseURL.appendingPathExtension("wav") }
    private var aacURL: URL { baseURL.appendingPathExtension("m4a") }

    /// Starts recording. Throws if the audio file cannot be created.
    /// - Parameter click: the click's tempo and meter when it is on, so the MIDI file keeps them
    ///   and can be written as a score.
    init(engine: EngineHandle, baseURL: URL, formats: TakeFormats, click: (bpm: Double, beatsPerBar: Int)? = nil) throws {
        self.engine = engine
        self.baseURL = baseURL
        self.formats = formats
        self.click = click
        if formats.wav || formats.aac {
            let settings: [String: Any] = [
                AVFormatIDKey: kAudioFormatLinearPCM,
                AVSampleRateKey: engine.sampleRate,
                AVNumberOfChannelsKey: 2,
                AVLinearPCMBitDepthKey: 32,
                AVLinearPCMIsFloatKey: true,
                AVLinearPCMIsNonInterleaved: false,
            ]
            file = try AVAudioFile(forWriting: wavURL, settings: settings,
                                   commonFormat: .pcmFormatFloat32, interleaved: false)
        }
        engine.startCapture()
        let timer = DispatchSource.makeTimerSource(queue: queue)
        timer.schedule(deadline: .now() + Self.pollInterval, repeating: Self.pollInterval)
        timer.setEventHandler { [weak self] in self?.drain() }
        self.timer = timer
        timer.resume()
    }

    /// Reads whatever the engine has recorded and writes it out.
    private func drain() {
        midi.append(contentsOf: engine.readCapturedMIDI())
        guard let file,
              let buffer = AVAudioPCMBuffer(pcmFormat: file.processingFormat,
                                            frameCapacity: AVAudioFrameCount(Self.chunkFrames)),
              let channels = buffer.floatChannelData else { return }
        while true {
            let frames = engine.readCapturedAudio(left: channels[0], right: channels[1], maximum: Self.chunkFrames)
            guard frames > 0 else { return }
            buffer.frameLength = AVAudioFrameCount(frames)
            do {
                try file.write(from: buffer)
            } catch {
                writeFailed = true
                return
            }
            if frames < Self.chunkFrames { return }
        }
    }

    /// Ends the take, finishes every file and returns what was saved.
    func finish(patch: Data?) async -> SavedTake? {
        await withCheckedContinuation { continuation in
            queue.async { [self] in
                engine.stopCapture()
                timer?.cancel()
                timer = nil
                // One block may still be on its way out of the audio thread.
                Thread.sleep(forTimeInterval: 0.02)
                drain()
                let dropped = engine.captureStatus().dropped_frames
                file = nil  // closes the WAV
                continuation.resume(returning: writeFiles(patch: patch, droppedFrames: dropped))
            }
        }
    }

    private func writeFiles(patch: Data?, droppedFrames: UInt32) -> SavedTake? {
        var saved = !writeFailed
        if formats.aac {
            saved = convertToAAC() && saved
        }
        if !formats.wav {
            try? FileManager.default.removeItem(at: wavURL)
        }
        if formats.midi {
            let data = EngineHandle.midiFile(from: midi, sampleRate: engine.sampleRate, click: click)
            do {
                try data.write(to: baseURL.appendingPathExtension("mid"), options: .atomic)
            } catch {
                saved = false
            }
        }
        if let patch {
            try? patch.write(to: baseURL.appendingPathExtension("hkpatch"), options: .atomic)
        }
        return saved ? SavedTake(baseURL: baseURL, formats: formats, droppedFrames: droppedFrames) : nil
    }

    private func convertToAAC() -> Bool {
        do {
            let source = try AVAudioFile(forReading: wavURL, commonFormat: .pcmFormatFloat32, interleaved: false)
            let settings: [String: Any] = [
                AVFormatIDKey: kAudioFormatMPEG4AAC,
                AVSampleRateKey: source.fileFormat.sampleRate,
                AVNumberOfChannelsKey: 2,
                AVEncoderBitRateKey: Self.aacBitRate,
            ]
            let target = try AVAudioFile(forWriting: aacURL, settings: settings,
                                         commonFormat: .pcmFormatFloat32, interleaved: false)
            guard let buffer = AVAudioPCMBuffer(pcmFormat: source.processingFormat,
                                                frameCapacity: AVAudioFrameCount(Self.chunkFrames)) else { return false }
            while source.framePosition < source.length {
                try source.read(into: buffer)
                if buffer.frameLength == 0 { break }
                try target.write(from: buffer)
            }
            return true
        } catch {
            return false
        }
    }
}
