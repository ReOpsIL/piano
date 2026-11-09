import Foundation
import PianoEngine

/// What the assistant needs from the controller: the whole setup as a snapshot it can put back
/// (Undo this turn), and reading and writing any part's sound.
///
/// Everything goes through the same calls as the controls, so the screen follows, edits are
/// recorded, and the patch is saved with the session as if the player had made the change.
extension EngineController {
    /// The whole setup at one moment: every part's sound, layout and preset, the Main/Coupled
    /// balance, and the band's and the dream's settings.
    struct SetupSnapshot {
        var selectedPart: KeyboardPart
        var mainValues: [String: Float]
        var patches: [PartPatch]
        var morph: Float
        var presetStates: [KeyboardPart: PartPresetState]
        var band: Data?
        var dream: DreamModel.Saved
    }

    func setupSnapshot() -> SetupSnapshot {
        var states = presetStates
        states[selectedPart] = currentPresetState
        return SetupSnapshot(selectedPart: selectedPart, mainValues: mainValues(),
                             patches: currentPatches(includingOff: true), morph: morph,
                             presetStates: states, band: band.settingsSnapshot, dream: dream.saved)
    }

    /// Puts the setup back as it was. Parts switched on since are switched off again.
    func restore(_ snapshot: SetupSnapshot) {
        guard let engine = currentEngine else { return }
        selectPart(.main)
        comparedEdits = nil
        apply(values: snapshot.mainValues)
        disableParts(except: snapshot.patches)
        restore(snapshot.patches, to: engine, synchronously: false)
        setMorph(snapshot.morph)
        for part in KeyboardPart.allCases where part != .main {
            presetStates[part] = snapshot.presetStates[part]
        }
        let main = snapshot.presetStates[.main] ?? PartPresetState()
        presetName = main.presetName ?? presetName
        loadedPreset = main.loadedPreset
        baseline = main.baseline
        isModified = main.isModified
        markRebuilding(groups.filter(\.hasRebuildParameters).map(\.name))
        if let band = snapshot.band { self.band.restoreSettings(band) }
        dream.restoreSettings(snapshot.dream)
        history.endGesture()
        selectPart(snapshot.selectedPart)
        scheduleSave()
    }

    // MARK: Parts

    /// The instrument a part plays.
    func instrument(of part: KeyboardPart) -> Instrument {
        if part == selectedPart { return instrument }
        guard let index = instrumentParameter?.descriptor.index, let engine = currentEngine else { return .acoustic }
        return Instrument(rawValue: Int(engine.parameter(index, part: part).rounded())) ?? .acoustic
    }

    /// A part's current value of every parameter. Room and Output are Main's.
    func values(of part: KeyboardPart) -> [String: Float] {
        if part == selectedPart { return currentValues() }
        guard let engine = currentEngine else { return [:] }
        return Dictionary(uniqueKeysWithValues: parameters.map { parameter in
            let owner = parameter.descriptor.isShared ? KeyboardPart.main : part
            return (parameter.descriptor.id, engine.parameter(parameter.descriptor.index, part: owner))
        })
    }

    /// The values a part's sound was loaded with, if it came from a preset.
    func presetValues(of part: KeyboardPart) -> [String: Float]? {
        let values = part == selectedPart ? baseline : presetStates[part]?.baseline
        guard let values, values.count == parameters.count else { return nil }
        return Dictionary(uniqueKeysWithValues: zip(parameters, values).map { ($0.descriptor.id, $1) })
    }

    /// Sets parameters of a part as the controls would, selecting it so the cards show the change.
    /// Returns the value each one took (after its range and steps).
    @discardableResult
    func setValues(_ changes: [(ParameterState, Float)], on part: KeyboardPart) -> [(ParameterState, Float)] {
        if part != selectedPart { selectPart(part) }
        return changes.map { parameter, value in
            setValue(value, for: parameter)
            return (parameter, parameter.value)
        }
    }

    /// Loads a library item onto a part, switching the part on, and waits until the sound is in.
    func load(_ item: LibraryItem, onto part: KeyboardPart) async {
        if part != .main, !model(of: part).layout.enabled { updateLayout(part) { $0.enabled = true } }
        if part != selectedPart { selectPart(part) }
        load(item)
        // A part other than Main, or a layered patch, is built on the part queue.
        await partQueueDrained()
        for _ in 0..<60 where presetName(of: part) != item.name || (part == selectedPart && loadedPreset != item.reference) {
            try? await Task.sleep(for: .milliseconds(50))
        }
    }

    /// The parameter with this id, if it applies to anything.
    func parameter(withID id: String) -> ParameterState? {
        parameters.first { $0.descriptor.id == id }
    }
}
