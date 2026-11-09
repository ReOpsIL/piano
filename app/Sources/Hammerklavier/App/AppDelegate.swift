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
            DispatchQueue.main.asyncAfter(deadline: .now() + DebugLaunchOptions.snapshotDelay) { Self.snapshot(to: path) }
        }
        // A transparent title bar so the background gradient runs edge to edge behind the
        // traffic lights, and the theme's appearance and colour behind it.
        for window in NSApp.windows {
            window.titlebarAppearsTransparent = true
            window.isMovableByWindowBackground = true
            window.appearance = NSAppearance(named: Theme.current.isDark ? .darkAqua : .aqua)
            window.backgroundColor = Theme.current.windowColor
        }
    }

    /// Draws the main window into a PNG from inside the app, which needs no screen-recording
    /// permission (see HK_SNAPSHOT), at twice its size in points, as a Retina screen shows it.
    @MainActor private static func snapshot(to path: String) {
        guard let view = NSApp.windows.first(where: { $0.isVisible })?.contentView else { return }
        let size = view.bounds.size
        guard let rep = NSBitmapImageRep(bitmapDataPlanes: nil, pixelsWide: Int(size.width * 2), pixelsHigh: Int(size.height * 2),
                                         bitsPerSample: 8, samplesPerPixel: 4, hasAlpha: true, isPlanar: false,
                                         colorSpaceName: .deviceRGB, bytesPerRow: 0, bitsPerPixel: 0) else { return }
        rep.size = size
        view.cacheDisplay(in: view.bounds, to: rep)
        try? rep.representation(using: .png, properties: [:])?.write(to: URL(fileURLWithPath: path))
    }

    func applicationShouldTerminateAfterLastWindowClosed(_ sender: NSApplication) -> Bool {
        true
    }
}
