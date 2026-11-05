import os

/// Hands incoming MIDI from the CoreMIDI receive thread to the current engine
/// and counts events for the activity LED.
///
/// The engine can be replaced at runtime (a sample-rate change creates a new
/// `hk_engine`), so the MIDI thread must read "the current engine" safely.
/// An `OSAllocatedUnfairLock` is appropriate here: CoreMIDI's thread is not
/// the real-time audio thread, the critical sections are a pointer copy and an
/// increment, and the lock is uncontended in practice. (The audio thread never
/// touches this object.)
final class MIDIEventRouter: Sendable {
    private let engine = OSAllocatedUnfairLock<EngineHandle?>(initialState: nil)
    private let counter = OSAllocatedUnfairLock<UInt64>(initialState: 0)

    /// Sets the engine that receives MIDI (main actor, on engine (re)creation).
    func setEngine(_ handle: EngineHandle?) {
        engine.withLock { $0 = handle }
    }

    /// Total number of channel messages received so far. The UI polls this and
    /// flashes the LED when it changes.
    var eventCount: UInt64 {
        counter.withLock { $0 }
    }

    /// Forwards one decoded message to the engine (CoreMIDI thread).
    func deliver(_ message: UMPParser.Message) {
        counter.withLock { $0 &+= 1 }
        guard let handle = engine.withLock({ $0 }) else { return }
        var bytes = message.bytes
        withUnsafeBytes(of: &bytes) { raw in
            guard let base = raw.baseAddress?.assumingMemoryBound(to: UInt8.self) else { return }
            handle.sendMIDI(base, count: message.count)
        }
    }
}
