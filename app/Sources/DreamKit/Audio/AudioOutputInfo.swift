import Foundation

/// What the audio output is really doing, once the device has had its say.
package struct AudioOutputInfo: Equatable, Sendable {
    /// USB MIDI from the keyboard, in round numbers: its delay is far below what a player feels.
    private static let keyboardSeconds = 0.001

    package var bufferFrames: UInt32 = 0
    package var sampleRate: Double = 0
    /// Delay the device reports after our output: converter, safety offset and stream.
    package var deviceLatencyFrames: UInt32 = 0
    /// The device's name, as macOS shows it.
    package var deviceName = ""

    package init(bufferFrames: UInt32 = 0, sampleRate: Double = 0, deviceLatencyFrames: UInt32 = 0, deviceName: String = "") {
        self.bufferFrames = bufferFrames
        self.sampleRate = sampleRate
        self.deviceLatencyFrames = deviceLatencyFrames
        self.deviceName = deviceName
    }

    /// Time to fill one buffer, which is also the audio thread's deadline.
    package var bufferSeconds: Double { sampleRate > 0 ? Double(bufferFrames) / sampleRate : 0 }

    /// Key to sound, on average: the keyboard, half a buffer waiting for the next callback, that
    /// callback's buffer playing out, and the device. Calculated, not measured at the speaker.
    package var keyToSoundSeconds: Double {
        guard sampleRate > 0 else { return 0 }
        return Self.keyboardSeconds + 1.5 * bufferSeconds + Double(deviceLatencyFrames) / sampleRate
    }
}
