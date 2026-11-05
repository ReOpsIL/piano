import Foundation

/// Launch-environment hooks for unattended UI screenshots of debug builds.
///
/// They exist so the app can be captured without anyone touching it (and
/// without disturbing the person using the Mac): it can stay in the
/// background, use a scratch settings folder instead of the real one, start
/// on a given preset and open the library. Release builds compile every hook
/// to "off", so none of this is reachable by users.
///
///     HK_SUPPORT_DIR=/path     use this folder instead of Application Support/Hammerklavier
///     HK_BACKGROUND=1          do not activate the app; skip MIDI and computer-keyboard input
///     HK_PRESET="Full Organ"   load this factory preset once audio is running
///     HK_OPEN_LIBRARY=1        open the preset library at launch
enum DebugLaunchOptions {
    static var supportDirectory: URL? {
        value("HK_SUPPORT_DIR").map { URL(fileURLWithPath: $0, isDirectory: true) }
    }

    static var staysInBackground: Bool { value("HK_BACKGROUND") == "1" }

    static var presetName: String? { value("HK_PRESET") }

    static var opensLibrary: Bool { value("HK_OPEN_LIBRARY") == "1" }

    private static func value(_ key: String) -> String? {
        #if DEBUG
        let value = ProcessInfo.processInfo.environment[key]
        return value?.isEmpty == false ? value : nil
        #else
        return nil
        #endif
    }
}
