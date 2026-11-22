import Foundation
import Voicing

/// A user preset: a name plus parameter values keyed by stable parameter id.
///
/// Keying by id (not index) keeps presets valid across engine versions:
/// unknown ids are ignored on load and parameters missing from the preset fall
/// back to their defaults.
struct UserPreset: Codable, Identifiable, Hashable, Sendable {
    var name: String
    var parameters: [String: Float]
    /// Name of the preset this one was saved from (shown in the library).
    /// Optional so files written before it existed still decode.
    var basedOn: String?
    /// The other parts of a layered patch, and Main's layout. `parameters`
    /// holds Main's sound. Absent in files from before parts existed.
    var parts: [PartPatch]?
    /// Main/Coupled balance of a layered patch.
    var morph: Float?
    /// Where the four macros stood, in files from before each page had its own. Read and ignored:
    /// a patch loads with its sliders centred, the values they moved being in `parameters`.
    var macros: [Float]?
    /// Main's per-key voicing (acoustic piano). Absent in files from before voicing, and when
    /// Main has none.
    var voicing: PatchVoicing?

    var id: String { name }
}

/// The last-used instrument state, restored at launch.
///
/// `presetKind` and `baseline` were added later and are optional, so older
/// session files still load (they just cannot compute the "modified" state
/// exactly until the next preset load).
struct SessionState: Codable, Sendable {
    var presetName: String?
    var isModified: Bool
    var parameters: [String: Float]
    /// Whether `presetName` is a factory or user preset.
    var presetKind: PresetKind?
    /// Parameter values as loaded from the preset, to tell whether the current
    /// values differ from it.
    var baseline: [String: Float]?
    /// The layered patch being played. Absent in older session files.
    var parts: [PartPatch]?
    var morph: Float?
    var morphGlideTime: Double?
    /// The four macros, in files from before each page had its own. Ignored.
    var macros: [Float]?
    var takeFormats: TakeFormats?
    /// Where each page's sliders stand, by page name.
    var macroPages: [String: [Float]]?
}

/// Library favourites and recently used presets.
struct LibraryState: Codable, Sendable {
    var favorites: [PresetReference] = []
    /// Most recent first.
    var recents: [PresetReference] = []

    private enum CodingKeys: String, CodingKey { case favorites, recents }

    init(favorites: [PresetReference] = [], recents: [PresetReference] = []) {
        self.favorites = favorites
        self.recents = recents
    }

    /// Lenient: unreadable entries (or a missing array) are skipped rather
    /// than failing the whole file.
    init(from decoder: any Decoder) throws {
        let container = try decoder.container(keyedBy: CodingKeys.self)
        favorites = ((try? container.decode([LenientPresetReference].self, forKey: .favorites)) ?? []).compactMap(\.value)
        recents = ((try? container.decode([LenientPresetReference].self, forKey: .recents)) ?? []).compactMap(\.value)
    }
}

/// Reads and writes JSON files in `~/Library/Application Support/Hammerklavier/`.
///
/// The files are tiny, so plain synchronous `Data` I/O on the main actor is
/// fine; writes are atomic so a crash mid-save cannot corrupt them. Failures
/// are reported but never fatal — the app falls back to defaults.
struct PresetStore: Sendable {
    let directory: URL

    init(directory: URL? = nil) {
        if let directory {
            self.directory = directory
        } else if let override = DebugLaunchOptions.supportDirectory {
            self.directory = override
        } else {
            let base = FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask).first
                ?? URL(fileURLWithPath: NSHomeDirectory()).appendingPathComponent("Library/Application Support")
            self.directory = base.appendingPathComponent("Hammerklavier", isDirectory: true)
        }
    }

    private var presetsURL: URL { directory.appendingPathComponent("UserPresets.json") }
    private var sessionURL: URL { directory.appendingPathComponent("Session.json") }
    private var libraryURL: URL { directory.appendingPathComponent("Library.json") }
    private var setListsURL: URL { directory.appendingPathComponent("SetLists.json") }
    private var macroSetsURL: URL { directory.appendingPathComponent("MacroSets.json") }

    func loadUserPresets() -> [UserPreset] {
        (read([UserPreset].self, from: presetsURL) ?? []).map { preset in
            var preset = preset
            preset.parameters = Self.withoutOldNoiseDefaults(preset.parameters)
            preset.parts = preset.parts.map(Self.withoutOldNoiseDefaults)
            return preset
        }
    }

    func saveUserPresets(_ presets: [UserPreset]) {
        write(presets, to: presetsURL)
    }

    func loadSession() -> SessionState? {
        guard var session = read(SessionState.self, from: sessionURL) else { return nil }
        session.parameters = Self.withoutOldNoiseDefaults(session.parameters)
        session.baseline = session.baseline.map(Self.withoutOldNoiseDefaults)
        session.parts = session.parts.map(Self.withoutOldNoiseDefaults)
        return session
    }

    func saveSession(_ session: SessionState) {
        write(session, to: sessionURL)
    }

    func loadLibrary() -> LibraryState {
        read(LibraryState.self, from: libraryURL) ?? LibraryState()
    }

    func saveLibrary(_ library: LibraryState) {
        write(library, to: libraryURL)
    }

    func loadSetLists() -> SetListState {
        read(SetListState.self, from: setListsURL) ?? SetListState()
    }

    func saveSetLists(_ state: SetListState) {
        write(state, to: setListsURL)
    }

    func loadMacroSets() -> MacroSetState {
        read(MacroSetState.self, from: macroSetsURL) ?? MacroSetState()
    }

    func saveMacroSets(_ state: MacroSetState) {
        write(state, to: macroSetsURL)
    }

    /// Action noises became opt-in with the case controls. Files older than those hold the old
    /// "on" default rather than a choice, so that value is dropped and the new default applies.
    private static func withoutOldNoiseDefaults(_ parameters: [String: Float]) -> [String: Float] {
        guard parameters["case_level"] == nil else { return parameters }
        return parameters.filter { $0.key != "pedal_noise" && $0.key != "hammer_noise" }
    }

    private static func withoutOldNoiseDefaults(_ patches: [PartPatch]) -> [PartPatch] {
        patches.map { patch in
            var patch = patch
            patch.parameters = withoutOldNoiseDefaults(patch.parameters)
            return patch
        }
    }

    private func read<T: Decodable>(_ type: T.Type, from url: URL) -> T? {
        guard let data = try? Data(contentsOf: url) else { return nil }
        do {
            return try JSONDecoder().decode(type, from: data)
        } catch {
            NSLog("Hammerklavier: ignoring unreadable %@: %@", url.lastPathComponent, String(describing: error))
            return nil
        }
    }

    private func write<T: Encodable>(_ value: T, to url: URL) {
        do {
            try FileManager.default.createDirectory(at: directory, withIntermediateDirectories: true)
            let encoder = JSONEncoder()
            encoder.outputFormatting = [.prettyPrinted, .sortedKeys]
            try encoder.encode(value).write(to: url, options: .atomic)
        } catch {
            NSLog("Hammerklavier: failed to write %@: %@", url.lastPathComponent, String(describing: error))
        }
    }
}
