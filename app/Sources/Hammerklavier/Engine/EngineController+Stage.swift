import Foundation
import PianoEngine

/// Playing from the stage: macros, stepping through a set, and the stage view.
extension EngineController {
    // MARK: Macros

    /// The macros of the instrument being edited.
    var macros: [MacroDefinition] { MacroLibrary.macros(for: instrument) }

    /// The parameters the lit macro moves, so their knobs can show it.
    var litMacroTargets: Set<String> {
        guard let index = litMacro, macros.indices.contains(index) else { return [] }
        return Set(macros[index].targets.map(\.id))
    }

    /// Remembers where the parameters stand as a drag on macro `index` begins.
    func beginMacro(_ index: Int) {
        let definition = macros[index]
        let targets = definition.targets.compactMap { target -> (ParameterState, Double, Double)? in
            guard let parameter = parameters.first(where: { $0.descriptor.id == target.id }),
                  !parameter.descriptor.requiresRebuild else { return nil }
            return (parameter, parameter.descriptor.normalized(parameter.value), target.amount)
        }
        macroDrag = MacroDrag(startPosition: macroPositions[index], start: targets)
    }

    /// Moves macro `index` to `position` (0...1, 0.5 being the patch as saved).
    func setMacro(_ index: Int, to position: Float) {
        guard let drag = macroDrag else { return }
        let clamped = min(max(position, 0), 1)
        macroPositions[index] = clamped
        let travel = 2 * Double(clamped - drag.startPosition)
        for target in drag.start {
            let moved = min(max(target.position + travel * target.amount, 0), 1)
            setValue(target.parameter.descriptor.value(fromNormalized: moved), for: target.parameter)
        }
    }

    func endMacro() { macroDrag = nil }

    /// Puts a macro back, and with it what it moved.
    func resetMacro(_ index: Int) {
        beginMacro(index)
        setMacro(index, to: 0.5)
        endMacro()
    }

    /// A new sound starts with its macros centred.
    func centreMacros(to saved: [Float]? = nil) {
        let positions = saved ?? []
        macroPositions = positions.count == MacroLibrary.count ? positions : Array(repeating: 0.5, count: MacroLibrary.count)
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
