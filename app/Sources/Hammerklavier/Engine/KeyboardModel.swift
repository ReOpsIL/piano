import Observation
import PianoEngine

/// Per-key visual state for the keyboard.
@MainActor
@Observable
final class KeyboardModel {
    /// Vibration level per key (index 0 = A0), 0...1.
    private(set) var levels = [Float](repeating: 0, count: Int(HK_NUM_KEYS))
    /// Whether each key is physically held (by MIDI, mouse or computer keyboard).
    private(set) var held = [Bool](repeating: false, count: Int(HK_NUM_KEYS))

    /// Publishes new state only if something visibly changed. Levels are
    /// quantised to 1/128 so the slow tail of a decaying note doesn't trigger
    /// a redraw on every poll.
    func update(levels newLevels: [Float], held newHeld: [UInt8]) {
        var changed = false
        var quantised = levels
        for i in quantised.indices where i < newLevels.count {
            let q = (newLevels[i] * 128).rounded() / 128
            if q != quantised[i] { quantised[i] = q; changed = true }
        }
        if changed { levels = quantised }

        var heldChanged = false
        var newHeldBools = held
        for i in newHeldBools.indices where i < newHeld.count {
            let h = newHeld[i] != 0
            if h != newHeldBools[i] { newHeldBools[i] = h; heldChanged = true }
        }
        if heldChanged { held = newHeldBools }
    }
}
