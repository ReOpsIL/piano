import Foundation
import PianoEngine
import Voicing

/// Selecting and configuring keyboard parts.
///
/// The parameter mirror always shows the selected part, so every knob, card
/// and library action works on that part without knowing parts exist. The
/// exceptions are Room and Output (`ParameterDescriptor.isShared`), which
/// always belong to Main.
///
/// Building a part takes a few hundred milliseconds, so all work on the other
/// parts goes through a serial queue: it stays in order, and the UI never waits.
extension EngineController {
    /// The model of `part`.
    func model(of part: KeyboardPart) -> PartModel {
        parts[part.rawValue]
    }

    /// Name shown on a part's card.
    func presetName(of part: KeyboardPart) -> String? {
        part == selectedPart ? presetName : presetStates[part]?.presetName
    }

    /// True if a part's sound differs from the preset it was loaded from.
    func isModified(_ part: KeyboardPart) -> Bool {
        part == selectedPart ? isModified : presetStates[part]?.isModified ?? false
    }

    /// Shows or hides a card's advanced controls.
    func toggleAdvanced(_ group: String) {
        if advancedGroups.remove(group) == nil { advancedGroups.insert(group) }
    }

    // MARK: Selection

    /// Shows `part` in the parameter cards and makes it the library's target.
    func selectPart(_ part: KeyboardPart) {
        guard part != selectedPart else { return }
        endCompare()
        presetStates[selectedPart] = currentPresetState
        selectedPart = part
        let state = presetStates[part] ?? PartPresetState()
        presetName = state.presetName ?? "Default Piano"
        loadedPreset = state.loadedPreset
        isModified = state.isModified
        baseline = state.baseline
        baselineVoicing = state.baselineVoicing
        syncFromEngine()
        centreMacros()
        if let loaded = loadedPreset { browser.followLoadedPreset(loaded) }
    }

    /// The live preset fields, as parked state.
    var currentPresetState: PartPresetState {
        PartPresetState(presetName: presetName, loadedPreset: loadedPreset, isModified: isModified, baseline: baseline,
                        baselineVoicing: baselineVoicing)
    }

    // MARK: Layout

    /// Turns a part on or off. A part switched on for the first time has no
    /// sound of its own yet, so it is selected and the library opens on it.
    func setPartEnabled(_ part: KeyboardPart, _ enabled: Bool) {
        guard part != .main else { return }
        updateLayout(part) { $0.enabled = enabled }
        if enabled {
            selectPart(part)
            if presetStates[part]?.presetName == nil, loadedPreset == nil { browser.open() }
        } else if selectedPart == part {
            selectPart(.main)
        }
    }

    /// Changes how a part is played.
    func updateLayout(_ part: KeyboardPart, _ change: (inout PartLayout) -> Void) {
        let model = model(of: part)
        var layout = model.layout
        change(&layout)
        guard layout != model.layout else { return }
        model.layout = layout
        pushLayout(of: part)
        if part == .lower { followSplit() }
        scheduleSave()
    }

    /// Keeps Main and Coupled above the top of Lower, so moving the split is a
    /// single control. With Lower off they get the whole keyboard back.
    private func followSplit() {
        let lower = model(of: .lower).layout
        let bottom = lower.enabled ? min(lower.keyHigh + 1, HammerklavierKeys.last) : HammerklavierKeys.first
        for part in [KeyboardPart.main, .coupled] where model(of: part).layout.keyLow != bottom {
            model(of: part).layout.keyLow = bottom
            pushLayout(of: part)
        }
    }

    private func pushLayout(of part: KeyboardPart) {
        let layout = model(of: part).layout
        sendToPart(part) { $0.setPart(part, layout) }
    }

    /// Sets the Main/Coupled balance.
    func setMorph(_ value: Float) {
        let clamped = min(max(value, 0), 1)
        guard clamped != morph else { return }
        morph = clamped
        currentEngine?.setMorph(clamped)
        scheduleSave()
    }

    /// The glide times to choose from, in seconds.
    static let morphGlideTimes: [Double] = [0.25, 0.5, 1, 2, 4, 8, 16]

    func setMorphGlideTime(_ seconds: Double) {
        morphGlideTime = min(max(seconds, 0.05), 60)
        scheduleSave()
    }

    /// Glides Morph to the opposite end from the last glide, so one key goes
    /// there and back. Playing continues while it moves.
    func glideMorph() {
        guard model(of: .coupled).layout.enabled else { return }
        cancelMorphGlide()
        let target: Float = morphGlideEnd < 0.5 ? 1 : 0
        morphGlideEnd = target
        let rate = Float(1 / max(morphGlideTime, 0.05))
        morphGlideTask = Task { @MainActor [weak self] in
            var last = ContinuousClock.now
            while let self, !Task.isCancelled, self.morph != target {
                try? await Task.sleep(for: .milliseconds(16))
                let now = ContinuousClock.now
                let elapsed = last.duration(to: now)
                last = now
                let seconds = Float(elapsed.components.seconds) + Float(elapsed.components.attoseconds) * 1e-18
                let step = rate * seconds
                let distance = target - self.morph
                self.setMorph(abs(distance) <= step ? target : self.morph + (distance > 0 ? step : -step))
            }
        }
    }

    /// Stops a glide where it is, so a hand on the control takes over.
    func cancelMorphGlide() {
        morphGlideTask?.cancel()
        morphGlideTask = nil
    }

    /// Runs `work` against the engine: at once for Main, which always exists,
    /// otherwise in order on the part queue.
    func sendToPart(_ part: KeyboardPart, _ work: @escaping @Sendable (EngineHandle) -> Void) {
        guard let engine = currentEngine else { return }
        if part == .main {
            work(engine)
        } else {
            partChangesSent &+= 1
            partQueue.async { work(engine) }
        }
    }

    /// Re-reads the selected part after the poll saw the engine's parameters move. Main is read at
    /// once. Another part's changes reach the engine on the part queue, so reading it now could see
    /// a knob's old value and put it back on screen while the engine plays the new one: it is read
    /// on the queue, after them, and kept only if no change was queued meanwhile (that change is
    /// what the knob shows, and the next re-read sees it).
    func resyncSelectedPart() {
        let part = selectedPart
        guard part != .main, let engine = currentEngine else { return }
        let sent = partChangesSent
        let indexes = parameters.filter { !$0.descriptor.isShared }.map(\.descriptor.index)
        partQueue.async {
            let values = indexes.map { engine.parameter($0, part: part) }
            Task { @MainActor [weak self] in
                guard let self, self.selectedPart == part, self.partChangesSent == sent else { return }
                var changed = false
                for (index, value) in zip(indexes, values) where self.parameters[index].value != value {
                    self.parameters[index].value = value
                    changed = true
                }
                if changed {
                    self.recomputeModified()
                    self.scheduleSave()
                }
            }
        }
    }

    /// Waits until everything queued so far has reached the engine.
    func partQueueDrained() async {
        await withCheckedContinuation { continuation in
            partQueue.async { continuation.resume() }
        }
    }

    /// Re-reads every part's layout, after the engine changed them itself
    /// (a program change loads a whole patch).
    func syncLayoutsFromEngine() {
        guard let engine = currentEngine else { return }
        for model in parts {
            let layout = engine.partLayout(model.part)
            if model.layout != layout { model.layout = layout }
        }
        morph = engine.morph
    }

    /// Takes on the layout and part sounds a whole patch set up in the engine.
    func adoptPartsFromEngine() {
        syncLayoutsFromEngine()
        guard let engine = currentEngine else { return }
        for part in KeyboardPart.allCases where part != .main {
            let index = Int(engine.partStatus(part).preset_index)
            guard let preset = factoryPresets.first(where: { $0.index == index }) else {
                presetStates[part] = nil
                continue
            }
            presetStates[part] = PartPresetState(presetName: preset.name,
                                                 loadedPreset: PresetReference(kind: .factory, name: preset.name),
                                                 baseline: nil)
        }
    }

    // MARK: Patches

    /// Parameter values of Main, whichever part is selected.
    func mainValues() -> [String: Float] {
        guard selectedPart != .main, let engine = currentEngine else { return currentValues() }
        return Dictionary(uniqueKeysWithValues: parameters.map {
            ($0.descriptor.id, engine.parameter($0.descriptor.index))
        })
    }

    /// The parts to save or restore: Main's layout plus each enabled part. With `includingOff`, a
    /// part that is off but has a sound is kept too, off: the session and a new engine keep it, so
    /// switching it on after a relaunch brings back its sound. A preset holds only what plays.
    func currentPatches(includingOff: Bool = false) -> [PartPatch] {
        guard let engine = currentEngine else {
            return includingOff ? restoredPatches : restoredPatches.filter { $0.part == .main || $0.layout.enabled }
        }
        var patches = [PartPatch(part: .main, layout: model(of: .main).layout, parameters: [:],
                                 voicing: voicing.patchVoicing(of: .main))]
        for part in KeyboardPart.allCases where part != .main {
            let hasSound = (part == selectedPart ? currentPresetState : presetStates[part])?.presetName != nil
            guard model(of: part).layout.enabled || (includingOff && hasSound) else { continue }
            let state = part == selectedPart ? currentPresetState : presetStates[part]
            var values: [String: Float] = [:]
            for parameter in parameters where !parameter.descriptor.isShared {
                values[parameter.descriptor.id] = engine.parameter(parameter.descriptor.index, part: part)
            }
            patches.append(PartPatch(part: part, layout: model(of: part).layout, parameters: values,
                                     presetName: state?.presetName, presetKind: state?.loadedPreset?.kind,
                                     voicing: voicing.patchVoicing(of: part)))
        }
        return patches
    }

    /// Sends a patch to `engine` and updates the part's preset state.
    func restore(_ patches: [PartPatch], to engine: EngineHandle, synchronously: Bool) {
        for patch in patches {
            let work: @Sendable () -> Void = { [parameters = parameterIndexes(for: patch)] in
                for (index, value) in parameters { engine.setParameter(index, value, part: patch.part) }
                engine.setPatchVoicing(patch.voicing, part: patch.part)
                engine.setPart(patch.part, patch.layout)
            }
            if synchronously || patch.part == .main { work() } else { partQueue.async(execute: work) }
            // Older files can hold Low Note on Main, which the engine refuses.
            model(of: patch.part).layout = engineLayout(of: patch)
            guard patch.part != .main else { continue }
            var state = presetStates[patch.part] ?? PartPresetState()
            state.presetName = patch.presetName
            if let name = patch.presetName, let kind = patch.presetKind {
                state.loadedPreset = PresetReference(kind: kind, name: name)
            }
            presetStates[patch.part] = state
        }
    }

    /// A patch's layout as the engine will hold it.
    private func engineLayout(of patch: PartPatch) -> PartLayout {
        var layout = patch.layout
        if patch.part == .main { layout.lowNotePriority = false }
        return layout
    }

    /// Patch values by C API index; ids from another version are skipped.
    private func parameterIndexes(for patch: PartPatch) -> [(Int, Float)] {
        parameters.compactMap { parameter in
            patch.parameters[parameter.descriptor.id].map {
                (parameter.descriptor.index, parameter.descriptor.clamped($0))
            }
        }
    }

    /// Turns off every part a patch does not use.
    func disableParts(except patches: [PartPatch]) {
        let kept = Set(patches.map(\.part))
        for part in KeyboardPart.allCases where part != .main && !kept.contains(part) {
            guard model(of: part).layout.enabled else { continue }
            updateLayout(part) { $0.enabled = false }
        }
    }
}

/// The playable range, as Swift integers.
enum HammerklavierKeys {
    static let first = Int(HK_FIRST_KEY)
    static let last = Int(HK_LAST_KEY)
}
