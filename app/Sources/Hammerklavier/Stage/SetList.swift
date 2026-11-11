import Foundation
import Observation

/// One song of a set: a name, the patches it moves through, and the band it is played with.
struct SetSong: Codable, Identifiable, Hashable, Sendable {
    var id = UUID()
    var name: String
    var patches: [PresetReference] = []
    /// The band's settings for this song (style, chart, key, tempo, sounds…), as
    /// `BandModel.settingsSnapshot` takes them, or nil to leave the band as it is.
    var band: Data?
    /// What `band` holds, in words, for the set list to show.
    var bandSummary: String?
}

/// A gig: songs in order.
struct SetList: Codable, Identifiable, Hashable, Sendable {
    var id = UUID()
    var name: String
    var songs: [SetSong] = []
}

/// How a set list is stepped from the instrument. Saved with the lists.
struct StepControl: Codable, Equatable, Sendable {
    /// A MIDI note that steps the set and does not sound.
    var note: Int?
    /// A MIDI controller that steps the set, on each press.
    var controller: Int?
    /// Two quick taps of the sustain pedal step the set. Off by default: it is the only pedal on
    /// the ES120, and fast pedalling could trigger it.
    var doubleTapPedal = false
}

/// Everything in `SetLists.json`.
struct SetListState: Codable, Sendable {
    var lists: [SetList] = []
    var selected: UUID?
    var step = StepControl()
}

/// The set lists and where the player is in the selected one.
///
/// A position is a song and a step within it. Stepping runs through a song's patches and then on
/// to the next song, so one key is enough for a whole gig.
@MainActor
@Observable
final class SetListModel {
    private(set) var lists: [SetList]
    private(set) var selectedID: UUID?
    private(set) var songIndex = 0
    private(set) var stepIndex = 0
    private(set) var step: StepControl

    @ObservationIgnored private let store: PresetStore
    /// Loads a patch. Set by the controller.
    @ObservationIgnored var loadPatch: (PresetReference) -> Void = { _ in }
    /// Called on arriving at a song (not on stepping within one), so its band can be set up.
    @ObservationIgnored var onSongChange: (SetSong) -> Void = { _ in }
    /// Called when the step control changes, so the MIDI thread can follow.
    @ObservationIgnored var onStepControlChange: (StepControl) -> Void = { _ in }

    init(store: PresetStore) {
        self.store = store
        let state = store.loadSetLists()
        lists = state.lists
        selectedID = state.selected ?? state.lists.first?.id
        step = state.step
    }

    var current: SetList? { lists.first { $0.id == selectedID } }
    var songs: [SetSong] { current?.songs ?? [] }
    var song: SetSong? { songs.indices.contains(songIndex) ? songs[songIndex] : nil }
    var hasSteps: Bool { songs.contains { !$0.patches.isEmpty } }

    /// The patch after the current one, for the stage view to show.
    var nextPatch: PresetReference? { position(after: (songIndex, stepIndex), by: 1).flatMap(patch(at:)) }

    // MARK: Moving through the set

    /// Moves `offset` steps through the set and loads the patch there. False at the end of the set.
    @discardableResult
    func advance(by offset: Int) -> Bool {
        guard let next = position(after: (songIndex, stepIndex), by: offset), let reference = patch(at: next) else {
            return false
        }
        let previousSong = songIndex
        (songIndex, stepIndex) = next
        if songIndex != previousSong { arrived() }
        loadPatch(reference)
        return true
    }

    /// Jumps to the first patch of the song `offset` away. False at the ends of the set.
    @discardableResult
    func jumpSong(by offset: Int) -> Bool {
        var index = songIndex + offset
        while songs.indices.contains(index) {
            if let reference = songs[index].patches.first {
                songIndex = index
                stepIndex = 0
                arrived()
                loadPatch(reference)
                return true
            }
            index += offset > 0 ? 1 : -1
        }
        return false
    }

    /// Goes to the song at `index` (from a program change) and loads its first patch. False if
    /// there is no such song or it has no patches.
    @discardableResult
    func selectSong(at index: Int) -> Bool {
        guard songs.indices.contains(index), let reference = songs[index].patches.first else { return false }
        songIndex = index
        stepIndex = 0
        arrived()
        loadPatch(reference)
        return true
    }

    /// Goes straight to a song, from a click.
    func select(song id: UUID, step: Int = 0) {
        guard let index = songs.firstIndex(where: { $0.id == id }) else { return }
        let previousSong = songIndex
        songIndex = index
        stepIndex = step
        if step == 0 || index != previousSong { arrived() }
        if songs[index].patches.indices.contains(step) { loadPatch(songs[index].patches[step]) }
    }

    /// The band to play a song with, or nil to forget it.
    func setBand(_ band: Data?, summary: String?, for id: UUID) {
        editSong(id) { song in
            song.band = band
            song.bandSummary = band == nil ? nil : summary
        }
    }

    private func arrived() {
        if let song { onSongChange(song) }
    }

    /// Walks `offset` steps, skipping songs with no patches.
    private func position(after start: (song: Int, step: Int), by offset: Int) -> (Int, Int)? {
        let flat = songs.enumerated().flatMap { index, song in song.patches.indices.map { (index, $0) } }
        guard !flat.isEmpty else { return nil }
        let here = flat.firstIndex { $0 == start }
        let target: Int
        if let here {
            target = here + offset
        } else {
            target = offset > 0 ? (flat.firstIndex { $0.0 >= start.song } ?? flat.count) : (flat.lastIndex { $0.0 <= start.song } ?? -1)
        }
        return flat.indices.contains(target) ? flat[target] : nil
    }

    private func patch(at position: (Int, Int)) -> PresetReference? {
        guard songs.indices.contains(position.0), songs[position.0].patches.indices.contains(position.1) else { return nil }
        return songs[position.0].patches[position.1]
    }

    // MARK: Editing

    func selectList(_ id: UUID) {
        selectedID = id
        songIndex = 0
        stepIndex = 0
        save()
    }

    func addList(named name: String) {
        let list = SetList(name: name)
        lists.append(list)
        selectList(list.id)
    }

    func renameList(to name: String) { editList { $0.name = name } }

    func deleteList() {
        lists.removeAll { $0.id == selectedID }
        selectedID = lists.first?.id
        songIndex = 0
        stepIndex = 0
        save()
    }

    func addSong(named name: String, first patch: PresetReference?) {
        if lists.isEmpty { addList(named: "My Set") }
        editList { $0.songs.append(SetSong(name: name, patches: patch.map { [$0] } ?? [])) }
    }

    func renameSong(_ id: UUID, to name: String) { editSong(id) { $0.name = name } }

    func deleteSong(_ id: UUID) {
        editList { $0.songs.removeAll { $0.id == id } }
        songIndex = min(songIndex, max(0, songs.count - 1))
        stepIndex = 0
    }

    func moveSong(_ id: UUID, by offset: Int) {
        editList { list in
            guard let from = list.songs.firstIndex(where: { $0.id == id }) else { return }
            let to = from + offset
            guard list.songs.indices.contains(to) else { return }
            list.songs.swapAt(from, to)
        }
    }

    func addPatch(_ reference: PresetReference, to id: UUID) { editSong(id) { $0.patches.append(reference) } }

    func removePatch(at index: Int, from id: UUID) {
        editSong(id) { song in
            if song.patches.indices.contains(index) { song.patches.remove(at: index) }
        }
    }

    func setStep(_ control: StepControl) {
        step = control
        onStepControlChange(control)
        save()
    }

    private func editSong(_ id: UUID, _ change: (inout SetSong) -> Void) {
        editList { list in
            guard let index = list.songs.firstIndex(where: { $0.id == id }) else { return }
            change(&list.songs[index])
        }
    }

    private func editList(_ change: (inout SetList) -> Void) {
        guard let index = lists.firstIndex(where: { $0.id == selectedID }) else { return }
        change(&lists[index])
        save()
    }

    private func save() {
        store.saveSetLists(SetListState(lists: lists, selected: selectedID, step: step))
    }
}
