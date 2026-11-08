import Foundation
import Observation

/// Undo and redo for a sound's settings, kept for each part.
///
/// A step is the part's values from before a change. A knob drag, a macro move or a roll of the
/// dice sends many changes in quick succession; they make one step, because a step is opened only
/// when the part has been left alone for a moment (`gestureGap`).
@MainActor
@Observable
final class EditHistory {
    struct Step {
        var values: [Float]
        /// What changed, for the menu: "Hardness".
        var name: String
    }

    /// Steps kept for each part; the oldest go first.
    static let memory = 100
    /// Changes closer together than this belong to one step.
    static let gestureGap: TimeInterval = 0.6

    private var undoSteps: [KeyboardPart: [Step]] = [:]
    private var redoSteps: [KeyboardPart: [Step]] = [:]
    @ObservationIgnored private var lastChange = Date.distantPast
    @ObservationIgnored private var lastPart: KeyboardPart?

    func canUndo(_ part: KeyboardPart) -> Bool { !(undoSteps[part]?.isEmpty ?? true) }
    func canRedo(_ part: KeyboardPart) -> Bool { !(redoSteps[part]?.isEmpty ?? true) }
    func undoName(_ part: KeyboardPart) -> String? { undoSteps[part]?.last?.name }
    func redoName(_ part: KeyboardPart) -> String? { redoSteps[part]?.last?.name }

    /// Called before a value of `part` changes. Opens a step unless the change continues the
    /// gesture before it, and a new change forgets what could be redone.
    func willChange(_ part: KeyboardPart, name: String, at now: Date = Date(), values: () -> [Float]) {
        defer {
            lastChange = now
            lastPart = part
        }
        if part == lastPart, now.timeIntervalSince(lastChange) < Self.gestureGap, canUndo(part) { return }
        var steps = undoSteps[part] ?? []
        steps.append(Step(values: values(), name: name))
        if steps.count > Self.memory { steps.removeFirst(steps.count - Self.memory) }
        undoSteps[part] = steps
        if canRedo(part) { redoSteps[part] = [] }
    }

    /// The values to go back to, keeping `current` to come forward to again.
    func undo(_ part: KeyboardPart, current: [Float]) -> [Float]? {
        guard let step = undoSteps[part]?.popLast() else { return nil }
        redoSteps[part, default: []].append(Step(values: current, name: step.name))
        endGesture()
        return step.values
    }

    /// The values undone last, keeping `current` to go back to again.
    func redo(_ part: KeyboardPart, current: [Float]) -> [Float]? {
        guard let step = redoSteps[part]?.popLast() else { return nil }
        undoSteps[part, default: []].append(Step(values: current, name: step.name))
        endGesture()
        return step.values
    }

    /// A new sound on the part: what came before belongs to another sound.
    func clear(_ part: KeyboardPart) {
        if canUndo(part) { undoSteps[part] = [] }
        if canRedo(part) { redoSteps[part] = [] }
        endGesture()
    }

    /// The next change opens a step of its own.
    func endGesture() { lastChange = .distantPast }
}
