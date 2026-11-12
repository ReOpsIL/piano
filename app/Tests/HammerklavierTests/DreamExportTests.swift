import AVFoundation
import PianoEngine
import XCTest
@testable import Hammerklavier

/// Saving a dream to a file: it is written in full, at the length asked for, and is not silent.
final class DreamExportTests: XCTestCase {
    func testAShortDreamIsSavedAsAudio() throws {
        let url = FileManager.default.temporaryDirectory.appendingPathComponent("dream-export-test.m4a")
        defer { try? FileManager.default.removeItem(at: url) }
        let settings = hk_dream_settings(mood: 0, key: 0, density: 0.6, minutes: 0.5, seed: 3,
                                         a4_hz: 440, beat_hz: 0, listen: 0, scale: 0)
        var last = 0.0
        let saved = DreamExport().render(settings: settings, seconds: 30, to: url) { last = $0 }
        XCTAssertTrue(saved)
        XCTAssertEqual(last, 1, accuracy: 1e-9)

        let file = try AVAudioFile(forReading: url)
        let seconds = Double(file.length) / file.fileFormat.sampleRate
        XCTAssertEqual(seconds, 34, accuracy: 0.2)  // and the room's tail
        let buffer = try XCTUnwrap(AVAudioPCMBuffer(pcmFormat: file.processingFormat, frameCapacity: AVAudioFrameCount(file.length)))
        try file.read(into: buffer)
        let left = try XCTUnwrap(buffer.floatChannelData?[0])
        var peak: Float = 0
        for i in 0..<Int(buffer.frameLength) { peak = max(peak, abs(left[i])) }
        XCTAssertGreaterThan(peak, 0.01)
        XCTAssertLessThan(peak, 1)
    }

    func testACancelledExportLeavesNoFile() {
        let url = FileManager.default.temporaryDirectory.appendingPathComponent("dream-export-cancel.m4a")
        let job = DreamExport()
        let settings = hk_dream_settings(mood: 1, key: 2, density: 0.5, minutes: 10, seed: 4,
                                         a4_hz: 432, beat_hz: 6, listen: 0, scale: 0)
        let saved = job.render(settings: settings, seconds: 600, to: url) { progress in
            if progress > 0 { job.cancel() }
        }
        XCTAssertFalse(saved)
        XCTAssertFalse(FileManager.default.fileExists(atPath: url.path))
    }
}
