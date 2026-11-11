import AppKit
import UniformTypeIdentifiers

/// Backing up everything the player made, and restoring it (see `Backup`).
extension EngineController {
    /// Asks where to save, then writes a backup of everything the player made.
    func backUpEverything() {
        let panel = NSSavePanel()
        panel.title = "Back Up Everything"
        panel.message = "Your patches, set lists, macro sets, charts, kept dreams, settings and takes' MIDI. Takes' audio stays in your Music folder."
        panel.nameFieldStringValue = Backup.suggestedName()
        panel.allowedContentTypes = [Self.backupType]
        guard panel.runModal() == .OK, let url = panel.url else { return }
        saveSessionNow()
        do {
            let backup = try Backup.make(supportDirectory: store.directory, takesDirectory: Self.takesDirectory,
                                         defaults: .standard)
            try backup.write(to: url)
        } catch {
            showBackupProblem("The backup could not be saved.", error)
        }
    }

    /// Asks for a backup file, then restores it when the app opens next.
    func restoreFromBackup() {
        let panel = NSOpenPanel()
        panel.title = "Restore from Backup"
        panel.allowedContentTypes = [Self.backupType]
        panel.allowsMultipleSelection = false
        guard panel.runModal() == .OK, let url = panel.url else { return }
        let backup: Backup
        do {
            backup = try Backup.read(from: url)
        } catch {
            showBackupProblem("This backup cannot be restored.", error)
            return
        }

        let alert = NSAlert()
        alert.messageText = "Restore the backup of \(backup.created.formatted(date: .long, time: .shortened))?"
        alert.informativeText = """
            Its patches, set lists, macro sets, charts, kept dreams and settings replace yours. \
            Takes you have that it lacks are kept. What you have now is saved first, in Backups in \
            the app's support folder. Hammerklavier restores it as it opens, so it will quit and reopen.
            """
        alert.addButton(withTitle: "Restore and Reopen")
        alert.addButton(withTitle: "Cancel")
        guard alert.runModal() == .alertFirstButtonReturn else { return }
        do {
            try Backup.scheduleRestore(of: url, supportDirectory: store.directory)
        } catch {
            showBackupProblem("The backup could not be prepared.", error)
            return
        }
        Self.relaunch()
    }

    // MARK: Private

    private static var backupType: UTType {
        UTType(filenameExtension: Backup.fileExtension, conformingTo: .json) ?? .json
    }

    private func showBackupProblem(_ message: String, _ error: Error) {
        let alert = NSAlert()
        alert.messageText = message
        alert.informativeText = error.localizedDescription
        alert.alertStyle = .warning
        alert.runModal()
    }

    /// Quits, and opens the app again once this copy has gone, so the restore happens after it
    /// has saved its state for the last time. Outside an app bundle it only quits.
    private static func relaunch() {
        let bundle = Bundle.main.bundleURL
        if bundle.pathExtension == "app" {
            let pid = ProcessInfo.processInfo.processIdentifier
            let task = Process()
            task.executableURL = URL(fileURLWithPath: "/bin/sh")
            task.arguments = ["-c", "while kill -0 \(pid) 2>/dev/null; do sleep 0.2; done; /usr/bin/open \"$0\"", bundle.path]
            try? task.run()
        }
        NSApp.terminate(nil)
    }
}
