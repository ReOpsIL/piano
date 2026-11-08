import SwiftUI

/// Application entry point: one dark, title-bar-less instrument window.
@main
struct HammerklavierApp: App {
    @NSApplicationDelegateAdaptor(AppDelegate.self) private var appDelegate
    @State private var controller = EngineController()

    var body: some Scene {
        Window("Hammerklavier", id: "main") {
            RootView()
                .environment(controller)
                .frame(minWidth: 1180, minHeight: 760)
                .preferredColorScheme(.dark)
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
                Button("Mark Section Start") { controller.practice.markStart(at: controller.take.seconds) }
                    .keyboardShortcut("[", modifiers: [.command, .option])
                    .disabled(controller.take.loadedLength == 0)
                Button("Mark Section End") { controller.practice.markEnd(at: controller.take.seconds) }
                    .keyboardShortcut("]", modifiers: [.command, .option])
                    .disabled(controller.take.loadedLength == 0)
                Button(controller.practice.loopOn ? "Stop Looping Section" : "Loop Section") {
                    controller.practice.toggleLoop()
                }
                .keyboardShortcut("l", modifiers: [.command, .option])
                .disabled(controller.take.loadedLength == 0)
                Menu("Playback Speed") {
                    ForEach(PracticeModel.speeds, id: \.self) { speed in
                        Button(PracticePanelTime.speed(speed)) { controller.practice.setSpeed(speed) }
                    }
                }
                Divider()
                Button(controller.isStageViewOpen ? "Leave Stage View" : "Stage View") {
                    controller.isStageViewOpen.toggle()
                }
                .keyboardShortcut("s", modifiers: [.command, .shift])
            }
        }
    }
}
