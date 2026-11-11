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
    private let stepping = OSAllocatedUnfairLock(initialState: StepState())
    private let stepHandler = OSAllocatedUnfairLock<(@Sendable () -> Void)?>(initialState: nil)
    private let noteWatcher = OSAllocatedUnfairLock<(@Sendable (Int) -> Void)?>(initialState: nil)
    private let velocityWatcher = OSAllocatedUnfairLock<(@Sendable (Int, Int) -> Void)?>(initialState: nil)
    /// The keyboard's touch, as an output velocity for each input velocity (`KeyboardTouch`).
    private let touch = OSAllocatedUnfairLock<[UInt8]>(initialState: KeyboardTouch().table())
    private let programHandler = OSAllocatedUnfairLock<(@Sendable (Int) -> Void)?>(initialState: nil)
    private let followsPrograms = OSAllocatedUnfairLock(initialState: true)

    /// What is watched for on the way to the engine.
    private struct StepState {
        var control = StepControl()
        var learning: (@Sendable (StepControl) -> Void)?
        var pedalDown = false
        var lastTap: UInt64 = 0
    }
    private struct StepOutcome {
        var fires = false
        var consumed = false
        var learned: (@Sendable () -> Void)?
    }
    /// Two presses closer than this are a double tap, and not pedalling.
    private static let doubleTapNanoseconds: UInt64 = 300_000_000
    private static let pedalController: UInt8 = 64
    private static let pedalPressed: UInt8 = 64

    /// Called, on the MIDI thread, when the set should step.
    var onStep: (@Sendable () -> Void)? {
        get { stepHandler.withLock { $0 } }
        set { stepHandler.withLock { $0 = newValue } }
    }

    /// Calls `watcher`, on the MIDI thread, with each note played. Only set while it is needed.
    func watchNotes(_ watcher: (@Sendable (Int) -> Void)?) {
        noteWatcher.withLock { $0 = watcher }
    }

    /// Calls `watcher`, on the MIDI thread, with each key's velocity as the keyboard sent it and as
    /// the sounds will hear it. Only set while it is needed (the touch panel is open).
    func watchVelocities(_ watcher: (@Sendable (_ raw: Int, _ heard: Int) -> Void)?) {
        velocityWatcher.withLock { $0 = watcher }
    }

    /// Sets the keyboard's touch, applied to every note from now on.
    func setTouch(_ value: KeyboardTouch) {
        let table = value.table()
        touch.withLock { $0 = table }
    }

    /// Called, on the MIDI thread, with each program change (0 to 127) while they are followed.
    /// Program changes never reach the engine: there they would pick a library position, which
    /// moves as the library grows, behind the app's back.
    var onProgram: (@Sendable (Int) -> Void)? {
        get { programHandler.withLock { $0 } }
        set { programHandler.withLock { $0 = newValue } }
    }

    func setFollowsProgramChanges(_ follows: Bool) {
        followsPrograms.withLock { $0 = follows }
    }

    func setStepControl(_ control: StepControl) {
        stepping.withLock { $0.control = control }
    }

    /// The next note or controller becomes the step control, and is passed to `done`.
    func learnStepControl(_ done: @escaping @Sendable (StepControl) -> Void) {
        stepping.withLock { $0.learning = done }
    }

    func cancelStepLearn() {
        stepping.withLock { $0.learning = nil }
    }

    /// Looks for the step control. True if this message is for the set, and not for the engine.
    private func handlesStep(_ message: UMPParser.Message) -> Bool {
        let kind = message.bytes.0 & 0xF0
        let first = message.bytes.1, second = message.bytes.2
        let isNoteOn = kind == 0x90 && second > 0
        let isNoteOff = kind == 0x80 || (kind == 0x90 && second == 0)
        let isPress = kind == 0xB0 && second >= Self.pedalPressed

        let outcome = stepping.withLock { state -> StepOutcome in
            var outcome = StepOutcome()
            if let learning = state.learning {
                if isNoteOn || (isPress && first != Self.pedalController) {
                    var control = StepControl()
                    control.note = isNoteOn ? Int(first) : nil
                    control.controller = isNoteOn ? nil : Int(first)
                    let learnedControl = control
                    outcome.learned = { learning(learnedControl) }
                    outcome.consumed = true
                    state.learning = nil
                }
                return outcome
            }
            if let note = state.control.note, Int(first) == note, isNoteOn || isNoteOff {
                outcome.fires = isNoteOn
                outcome.consumed = true
            } else if let controller = state.control.controller, kind == 0xB0, Int(first) == controller {
                outcome.fires = isPress
                outcome.consumed = true
            } else if state.control.doubleTapPedal, kind == 0xB0, first == Self.pedalController {
                let down = second >= Self.pedalPressed
                if down, !state.pedalDown {
                    let now = DispatchTime.now().uptimeNanoseconds
                    outcome.fires = now - state.lastTap < Self.doubleTapNanoseconds
                    state.lastTap = outcome.fires ? 0 : now
                }
                state.pedalDown = down
            }
            return outcome
        }
        outcome.learned?()
        if outcome.fires { onStep?() }
        return outcome.consumed
    }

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
        if handlesStep(message) { return }
        if message.bytes.0 & 0xF0 == 0xC0 {
            if followsPrograms.withLock({ $0 }), let handler = onProgram { handler(Int(message.bytes.1 & 0x7F)) }
            return
        }
        guard let handle = engine.withLock({ $0 }) else { return }
        if message.bytes.0 & 0xF0 == 0x90, message.bytes.2 > 0, let watcher = noteWatcher.withLock({ $0 }) {
            watcher(Int(message.bytes.1))
        }
        var bytes = message.bytes
        if bytes.0 & 0xF0 == 0x90, bytes.2 > 0 {
            let raw = bytes.2
            bytes.2 = touch.withLock { $0[Int(raw & 0x7F)] }
            if let watcher = velocityWatcher.withLock({ $0 }) { watcher(Int(raw), Int(bytes.2)) }
        }
        withUnsafeBytes(of: &bytes) { raw in
            guard let base = raw.baseAddress?.assumingMemoryBound(to: UInt8.self) else { return }
            handle.sendMIDI(base, count: message.count)
        }
    }
}
