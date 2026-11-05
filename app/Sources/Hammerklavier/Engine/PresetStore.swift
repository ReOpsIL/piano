import Foundation

/// A user preset: a name plus parameter values keyed by stable parameter id.
///
/// Keying by id (not index) keeps presets valid across engine versions:
/// unknown ids are ignored on load and parameters missing from the preset fall
/// back to their defaults.
struct UserPreset: Codable, Identifiable, Hashable, Sendable {
    var name: String
    var parameters: [String: Float]

    var id: String { name }
}

/// The last-used instrument state, restored at launch.
struct SessionState: Codable, Sendable {
    var presetName: String?
    var isModified: Bool
    var parameters: [String: Float]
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
        } else {
            let base = FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask).first
                ?? URL(fileURLWithPath: NSHomeDirectory()).appendingPathComponent("Library/Application Support")
            self.directory = base.appendingPathComponent("Hammerklavier", isDirectory: true)
        }
    }

    private var presetsURL: URL { directory.appendingPathComponent("UserPresets.json") }
    private var sessionURL: URL { directory.appendingPathComponent("Session.json") }

    func loadUserPresets() -> [UserPreset] {
        read([UserPreset].self, from: presetsURL) ?? []
    }

    func saveUserPresets(_ presets: [UserPreset]) {
        write(presets, to: presetsURL)
    }

    func loadSession() -> SessionState? {
        read(SessionState.self, from: sessionURL)
    }

    func saveSession(_ session: SessionState) {
        write(session, to: sessionURL)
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
