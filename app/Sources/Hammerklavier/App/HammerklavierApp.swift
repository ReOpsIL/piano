import SwiftUI

/// Application entry point: one dark, title-bar-less instrument window.
@main
struct HammerklavierApp: App {
    @NSApplicationDelegateAdaptor(AppDelegate.self) private var appDelegate
    @State private var controller: EngineController

    init() {
        // A backup chosen in Restore from Backup goes back before anything reads its files.
        Backup.applyPendingRestore(supportDirectory: PresetStore().directory,
                                   takesDirectory: EngineController.takesDirectory, defaults: .standard)
        _controller = State(initialValue: EngineController())
    }

    var body: some Scene {
        Window("Hammerklavier", id: "main") {
            // A new theme builds the views again, so each draws with its colours.
            RootView()
                .id(controller.appearance.theme.id)
                .environment(controller)
                .frame(minWidth: 1180, minHeight: 760)
                .preferredColorScheme(controller.appearance.theme.isDark ? .dark : .light)
                .task { controller.start() }
        }
        .windowStyle(.hiddenTitleBar)
        .windowResizability(.contentMinSize)
        .defaultSize(width: 1360, height: 860)
        .commands {
            // The sound's own undo. A text field being typed in keeps ⌘Z (see EngineController+Undo).
            CommandGroup(replacing: .undoRedo) {
                Button(controller.undoTitle) { controller.undoEdit() }
                    .keyboardShortcut("z", modifiers: .command)
                Button(controller.redoTitle) { controller.redoEdit() }
                    .keyboardShortcut("z", modifiers: [.command, .shift])
                Divider()
                Button(controller.isComparing ? "Back to My Edits" : "Compare with Saved Patch") { controller.toggleCompare() }
                    .keyboardShortcut("b", modifiers: [.command, .option])
                    .disabled(!controller.canCompare)
            }
            // The theme, and large print for the score, in the View menu.
            CommandGroup(after: .toolbar) {
                Button(controller.assistant.isOpen ? "Close Assistant" : "Assistant") {
                    controller.assistant.isOpen.toggle()
                }
                .keyboardShortcut("k", modifiers: .command)
                Button(controller.voicing.isOpen ? "Close Voicing" : "Voicing…") { controller.voicing.toggle() }
                    .keyboardShortcut("v", modifiers: [.command, .option])
                Divider()
                Picker("Theme", selection: Binding(get: { controller.appearance.theme.id },
                                                   set: { controller.appearance.select($0) })) {
                    Section("Dark") {
                        ForEach(Theme.all.filter(\.isDark)) { Text($0.name).tag($0.id) }
                    }
                    Section("Light") {
                        ForEach(Theme.all.filter { !$0.isDark }) { Text($0.name).tag($0.id) }
                    }
                }
                Divider()
                let score = controller.score
                Button(score.isShown ? "Hide Score" : "Show Score") { score.toggle() }
                Button("Larger Score") { score.stepScale(by: 1) }
                    .keyboardShortcut("=", modifiers: .command)
                    .disabled(!score.isShown || !score.canEnlarge)
                Button("Smaller Score") { score.stepScale(by: -1) }
                    .keyboardShortcut("-", modifiers: .command)
                    .disabled(!score.isShown || !score.canReduce)
                Button("Score at Normal Size") { score.setScale(1) }
                    .keyboardShortcut("0", modifiers: .command)
                    .disabled(!score.isShown || score.scale == 1)
                Toggle("High-Contrast Score", isOn: Binding(get: { score.isHighContrast }, set: { _ in score.toggleHighContrast() }))
                Divider()
                Menu("Fretboard") { FretboardMenuItems() }
                Menu("Keypad") { KeypadMenuItems() }
                Divider()
            }
            CommandGroup(after: .importExport) {
                Divider()
                Button("Back Up Everything…") { controller.backUpEverything() }
                Button("Restore from Backup…") { controller.restoreFromBackup() }
            }
            CommandMenu("Play") {
                Button("All Notes Off") { controller.allNotesOff() }
                    .keyboardShortcut(".", modifiers: .command)
                Divider()
                Button(controller.browser.isOpen ? "Close Preset Library" : "Preset Library…") {
                    controller.browser.toggle()
                }
                .keyboardShortcut("l", modifiers: .command)
                Button("Previous Preset") { controller.stepPreset(by: -1) }
                    .keyboardShortcut("[", modifiers: .command)
                Button("Next Preset") { controller.stepPreset(by: 1) }
                    .keyboardShortcut("]", modifiers: .command)
                Divider()
                Button(controller.practice.saved.metronome ? "Metronome Off" : "Metronome On") {
                    controller.practice.toggleMetronome()
                }
                .keyboardShortcut("m", modifiers: [.command, .shift])
                Divider()
                Button(controller.isStageViewOpen ? "Leave Stage View" : "Stage View") {
                    controller.isStageViewOpen.toggle()
                }
                .keyboardShortcut("s", modifiers: [.command, .shift])
            }
        }
    }
}
