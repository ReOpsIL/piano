import Foundation
import Voicing

/// Preset loading, stepping, saving, renaming and deleting, plus the
/// "modified" state shown by the header's preset pill.
///
/// ## What "modified" means
/// When a preset loads, the resulting parameter values become the *baseline*.
/// The preset counts as modified while any value differs from that baseline —
/// so turning a knob and turning it back clears the dot again, and a value
/// changed from MIDI is noticed too. Pure performance controls (the organ's
/// rotary Slow/Fast, which the mod wheel flips constantly while playing) are
/// excluded, the same way pedals do not modify a preset.
extension EngineController {
    /// Parameters that are played rather than programmed.
    /// Settings of the performance, not the sound, so changing them does not modify the patch.
    /// The tempo is the player's: one tempo, shared with the band.
    static let performanceParameterIDs: Set<String> = ["rotary_speed", "tempo"]

    /// Library category of the loaded preset, if it is known.
    var presetCategory: String? {
        library.item(for: loadedPreset)?.category
    }

    // MARK: Loading

    /// Loads a library item. `recordsRecent` is false while auditioning in the
    /// library (the preset kept at the end is recorded when it closes).
    ///
    /// The item goes to the selected part and the other parts keep playing. A
    /// layered user preset loaded on Main restores its whole patch; on another
    /// part it contributes only its Main sound.
    func load(_ item: LibraryItem, recordsRecent: Bool = true) {
        let part = selectedPart
        switch item.reference.kind {
        case .factory:
            guard let index = item.factoryIndex, let engine = currentEngine else { return }
            let isLayered = factoryPresets.first { $0.index == index }?.isLayered ?? false
            if part == .main, isLayered || playsLayeredFactoryPatch {
                // A factory patch brings its own parts and takes them away again, so browsing
                // on from one does not leave its layers playing under the next sound.
                playsLayeredFactoryPatch = isLayered
                lastPresetIndex = Int32(index)
                partQueue.async { engine.applyWholePreset(index) }
                Task { @MainActor [weak self] in
                    await self?.partQueueDrained()
                    guard let self else { return }
                    // A patch belongs to Main, even if another card was clicked while it built.
                    self.selectPart(.main)
                    self.adoptPartsFromEngine()
                    self.syncFromEngine()
                    self.finishLoading(item, recordsRecent: recordsRecent)
                }
            } else if part == .main {
                engine.applyFactoryPreset(index, part: .main)
                lastPresetIndex = Int32(index)
                syncFromEngine()
                finishLoading(item, recordsRecent: recordsRecent)
            } else {
                // Building the part may take a moment: show the sound once it is in.
                sendToPart(part) { $0.applyFactoryPreset(index, part: part) }
                Task { @MainActor [weak self] in
                    await self?.partQueueDrained()
                    guard let self else { return }
                    guard self.selectedPart == part else {
                        // Another card was clicked meanwhile: the sound still went to this part.
                        var state = self.presetStates[part] ?? PartPresetState()
                        state.presetName = item.name
                        state.loadedPreset = item.reference
                        self.presetStates[part] = state
                        self.updateLayout(part) { $0.enabled = true }
                        return
                    }
                    self.syncFromEngine()
                    self.finishLoading(item, recordsRecent: recordsRecent)
                }
            }
        case .user:
            guard let preset = userPresets.first(where: { $0.name == item.name }) else { return }
            apply(values: preset.parameters)
            if part == .main {
                restoreLayers(of: preset)
            }
            // The preset's Main sound includes its voicing, on whichever part it is loaded.
            apply(voicing: preset.voicing, to: part)
            finishLoading(item, recordsRecent: recordsRecent)
            baselineVoicing = preset.voicing ?? PatchVoicing()
            centreMacros()
        }
    }

    /// Loads a preset that is not in the library, such as a take's saved patch.
    func load(patch: UserPreset) {
        selectPart(.main)
        comparedEdits = nil
        history.clear(.main)
        apply(values: patch.parameters)
        restoreLayers(of: patch)
        apply(voicing: patch.voicing, to: .main)
        baselineVoicing = patch.voicing ?? PatchVoicing()
        presetName = patch.name
        loadedPreset = nil
        baseline = parameters.map(\.value)
        if isModified { isModified = false }
        scheduleSave()
    }

    /// Records a loaded item, and switches on the part it went to.
    private func finishLoading(_ item: LibraryItem, recordsRecent: Bool) {
        adopt(item.reference)
        if selectedPart != .main { updateLayout(selectedPart) { $0.enabled = true } }
        if recordsRecent { library.recordRecent(item.reference) }
        browser.followLoadedPreset(item.reference)
        centreMacros()
    }

    /// Restores the other parts of a layered preset. A preset saved without
    /// any leaves the patch to Main alone.
    private func restoreLayers(of preset: UserPreset) {
        guard let patches = preset.parts, let engine = currentEngine else {
            disableParts(except: [])
            return
        }
        disableParts(except: patches)
        restore(patches, to: engine, synchronously: false)
        setMorph(preset.morph ?? 0.5)
    }

    /// Steps through the library order (factory presets, then user presets),
    /// wrapping around. Bound to ⌘[ / ⌘].
    func stepPreset(by offset: Int) {
        let items = library.items
        guard !items.isEmpty else { return }
        let current = library.position(of: loadedPreset) ?? (offset > 0 ? -1 : 0)
        let next = ((current + offset) % items.count + items.count) % items.count
        load(items[next])
    }

    /// Makes the current values the baseline of `reference`.
    private func adopt(_ reference: PresetReference) {
        comparedEdits = nil
        history.clear(selectedPart)
        presetName = reference.name
        loadedPreset = reference
        baseline = parameters.map(\.value)
        baselineVoicing = voicing.patchVoicing(of: selectedPart) ?? PatchVoicing()
        if isModified { isModified = false }
        markRebuilding(groups.filter(\.hasRebuildParameters).map(\.name))
        scheduleSave()
    }

    /// Gives `part` a preset's voicing (none clears it), and shows it if the panel is open.
    func apply(voicing patchVoicing: PatchVoicing?, to part: KeyboardPart) {
        sendToPart(part) { $0.setPatchVoicing(patchVoicing, part: part) }
        if voicing.isOpen { voicing.reload() }
    }

    /// Applies id-keyed values to the selected part: unknown ids are ignored,
    /// missing ids get defaults. On any part but Main, Room and Output stay put.
    func apply(values: [String: Float]) {
        for parameter in parameters where selectedPart == .main || !parameter.descriptor.isShared {
            let value = values[parameter.descriptor.id].map(parameter.descriptor.clamped)
                ?? parameter.descriptor.defaultValue
            parameter.value = value
            send(value, for: parameter)
        }
    }

    // MARK: Engine-side changes

    /// Called by the poll when `param_generation` or `preset_index` moved:
    /// re-reads every value, and adopts a preset the engine loaded by itself
    /// (MIDI program change).
    func engineParametersChanged(presetIndex: Int32) {
        let changed = syncFromEngine(partValues: selectedPart == .main)
        resyncSelectedPart()
        if presetIndex != lastPresetIndex {
            lastPresetIndex = presetIndex
            if let preset = factoryPresets.first(where: { $0.index == Int(presetIndex) }) {
                let reference = PresetReference(kind: .factory, name: preset.name)
                // A program change loads a whole patch, on Main.
                selectPart(.main)
                syncLayoutsFromEngine()
                syncFromEngine()
                adopt(reference)
                library.recordRecent(reference)
                browser.followLoadedPreset(reference)
                return
            }
        }
        if changed {
            recomputeModified()
            scheduleSave()
        }
    }

    /// Updates `isModified` by comparing every value with the baseline.
    /// Differences below 1/10 000 of a parameter's range are float noise.
    func recomputeModified() {
        guard let baseline, baseline.count == parameters.count else { return }
        var modified = false
        for (parameter, base) in zip(parameters, baseline) {
            let descriptor = parameter.descriptor
            guard !Self.performanceParameterIDs.contains(descriptor.id) else { continue }
            // Shared settings belong to Main, so they do not modify another part.
            if selectedPart != .main, descriptor.isShared { continue }
            if abs(parameter.value - base) > (descriptor.maxValue - descriptor.minValue) * 1e-4 {
                modified = true
                break
            }
        }
        if !modified, let baselineVoicing {
            modified = (voicing.patchVoicing(of: selectedPart) ?? PatchVoicing()) != baselineVoicing
        }
        if modified != isModified { isModified = modified }
    }

    // MARK: User presets

    /// The loaded preset if it is a user preset (only those can be renamed/deleted).
    var currentUserPreset: UserPreset? {
        guard loadedPreset?.kind == .user else { return nil }
        return userPresets.first { $0.name == presetName }
    }

    /// Suggested name for "Save Current As…".
    var suggestedPresetName: String {
        isModified ? "\(presetName) (edited)" : presetName
    }

    /// Saves the whole patch as a user preset (replacing one with the same
    /// name) and makes it Main's loaded preset. Saving with another part
    /// selected still saves the patch, so no layer is ever left behind.
    func saveUserPreset(named rawName: String) {
        endCompare()
        let name = rawName.trimmingCharacters(in: .whitespacesAndNewlines)
        guard !name.isEmpty else { return }
        let origin: String? = switch loadedPreset?.kind {
        case .factory: presetName
        case .user: currentUserPreset?.basedOn ?? presetName
        case nil: nil
        }
        let patches = currentPatches()
        let isLayered = patches.contains { $0.part != .main } || model(of: .main).layout != PartLayout.wholeKeyboard
        let preset = UserPreset(name: name, parameters: mainValues(), basedOn: origin == name ? nil : origin,
                                parts: isLayered ? patches : nil, morph: isLayered ? morph : nil,
                                voicing: voicing.patchVoicing(of: .main))
        if let index = userPresets.firstIndex(where: { $0.name == name }) {
            userPresets[index] = preset
        } else {
            userPresets.append(preset)
        }
        userPresetsChanged()
        let reference = PresetReference(kind: .user, name: name)
        selectPart(.main)
        adopt(reference)
        library.recordRecent(reference)
        browser.followLoadedPreset(reference)
    }

    /// True if `name` can be used to rename `preset` (non-empty, not taken by
    /// another user preset).
    func canRenameUserPreset(_ preset: PresetReference, to rawName: String) -> Bool {
        let name = rawName.trimmingCharacters(in: .whitespacesAndNewlines)
        guard preset.kind == .user, !name.isEmpty else { return false }
        return name == preset.name || !userPresets.contains { $0.name == name }
    }

    /// Renames a user preset, following it in favourites, recents, the loaded
    /// preset and the library selection.
    func renameUserPreset(_ preset: PresetReference, to rawName: String) {
        let name = rawName.trimmingCharacters(in: .whitespacesAndNewlines)
        guard canRenameUserPreset(preset, to: name), name != preset.name,
              let index = userPresets.firstIndex(where: { $0.name == preset.name }) else { return }
        userPresets[index].name = name
        userPresetsChanged()
        let renamed = PresetReference(kind: .user, name: name)
        library.rename(preset, to: renamed)
        if loadedPreset == preset {
            loadedPreset = renamed
            presetName = name
            scheduleSave()
        }
        browser.replaceSelection(preset, with: renamed)
    }

    /// Deletes a user preset. If it was loaded, the current sound stays and
    /// is shown as modified (it no longer matches any saved preset).
    func deleteUserPreset(_ preset: PresetReference) {
        guard preset.kind == .user else { return }
        userPresets.removeAll { $0.name == preset.name }
        userPresetsChanged()
        library.forget(preset)
        if loadedPreset == preset {
            loadedPreset = nil
            baseline = nil
            isModified = true
            scheduleSave()
        }
        browser.revalidateSelection()
    }

    private func userPresetsChanged() {
        userPresets.sort { $0.name.localizedStandardCompare($1.name) == .orderedAscending }
        store.saveUserPresets(userPresets)
        library.rebuild(factory: factoryPresets, user: userPresets)
    }
}
