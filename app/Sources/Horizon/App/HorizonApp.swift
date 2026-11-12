import AppKit
import DreamKit
import SwiftUI

/// Horizon: slow, endless music for working, yoga, relaxing, meditating and sleeping, played by
/// Hammerklavier's engine and its Dream player. A window to choose and watch, and a player in the
/// menu bar so it can run all day without the window. Plan: docs/world-dream-app.md.
@main
struct HorizonApp: App {
    @NSApplicationDelegateAdaptor(HorizonAppDelegate.self) private var appDelegate
    @State private var model = HorizonModel()

    var body: some Scene {
        Window("Horizon", id: "main") {
            ListenView()
                .environment(model)
                .frame(minWidth: 940, minHeight: 640)
                .preferredColorScheme(.dark)
                .task {
                    appDelegate.model = model
                    model.start()
                }
        }
        .windowStyle(.hiddenTitleBar)
        .windowResizability(.contentMinSize)
        .defaultSize(width: 1180, height: 760)
        .commands {
            CommandMenu("Play") {
                Button(model.dream.isPlaying ? "Fade Out" : "Play") { model.dream.togglePlay() }
                    .keyboardShortcut(.space, modifiers: [])
                Button("New Piece") { model.dream.newPiece() }
                    .keyboardShortcut("n", modifiers: [.command, .shift])
            }
        }

        MenuBarExtra {
            MenuBarPlayer()
                .environment(model)
                .preferredColorScheme(.dark)
        } label: {
            Image(systemName: model.dream.isPlaying ? "sun.horizon.fill" : "sun.horizon")
        }
        .menuBarExtraStyle(.window)
    }
}

/// Makes a bare SwiftPM executable a proper foreground app, stops audio cleanly on quit, and takes
/// the debug snapshot.
final class HorizonAppDelegate: NSObject, NSApplicationDelegate {
    @MainActor weak var model: HorizonModel?

    @MainActor
    func applicationWillFinishLaunching(_ notification: Notification) {
        // `--write-icon PATH`: the icon as a PNG, for an app bundle. Quits before any window or audio.
        let arguments = CommandLine.arguments
        if let flag = arguments.firstIndex(of: "--write-icon"), flag + 1 < arguments.count {
            exit(HorizonIcon.writePNG(to: URL(fileURLWithPath: arguments[flag + 1])) ? 0 : 1)
        }
        NSApp.setActivationPolicy(.regular)
    }

    @MainActor
    func applicationDidFinishLaunching(_ notification: Notification) {
        NSApp.applicationIconImage = HorizonIcon.render()
        if !HorizonLaunchOptions.staysInBackground { NSApp.activate() }
        DispatchQueue.main.asyncAfter(deadline: .now() + 0.5) {
            for window in NSApp.windows where window.title == "Horizon" {
                window.isMovableByWindowBackground = true
                window.titlebarAppearsTransparent = true
                window.backgroundColor = Theme.current.windowColor
                if HorizonLaunchOptions.floatsWindow {
                    window.level = .floating
                    window.orderFrontRegardless()
                }
            }
        }
        if let path = HorizonLaunchOptions.snapshotPath {
            DispatchQueue.main.asyncAfter(deadline: .now() + HorizonLaunchOptions.snapshotDelay) { [weak self] in
                if HorizonLaunchOptions.sheet == "menubar", let model = self?.model {
                    Self.snapshotMenuBar(model: model, to: path)
                } else {
                    Self.snapshot(to: path)
                }
            }
        }
    }

    @MainActor
    func applicationWillTerminate(_ notification: Notification) {
        model?.shutDown()
    }

    func applicationShouldTerminateAfterLastWindowClosed(_ sender: NSApplication) -> Bool { false }

    /// Draws the menu bar player into a PNG at Retina size: its window only exists while it is open.
    @MainActor private static func snapshotMenuBar(model: HorizonModel, to path: String) {
        let renderer = ImageRenderer(content: MenuBarPlayer().environment(model).environment(\.colorScheme, .dark))
        renderer.scale = 2
        guard let image = renderer.cgImage,
              let data = NSBitmapImageRep(cgImage: image).representation(using: .png, properties: [:]) else { return }
        try? data.write(to: URL(fileURLWithPath: path))
    }

    /// Draws the main window into a PNG at Retina size, from inside the app.
    @MainActor private static func snapshot(to path: String) {
        guard let window = NSApp.windows.first(where: { $0.title == "Horizon" && $0.isVisible }),
              let view = (window.attachedSheet ?? window).contentView else { return }
        let size = view.bounds.size
        guard let rep = NSBitmapImageRep(bitmapDataPlanes: nil, pixelsWide: Int(size.width * 2), pixelsHigh: Int(size.height * 2),
                                         bitsPerSample: 8, samplesPerPixel: 4, hasAlpha: true, isPlanar: false,
                                         colorSpaceName: .deviceRGB, bytesPerRow: 0, bitsPerPixel: 0) else { return }
        rep.size = size
        view.cacheDisplay(in: view.bounds, to: rep)
        try? rep.representation(using: .png, properties: [:])?.write(to: URL(fileURLWithPath: path))
    }
}
