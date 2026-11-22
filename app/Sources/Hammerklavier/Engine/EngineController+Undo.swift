import AppKit

/// Undo, redo and Compare for the selected part's sound.
///
/// Every change of a sound control goes through `setValue`, which records it in `history`. Compare
/// plays the saved patch in place of the edits, and back: the edits are parked meanwhile, and any
/// change made while comparing brings them back first, so nothing is lost.
extension EngineController {
    /// Not part of a sound's history: the volume and what the player moves while playing.
    static let unrecordedParameterIDs: Set<String> = performanceParameterIDs.union(["volume"])

    // While the voicing panel shows its keys, ⌘Z undoes the key voicing.
    var canUndoEdit: Bool { voicing.ownsUndo ? voicing.canUndo : history.canUndo(selectedPart) }
    var canRedoEdit: Bool { voicing.ownsUndo ? voicing.canRedo : history.canRedo(selectedPart) }
    var undoTitle: String {
        if voicing.ownsUndo { return "Undo Voicing" }
        return history.undoName(selectedPart).map { "Undo \($0)" } ?? "Undo"
    }
    var redoTitle: String {
        if voicing.ownsUndo { return "Redo Voicing" }
        return history.redoName(selectedPart).map { "Redo \($0)" } ?? "Redo"
    }

    /// Records a change about to be made from the UI.
    func recordEdit(of parameter: ParameterState) {
        guard !isRestoringValues, !Self.unrecordedParameterIDs.contains(parameter.descriptor.id) else { return }
        endCompare()
        history.willChange(selectedPart, name: parameter.descriptor.name) { parameters.map(\.value) }
    }

    func undoEdit() {
        if let text = editedText {
            text.undoManager?.undo()
            return
        }
        if voicing.ownsUndo {
            voicing.undo()
            return
        }
        endCompare()
        guard let values = history.undo(selectedPart, current: parameters.map(\.value)) else { return }
        restore(values)
    }

    func redoEdit() {
        if let text = editedText {
            text.undoManager?.redo()
            return
        }
        if voicing.ownsUndo {
            voicing.redo()
            return
        }
        endCompare()
        guard let values = history.redo(selectedPart, current: parameters.map(\.value)) else { return }
        restore(values)
    }

    /// A text field being typed in keeps ⌘Z for itself.
    private var editedText: NSTextView? {
        guard let text = NSApp.keyWindow?.firstResponder as? NSTextView, text.isEditable else { return nil }
        return text
    }

    // MARK: Compare

    /// True while the saved patch is playing in place of the edits.
    var isComparing: Bool { comparedEdits != nil }
    /// There is something to compare: the sound is edited, or the comparison is on.
    var canCompare: Bool { isComparing || (isModified && baseline != nil) }

    /// Switches between the edits and the saved patch.
    func toggleCompare() {
        if let edits = comparedEdits {
            comparedEdits = nil
            restore(edits)
            return
        }
        guard let baseline, baseline.count == parameters.count, isModified else { return }
        let edits = parameters.map(\.value)
        restore(baseline)
        comparedEdits = edits
    }

    /// Back to the edits, if the saved patch is on.
    func endCompare() {
        if isComparing { toggleCompare() }
    }

    /// Sets the part's values as a whole, without recording them. The volume and the performance
    /// controls stay where the player has them.
    private func restore(_ values: [Float]) {
        guard values.count == parameters.count else { return }
        isRestoringValues = true
        defer { isRestoringValues = false }
        for (parameter, value) in zip(parameters, values)
        where parameter.value != value && !Self.unrecordedParameterIDs.contains(parameter.descriptor.id) {
            setValue(value, for: parameter)
        }
    }
}
