import Foundation

/// Debug-build switches read from the environment, for unattended checks and screenshots. They read
/// nothing in a release build, as in Hammerklavier (`DebugLaunchOptions`).
///
///     HK_MUTE=1              run the engine but send next to nothing to the speakers
///     HK_BACKGROUND=1        do not take focus from the person at the Mac
///     HK_FLOAT=1             float the window in front without taking focus
///     HK_DREAM=1             start playing as soon as audio runs
///     HK_SESSION=sleep       start in this session (focus, yoga, relax, meditate, sleep)
///     HK_SNAPSHOT=/path.png  after HK_SNAPSHOT_AFTER seconds (default 6), draw the window into this file
///     HK_FLOW=1              show the Flow view (HK_FLOW=timeline or light picks its style); HK_SHEET=choose|scale opens that screen
///     HK_MOOD=Yaman          play this mood; HK_SCALE=Blues in this scale in place of its own
///     HK_SHEET=menubar       with HK_SNAPSHOT, draw the menu bar player instead of the window
enum HorizonLaunchOptions {
    static var isMuted: Bool { value("HK_MUTE") == "1" }
    static var staysInBackground: Bool { value("HK_BACKGROUND") == "1" }
    static var floatsWindow: Bool { value("HK_FLOAT") == "1" }
    static var startsPlaying: Bool { value("HK_DREAM") == "1" }
    static var session: Session? { value("HK_SESSION").flatMap(Session.init(rawValue:)) }
    static var snapshotPath: String? { value("HK_SNAPSHOT") }
    /// HK_FLOW=1 shows the Flow view; HK_SHEET=choose or scale opens that screen; HK_MOOD=Yaman plays it.
    static var showsFlow: Bool { value("HK_FLOW") == "1" || flowStyle != nil }
    /// HK_FLOW=timeline or HK_FLOW=light shows Flow in that style.
    static var flowStyle: FlowStyle? { value("HK_FLOW").flatMap(FlowStyle.init(rawValue:)) }
    static var sheet: String? { value("HK_SHEET") }
    static var mood: String? { value("HK_MOOD") }
    static var scale: String? { value("HK_SCALE") }
    static var snapshotDelay: Double { value("HK_SNAPSHOT_AFTER").flatMap(Double.init) ?? 6 }

    private static func value(_ key: String) -> String? {
        #if DEBUG
        let value = ProcessInfo.processInfo.environment[key]
        return value?.isEmpty == false ? value : nil
        #else
        return nil
        #endif
    }
}
