import Foundation

/// Everything the player made, in one file and back: the insurance for a laptop that dies the day
/// before a gig.
///
/// A backup holds the files in the app's support folder (patches, favourites, set lists, macro
/// sets, My Charts, the session and the assistant's conversation), the takes' MIDI, patch and
/// arrangement files, and the settings kept in the app's defaults (kept Dream pieces, the band,
/// practice, the keyboard's touch, the theme). Takes' audio is left out: it can run to gigabytes and
/// already sits in ~/Music. The assistant's key is in the Keychain and never leaves it.
///
/// Restoring replaces those files and settings. It is applied at the next launch, before anything
/// reads them (`applyPendingRestore`), because the running app saves its state as it quits and
/// would write over what was restored. What was there before is first kept as a backup of its own
/// in the support folder's Backups.
struct Backup: Codable, Sendable {
    static let fileExtension = "hkbackup"
    static let format = "hammerklavier-backup"
    static let version = 1

    /// Settings in the app's defaults that a player would miss. The output device and window
    /// positions belong to the machine, so they stay out.
    static let defaultsKeys = [
        "dreamSettings", "dreamPieces", "backingBand.v2", "compLesson", "practiceSettings",
        "keyboardTouch", "followsProgramChanges", "secondKeyboard", "theme", "playsPreviewNotes", "scoreShown",
        "scoreScale", "scoreHighContrast", "showsChord", "showsSpectrum", "bandPracticeOpen",
        "fretboardMode", "fretboardTuning", "fretboardLeftHanded", "fretboardFrets", "audioBufferFrames",
        "keypadStyle", "accordionSystem", "accordionRows",
    ]
    /// Take files small enough to keep: the performance, its patch and its arrangement.
    static let takeExtensions: Set<String> = ["mid", "hkpatch", "hktake"]
    /// Files larger than this are not backed up (nothing the app writes comes near it).
    private static let largestFile = 32 << 20
    /// The support folder's own backups, kept out of new ones.
    static let backupsFolder = "Backups"
    private static let pendingName = "Pending Restore." + fileExtension

    var format = Backup.format
    var version = Backup.version
    var created: Date
    /// Files of the support folder, by path relative to it.
    var support: [String: Data]
    /// Take files, by path relative to the takes folder.
    var takes: [String: Data]
    /// The kept defaults, as a property list.
    var defaults: Data

    enum BackupError: LocalizedError {
        case notABackup
        case newerVersion

        var errorDescription: String? {
            switch self {
            case .notABackup: "This file is not a Hammerklavier backup."
            case .newerVersion: "This backup was made by a newer Hammerklavier. Update the app to restore it."
            }
        }
    }

    /// Gathers everything from the given places.
    static func make(supportDirectory: URL, takesDirectory: URL, defaults: UserDefaults,
                     now: Date = Date()) throws -> Backup {
        let support = try files(in: supportDirectory) { path in
            path.split(separator: "/").first.map(String.init) != backupsFolder
                && !path.hasSuffix("." + fileExtension)
        }
        let takes = try files(in: takesDirectory) { takeExtensions.contains(($0 as NSString).pathExtension.lowercased()) }
        var kept: [String: Any] = [:]
        for key in defaultsKeys {
            if let value = defaults.object(forKey: key) { kept[key] = value }
        }
        let plist = try PropertyListSerialization.data(fromPropertyList: kept, format: .binary, options: 0)
        return Backup(created: now, support: support, takes: takes, defaults: plist)
    }

    /// Reads a backup file, checking it is one this app can restore.
    static func read(from url: URL) throws -> Backup {
        let data = try Data(contentsOf: url)
        guard let backup = try? JSONDecoder.backup.decode(Backup.self, from: data), backup.format == format else {
            throw BackupError.notABackup
        }
        guard backup.version <= version else { throw BackupError.newerVersion }
        return backup
    }

    func write(to url: URL) throws {
        try JSONEncoder.backup.encode(self).write(to: url, options: .atomic)
    }

    /// Puts everything back. Files and settings in the backup replace the ones there; anything
    /// the backup does not hold is left alone. A take already there is never written over.
    func restore(supportDirectory: URL, takesDirectory: URL, defaults: UserDefaults) throws {
        try Self.write(support, into: supportDirectory, replacing: true)
        try Self.write(takes, into: takesDirectory, replacing: false)
        if let kept = try PropertyListSerialization.propertyList(from: self.defaults, format: nil) as? [String: Any] {
            for key in Self.defaultsKeys where kept[key] != nil {
                defaults.set(kept[key], forKey: key)
            }
        }
    }

    // MARK: Restoring at launch

    /// Where a restore waits for the next launch.
    static func pendingURL(supportDirectory: URL) -> URL {
        supportDirectory.appendingPathComponent(pendingName)
    }

    /// Queues `backup` to be restored at the next launch.
    static func scheduleRestore(of url: URL, supportDirectory: URL) throws {
        _ = try read(from: url)
        try FileManager.default.createDirectory(at: supportDirectory, withIntermediateDirectories: true)
        let pending = pendingURL(supportDirectory: supportDirectory)
        try? FileManager.default.removeItem(at: pending)
        try FileManager.default.copyItem(at: url, to: pending)
    }

    /// Restores a queued backup, if there is one, keeping what was there first. Call before
    /// anything reads the support folder or the defaults. Returns the backup's date when one was
    /// restored.
    @discardableResult
    static func applyPendingRestore(supportDirectory: URL, takesDirectory: URL,
                                    defaults: UserDefaults, now: Date = Date()) -> Date? {
        let pending = pendingURL(supportDirectory: supportDirectory)
        guard FileManager.default.fileExists(atPath: pending.path) else { return nil }
        defer { try? FileManager.default.removeItem(at: pending) }
        guard let backup = try? read(from: pending) else { return nil }
        let safety = supportDirectory.appendingPathComponent(backupsFolder, isDirectory: true)
        if let current = try? make(supportDirectory: supportDirectory, takesDirectory: takesDirectory,
                                   defaults: defaults, now: now) {
            try? FileManager.default.createDirectory(at: safety, withIntermediateDirectories: true)
            try? current.write(to: safety.appendingPathComponent("Before Restore \(stamp(now)).\(fileExtension)"))
        }
        guard (try? backup.restore(supportDirectory: supportDirectory, takesDirectory: takesDirectory,
                                   defaults: defaults)) != nil else { return nil }
        return backup.created
    }

    /// A name for a new backup: "Hammerklavier Backup 2026-11-11".
    static func suggestedName(_ date: Date = Date()) -> String {
        "Hammerklavier Backup \(stamp(date, time: false)).\(fileExtension)"
    }

    // MARK: Private

    private static func stamp(_ date: Date, time: Bool = true) -> String {
        let formatter = DateFormatter()
        formatter.locale = Locale(identifier: "en_US_POSIX")
        formatter.dateFormat = time ? "yyyy-MM-dd HH.mm.ss" : "yyyy-MM-dd"
        return formatter.string(from: date)
    }

    /// Every regular file under `root` that `include` accepts, by relative path.
    private static func files(in root: URL, include: (String) -> Bool) throws -> [String: Data] {
        let root = root.standardizedFileURL.resolvingSymlinksInPath()
        guard let walker = FileManager.default.enumerator(at: root, includingPropertiesForKeys: [.isRegularFileKey, .fileSizeKey],
                                                          options: [.skipsHiddenFiles]) else { return [:] }
        var result: [String: Data] = [:]
        let base = root.path.hasSuffix("/") ? root.path : root.path + "/"
        for case let url as URL in walker {
            let values = try url.resourceValues(forKeys: [.isRegularFileKey, .fileSizeKey])
            guard values.isRegularFile == true, (values.fileSize ?? 0) <= largestFile else { continue }
            let full = url.standardizedFileURL.resolvingSymlinksInPath().path
            guard full.hasPrefix(base) else { continue }
            let path = String(full.dropFirst(base.count))
            guard include(path) else { continue }
            result[path] = try Data(contentsOf: url)
        }
        return result
    }

    /// Writes files under `root`, refusing any path that would leave it.
    private static func write(_ files: [String: Data], into root: URL, replacing: Bool) throws {
        let root = root.standardizedFileURL
        for (path, data) in files {
            let target = root.appendingPathComponent(path).standardizedFileURL
            guard target.path.hasPrefix(root.path + "/") else { continue }
            if !replacing, FileManager.default.fileExists(atPath: target.path) { continue }
            try FileManager.default.createDirectory(at: target.deletingLastPathComponent(), withIntermediateDirectories: true)
            try data.write(to: target, options: .atomic)
        }
    }
}

private extension JSONEncoder {
    static var backup: JSONEncoder {
        let encoder = JSONEncoder()
        encoder.dateEncodingStrategy = .iso8601
        encoder.outputFormatting = [.sortedKeys]
        return encoder
    }
}

private extension JSONDecoder {
    static var backup: JSONDecoder {
        let decoder = JSONDecoder()
        decoder.dateDecodingStrategy = .iso8601
        return decoder
    }
}
