import Foundation
import PianoEngine

/// Playing from the stage: macros, stepping through a set, and the stage view.
extension EngineController {
    // MARK: Macros

    /// The sliders of the instrument being edited: the player's, or its Default set.
    var macroBanks: MacroBanks {
        macroState.working[instrument.rawValue] ?? MacroLibrary.defaultBanks(for: instrument)
    }

    /// The pages of the instrument being edited that carry sliders.
    var macroPages: [ParameterPage] { MacroLibrary.pages(for: instrument) }

    /// The four sliders of a page.
    func macros(on page: ParameterPage) -> [MacroDefinition] { macroBanks[page] }

    /// Where a slider stands, 0...1, the centre being the patch as saved.
    func macroPosition(_ slot: MacroSlot) -> Float {
        let positions = macroPositions[slot.page.rawValue] ?? []
        return positions.indices.contains(slot.index) ? positions[slot.index] : 0.5
    }

    private func setMacroPosition(_ position: Float, _ slot: MacroSlot) {
        var positions = macroPositions[slot.page.rawValue] ?? []
        if positions.count < MacroLibrary.count {
            positions += Array(repeating: 0.5, count: MacroLibrary.count - positions.count)
        }
        positions[slot.index] = position
        macroPositions[slot.page.rawValue] = positions
    }

    /// The parameters the lit macro moves, so their knobs can show it.
    var litMacroTargets: Set<String> {
        guard let slot = litMacro else { return [] }
        return Set(macros(on: slot.page)[slot.index].targets.map(\.id))
    }

    /// Remembers where the parameters stand as a drag on a macro begins.
    func beginMacro(_ slot: MacroSlot) {
        let definition = macros(on: slot.page)[slot.index]
        let targets = definition.targets.compactMap { target -> (ParameterState, Double, Double)? in
            guard let parameter = parameters.first(where: { $0.descriptor.id == target.id }),
                  !parameter.descriptor.requiresRebuild else { return nil }
            return (parameter, parameter.descriptor.normalized(parameter.value), target.amount)
        }
        macroDrag = MacroDrag(slot: slot, startPosition: macroPosition(slot), start: targets)
    }

    /// Moves the macro being dragged to `position` (0...1, 0.5 being the patch as saved). The knobs
    /// it moves go up or down from where they were by their share of the travel, never past the
    /// ends of their range.
    func setMacro(_ slot: MacroSlot, to position: Float) {
        guard let drag = macroDrag, drag.slot == slot else { return }
        let clamped = min(max(position, 0), 1)
        setMacroPosition(clamped, slot)
        let travel = 2 * Double(clamped - drag.startPosition)
        for target in drag.start {
            let moved = min(max(target.position + travel * target.amount, 0), 1)
            setValue(target.parameter.descriptor.value(fromNormalized: moved), for: target.parameter)
        }
    }

    func endMacro() { macroDrag = nil }

    /// Moves a macro in one step, as the wheel and the arrow keys do.
    func moveMacro(_ slot: MacroSlot, to position: Float) {
        beginMacro(slot)
        setMacro(slot, to: position)
        endMacro()
    }

    /// Puts a macro back, and with it what it moved.
    func resetMacro(_ slot: MacroSlot) { moveMacro(slot, to: 0.5) }

    /// A new sound, or another part, starts with its macros centred: the centre is that sound.
    func centreMacros(to saved: [String: [Float]]? = nil) {
        macroPositions = saved ?? [:]
    }

    // MARK: Connecting knobs

    /// True if `parameterID` can be connected to a slider on `page`: a knob on that page that
    /// answers while playing.
    func canConnect(_ parameterID: String, on page: ParameterPage) -> Bool {
        guard let parameter = parameters.first(where: { $0.descriptor.id == parameterID }) else { return false }
        let descriptor = parameter.descriptor
        return descriptor.kind == .knob && !descriptor.requiresRebuild
            && ParameterPage.of(group: descriptor.group) == page
    }

    /// Connects a knob to a slider, a quarter of its range each way.
    func connectMacro(_ slot: MacroSlot, to parameterID: String) {
        guard canConnect(parameterID, on: slot.page),
              !macros(on: slot.page)[slot.index].targets.contains(where: { $0.id == parameterID }) else { return }
        editMacro(slot, recentring: true) {
            $0.targets.append(MacroTarget(id: parameterID, amount: MacroTarget.defaultAmount))
        }
    }

    func disconnectMacro(_ slot: MacroSlot, from parameterID: String) {
        editMacro(slot, recentring: true) { $0.targets.removeAll { $0.id == parameterID } }
    }

    /// How far, and which way, the slider moves one of its knobs (-1...1 of the knob's range).
    func setMacroAmount(_ slot: MacroSlot, of parameterID: String, to amount: Double) {
        editMacro(slot, recentring: true) { definition in
            guard let index = definition.targets.firstIndex(where: { $0.id == parameterID }) else { return }
            definition.targets[index].amount = min(max(amount, -1), 1)
        }
    }

    func renameMacro(_ slot: MacroSlot, to name: String) {
        let trimmed = name.trimmingCharacters(in: .whitespacesAndNewlines)
        guard !trimmed.isEmpty else { return }
        editMacro(slot, recentring: false) { $0.name = String(trimmed.prefix(18)) }
    }

    func clearMacro(_ slot: MacroSlot) {
        editMacro(slot, recentring: true) { $0 = .empty(slot.index + 1) }
    }

    /// Changes one slider of the working set. A change to what it moves makes the knobs as they now
    /// stand its new centre, so returning the slider never moves them by the wrong amounts.
    private func editMacro(_ slot: MacroSlot, recentring: Bool, _ change: (inout MacroDefinition) -> Void) {
        if recentring { setMacroPosition(0.5, slot) }
        var banks = macroBanks
        var bank = banks[slot.page]
        change(&bank[slot.index])
        banks[slot.page] = bank
        macroState.working[instrument.rawValue] = banks
        saveMacroState()
    }

    // MARK: Sets of sliders

    /// The saved sets of the instrument being edited, by name.
    var macroSets: [MacroSet] {
        macroState.sets.filter { $0.instrument == instrument.rawValue }
            .sorted { $0.name.localizedStandardCompare($1.name) == .orderedAscending }
    }

    /// The set last loaded or saved for this instrument; nil for Default.
    var activeMacroSetName: String? { macroState.active[instrument.rawValue] }

    /// True when the sliders differ from the set they came from.
    var isMacroSetEdited: Bool {
        let source = activeMacroSetName.flatMap { name in macroSets.first { $0.name == name }?.banks }
            ?? MacroLibrary.defaultBanks(for: instrument)
        return Self.normalized(macroBanks, for: instrument) != Self.normalized(source, for: instrument)
    }

    /// Saves the sliders, their connections and where they stand, under a name. A set of the same
    /// name for this instrument is replaced.
    func saveMacroSet(named name: String) {
        let trimmed = name.trimmingCharacters(in: .whitespacesAndNewlines)
        guard !trimmed.isEmpty else { return }
        let set = MacroSet(name: trimmed, instrument: instrument.rawValue, banks: macroBanks, positions: macroPositions)
        macroState.sets.removeAll { $0.id == set.id }
        macroState.sets.append(set)
        macroState.active[instrument.rawValue] = trimmed
        saveMacroState()
    }

    /// Loads a saved set, or the Default set with nil. The knobs first go back to the patch, then the
    /// set's sliders move them by where they stood when it was saved.
    func loadMacroSet(_ name: String?) {
        let set = name.flatMap { name in macroSets.first { $0.name == name } }
        for page in macroPages {
            for index in 0..<MacroLibrary.count where macroPosition(MacroSlot(page: page, index: index)) != 0.5 {
                resetMacro(MacroSlot(page: page, index: index))
            }
        }
        macroPositions = [:]
        macroState.working[instrument.rawValue] = set?.banks
        macroState.active[instrument.rawValue] = set?.name
        for (pageName, positions) in set?.positions ?? [:] {
            guard let page = ParameterPage(rawValue: pageName) else { continue }
            for (index, position) in positions.prefix(MacroLibrary.count).enumerated() where position != 0.5 {
                moveMacro(MacroSlot(page: page, index: index), to: position)
            }
        }
        saveMacroState()
    }

    func deleteMacroSet(_ name: String) {
        macroState.sets.removeAll { $0.instrument == instrument.rawValue && $0.name == name }
        if activeMacroSetName == name { macroState.active[instrument.rawValue] = nil }
        saveMacroState()
    }

    func saveMacroState() { store.saveMacroSets(macroState) }

    /// The banks with every page of the instrument filled in, so a missing page and a page of
    /// empty sliders compare equal.
    private static func normalized(_ banks: MacroBanks, for instrument: Instrument) -> [[MacroDefinition]] {
        MacroLibrary.pages(for: instrument).map { banks[$0] }
    }

    // MARK: Tempo and looping

    /// Sets the tempo from the taps of the last two seconds or so.
    func tapTempo() {
        let now = Date()
        tapTimes = tapTimes.filter { now.timeIntervalSince($0) < Self.tapMemory } + [now]
        tapTimes = Array(tapTimes.suffix(Self.tapsKept))
        guard tapTimes.count >= 2, let first = tapTimes.first else { return }
        let beat = now.timeIntervalSince(first) / Double(tapTimes.count - 1)
        setTempo(Float(60 / beat))
    }

    private static var tapMemory: TimeInterval { 2.5 }
    private static var tapsKept: Int { 6 }

    func loopNext() { currentEngine?.loopCommand(HK_LOOP_NEXT) }
    func loopStop() { currentEngine?.loopCommand(HK_LOOP_STOP) }
    func loopClear() { currentEngine?.loopCommand(HK_LOOP_CLEAR) }

    // MARK: Stepping

    /// Next or previous patch: through the set list, or the favourites if there is no set.
    func stepSet(by offset: Int) {
        if setLists.hasSteps {
            setLists.advance(by: offset)
        } else {
            stepFavorites(by: offset)
        }
    }

    /// A program change from the keyboard: program 1 (sent as 0) is the first song of the open
    /// set, or with no set the first favourite. Out of range does nothing, as a gig needs.
    func selectProgram(_ program: Int) {
        if setLists.hasSteps {
            setLists.selectSong(at: program)
            return
        }
        let items = favoriteItems
        guard items.indices.contains(program) else { return }
        load(items[program])
    }

    /// Up and down: the next or previous song. Does nothing without a set.
    func stepSong(by offset: Int) {
        setLists.jumpSong(by: offset)
    }

    /// The favourites, in library order.
    var favoriteItems: [LibraryItem] {
        library.items.filter { library.isFavorite($0.reference) }
    }

    private func stepFavorites(by offset: Int) {
        let items = favoriteItems
        guard !items.isEmpty else { return }
        let here = items.firstIndex { $0.reference == loadedPreset }
        let next = here.map { ($0 + offset + items.count) % items.count } ?? 0
        load(items[next])
    }

    /// Loads a patch a set list names, on Main. A patch that was deleted is skipped over quietly:
    /// the worst moment to show a dialog is in the middle of a song.
    func loadSetPatch(_ reference: PresetReference) {
        guard let item = library.item(for: reference) else { return }
        if selectedPart != .main { selectPart(.main) }
        load(item, recordsRecent: false)
    }

    /// What the stage view shows as coming next.
    var nextPatchName: String? {
        if setLists.hasSteps { return setLists.nextPatch?.name }
        let items = favoriteItems
        guard items.count > 1 else { return nil }
        let here = items.firstIndex { $0.reference == loadedPreset } ?? -1
        return items[(here + 1) % items.count].name
    }
}
