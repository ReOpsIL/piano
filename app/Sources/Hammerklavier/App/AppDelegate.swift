import AppKit

/// Makes the app behave like a proper foreground application even when it is
/// launched as a bare SwiftPM executable (`swift run`), which has no
/// Info.plist and would otherwise start as a background/accessory process
/// without a Dock icon or key window.
final class AppDelegate: NSObject, NSApplicationDelegate {
    func applicationWillFinishLaunching(_ notification: Notification) {
        // `--write-icon PATH`: the packaging script asks for the icon as a PNG, so Finder and the
        // disk image show the same icon as the Dock. Quits before any window or audio starts.
        let arguments = CommandLine.arguments
        if let flag = arguments.firstIndex(of: "--write-icon"), flag + 1 < arguments.count {
            exit(AppIcon.writePNG(to: URL(fileURLWithPath: arguments[flag + 1])) ? 0 : 1)
        }
        NSApp.setActivationPolicy(.regular)
    }

    func applicationDidFinishLaunching(_ notification: Notification) {
        NSApp.applicationIconImage = AppIcon.render()
        // Unattended debug screenshots must not steal focus from whatever
        // the person at the Mac is doing (see DebugLaunchOptions).
        if !DebugLaunchOptions.staysInBackground { NSApp.activate() }
        if DebugLaunchOptions.floatsWindow || DebugLaunchOptions.windowSize != nil {
            DispatchQueue.main.asyncAfter(deadline: .now() + 0.5) {
                for window in NSApp.windows {
                    if let size = DebugLaunchOptions.windowSize { window.setContentSize(size) }
                    if DebugLaunchOptions.floatsWindow {
                        window.level = .floating
                        window.orderFrontRegardless()
                    }
                }
            }
        }
        if let path = DebugLaunchOptions.snapshotPath {
            DispatchQueue.main.asyncAfter(deadline: .now() + 6) { Self.snapshot(to: path) }
        }
        // Give the window a dark appearance and transparent title bar so the
        // background gradient runs edge to edge behind the traffic lights.
        for window in NSApp.windows {
            window.titlebarAppearsTransparent = true
            window.isMovableByWindowBackground = true
            window.backgroundColor = NSColor(red: 0.06, green: 0.058, blue: 0.065, alpha: 1)
        }
    }

    /// Draws the main window into a PNG from inside the app, which needs no screen-recording
    /// permission (see HK_SNAPSHOT).
    @MainActor private static func snapshot(to path: String) {
        guard let view = NSApp.windows.first(where: { $0.isVisible })?.contentView,
              let rep = view.bitmapImageRepForCachingDisplay(in: view.bounds) else { return }
        view.cacheDisplay(in: view.bounds, to: rep)
        try? rep.representation(using: .png, properties: [:])?.write(to: URL(fileURLWithPath: path))
    }

    func applicationShouldTerminateAfterLastWindowClosed(_ sender: NSApplication) -> Bool {
        true
    }
}
