import Foundation
import Testing
@testable import Hammerklavier

@Suite struct BackupTests {
    private struct Place {
        let support: URL
        let takes: URL
        let defaults: UserDefaults

        init() throws {
            let root = FileManager.default.temporaryDirectory.appendingPathComponent(UUID().uuidString)
            support = root.appendingPathComponent("Support", isDirectory: true)
            takes = root.appendingPathComponent("Takes", isDirectory: true)
            try FileManager.default.createDirectory(at: support, withIntermediateDirectories: true)
            try FileManager.default.createDirectory(at: takes, withIntermediateDirectories: true)
            defaults = try #require(UserDefaults(suiteName: "BackupTests." + UUID().uuidString))
        }

        func put(_ text: String, _ path: String, in folder: URL) throws {
            let url = folder.appendingPathComponent(path)
            try FileManager.default.createDirectory(at: url.deletingLastPathComponent(), withIntermediateDirectories: true)
            try Data(text.utf8).write(to: url)
        }

        func text(_ path: String, in folder: URL) -> String? {
            (try? Data(contentsOf: folder.appendingPathComponent(path))).map { String(decoding: $0, as: UTF8.self) }
        }
    }

    @Test func aBackupTravelsToAnotherMac() throws {
        let old = try Place()
        try old.put("[my patches]", "UserPresets.json", in: old.support)
        try old.put("[my sets]", "SetLists.json", in: old.support)
        try old.put("[chat]", "Assistant/Conversation.json", in: old.support)
        try old.put("[earlier]", "Backups/Before Restore.hkbackup", in: old.support)
        try old.put("MThd", "Take 1.mid", in: old.takes)
        try old.put("{}", "Take 1.hkpatch", in: old.takes)
        try old.put("RIFF", "Take 1.wav", in: old.takes)
        old.defaults.set(Data([1, 2, 3]), forKey: "dreamPieces")
        old.defaults.set("walnut", forKey: "theme")
        old.defaults.set("some-interface", forKey: "audioOutputDevice")

        let file = old.support.deletingLastPathComponent().appendingPathComponent("b.hkbackup")
        let made = try Backup.make(supportDirectory: old.support, takesDirectory: old.takes, defaults: old.defaults)
        try made.write(to: file)
        #expect(made.support.keys.sorted() == ["Assistant/Conversation.json", "SetLists.json", "UserPresets.json"])
        #expect(made.takes.keys.sorted() == ["Take 1.hkpatch", "Take 1.mid"], "audio stays in Music")

        let new = try Place()
        try new.put("MThd mine", "Take 1.mid", in: new.takes)
        try Backup.read(from: file).restore(supportDirectory: new.support, takesDirectory: new.takes,
                                            defaults: new.defaults)
        #expect(new.text("UserPresets.json", in: new.support) == "[my patches]")
        #expect(new.text("Assistant/Conversation.json", in: new.support) == "[chat]")
        #expect(new.text("Take 1.mid", in: new.takes) == "MThd mine", "a take already there is kept")
        #expect(new.text("Take 1.hkpatch", in: new.takes) == "{}")
        #expect(new.defaults.data(forKey: "dreamPieces") == Data([1, 2, 3]))
        #expect(new.defaults.string(forKey: "theme") == "walnut")
        #expect(new.defaults.string(forKey: "audioOutputDevice") == nil, "the output device belongs to the Mac")
    }

    @Test func aRestoreWaitsForLaunchAndKeepsWhatWasThere() throws {
        let place = try Place()
        try place.put("[backed up]", "UserPresets.json", in: place.support)
        let file = place.support.deletingLastPathComponent().appendingPathComponent("b.hkbackup")
        try Backup.make(supportDirectory: place.support, takesDirectory: place.takes, defaults: place.defaults)
            .write(to: file)
        try place.put("[edited since]", "UserPresets.json", in: place.support)

        try Backup.scheduleRestore(of: file, supportDirectory: place.support)
        #expect(place.text("UserPresets.json", in: place.support) == "[edited since]", "nothing changes until launch")
        let restored = Backup.applyPendingRestore(supportDirectory: place.support, takesDirectory: place.takes,
                                                  defaults: place.defaults)
        #expect(restored != nil)
        #expect(place.text("UserPresets.json", in: place.support) == "[backed up]")
        #expect(!FileManager.default.fileExists(atPath: Backup.pendingURL(supportDirectory: place.support).path))

        let safety = place.support.appendingPathComponent(Backup.backupsFolder)
        let kept = try FileManager.default.contentsOfDirectory(at: safety, includingPropertiesForKeys: nil)
        #expect(kept.count == 1)
        let before = try Backup.read(from: try #require(kept.first))
        #expect(before.support["UserPresets.json"] == Data("[edited since]".utf8))
        #expect(Backup.applyPendingRestore(supportDirectory: place.support, takesDirectory: place.takes,
                                           defaults: place.defaults) == nil, "only once")
    }

    @Test func aFileThatIsNotABackupIsRefused() throws {
        let place = try Place()
        try place.put("{\"hello\": 1}", "x.hkbackup", in: place.support)
        #expect(throws: Backup.BackupError.self) {
            try Backup.read(from: place.support.appendingPathComponent("x.hkbackup"))
        }
    }

    @Test func aRestoreCannotWriteOutsideItsFolders() throws {
        let place = try Place()
        var backup = try Backup.make(supportDirectory: place.support, takesDirectory: place.takes, defaults: place.defaults)
        backup.support["../escaped.json"] = Data("x".utf8)
        try backup.restore(supportDirectory: place.support, takesDirectory: place.takes, defaults: place.defaults)
        let outside = place.support.deletingLastPathComponent().appendingPathComponent("escaped.json")
        #expect(!FileManager.default.fileExists(atPath: outside.path))
    }
}
