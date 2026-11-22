import Foundation
import Accordion
import Fretboard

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
///     HK_PART=coupled          select this part (main, lower, coupled, pedal)
///     HK_PAGE=effects          show this parameter page (sound, body, mod, effects, ambience, band, keyboard)
///     HK_NOTES=57,60,64,67     hold these MIDI notes
///     HK_FLOAT=1               float the window in front without taking focus, so it keeps drawing
///     HK_WINDOW=1180x760       size the window's content to this (the smallest it can be is 1180x760)
///     HK_MUTE=1                run the engine and meters, but send nothing to the speakers
///     HK_ADVANCED=1            switch every card to its advanced view
///     HK_RECORD=2              record a take of this many seconds in every format
///     HK_AUDIT=/path           check every control reaches the engine, write a report and quit
///     HK_STAGE=1               open the stage view
///     HK_BAND=1                start the backing band
///     HK_DREAM=1               show the Dream page and start a dream
///     HK_COMP=guide            turn on a comping lesson in this voicing (shells, guide, three, rootless, triads);
///                              HK_TURN=1 makes it your turn
///     HK_TAKE=/path.mid        open this MIDI file as the take, and show it as a score;
///                              HK_PLAYTAKE=1 plays it; HK_SECTION=4.1,8.3 marks a passage (seconds)
///                              and goes round it; HK_SCORE_SCALE=2 draws it at twice the size,
///                              HK_SCORE_CONTRAST=1 in high contrast
///     HK_THEME=ivory           draw in this colour theme (see Theme.all)
///     HK_FRETBOARD=solo        show the fretboard in this mode (solo, chords); HK_FRETBOARD_TUNING=bass4
///                              in this tuning (see Tuning.all), HK_FRETBOARD_LEFT=1 left-handed
///     HK_KEYPAD=c3             play a button accordion instead of the piano keys, without saving it:
///                              c3, c5 (C-system, 3 or 5 rows), b3, b5 (B-system), gc (diatonic G/C);
///                              HK_BELLOWS=pull pulls the melodeon's bellows
///     HK_ASSISTANT=1           open the assistant's drawer; HK_ASSISTANT=settings opens its settings too
///     HK_ASSISTANT_PROMPT=/p   write the assistant's system prompt and tools to this file
///     HK_VOICING=1             open the voicing panel; HK_VOICING=demo voices a few keys first, and
///                              HK_VOICING=calibration shows the piano's calibration
///     HK_SNAPSHOT=/path.png    after six seconds (HK_SNAPSHOT_AFTER), draw the window into this file
///                              from inside the app, at Retina size
///     HK_CHORD=2               show the chart's third chord on the keys, as a click on it does
///     HK_STRESS=20             play dense chords on the real audio thread, report on stderr, quit
enum DebugLaunchOptions {
    static var supportDirectory: URL? {
        value("HK_SUPPORT_DIR").map { URL(fileURLWithPath: $0, isDirectory: true) }
    }

    static var staysInBackground: Bool { value("HK_BACKGROUND") == "1" }

    static var presetName: String? { value("HK_PRESET") }

    static var isMuted: Bool { value("HK_MUTE") == "1" }

    static var floatsWindow: Bool { value("HK_FLOAT") == "1" }

    static var windowSize: CGSize? {
        let sides = value("HK_WINDOW")?.split(separator: "x").compactMap { Double($0) } ?? []
        return sides.count == 2 ? CGSize(width: sides[0], height: sides[1]) : nil
    }

    static var opensLibrary: Bool { value("HK_OPEN_LIBRARY") == "1" }

    static var part: KeyboardPart? {
        value("HK_PART").flatMap { name in KeyboardPart.allCases.first { $0.title.lowercased() == name } }
    }

    static var page: ParameterPage? {
        value("HK_PAGE").flatMap { name in ParameterPage.allCases.first { $0.rawValue.lowercased().hasPrefix(name) } }
    }

    static var recordSeconds: Double? { value("HK_RECORD").flatMap(Double.init) }

    static var auditReportPath: String? { value("HK_AUDIT") }

    static var opensStageView: Bool { value("HK_STAGE") == "1" }

    static var startsBand: Bool { value("HK_BAND") == "1" }

    static var startsDream: Bool { value("HK_DREAM") == "1" }

    /// A comping lesson to turn on at launch, by the start of its voicing's name.
    static var compVoicing: CompLessonModel.Voicing? {
        value("HK_COMP").flatMap { name in
            CompLessonModel.Voicing.allCases.first { $0.title.lowercased().hasPrefix(name.lowercased()) }
        }
    }

    static var compYourTurn: Bool { value("HK_TURN") == "1" }

    static var snapshotPath: String? { value("HK_SNAPSHOT") }

    /// Seconds after launch to take the snapshot (HK_SNAPSHOT_AFTER), six by default.
    static var snapshotDelay: Double { value("HK_SNAPSHOT_AFTER").flatMap(Double.init) ?? 6 }

    /// A MIDI file to open as the take at launch, shown as a score.
    static var takePath: String? { value("HK_TAKE") }

    static var playsTake: Bool { value("HK_PLAYTAKE") == "1" }

    /// The size to draw the score at, against normal (snapped to one of the sizes offered).
    static var scoreScale: Double? { value("HK_SCORE_SCALE").flatMap(Double.init) }

    static var scoreHighContrast: Bool { value("HK_SCORE_CONTRAST") == "1" }

    /// Writes the assistant's system prompt and tool definitions to this file a moment after launch.
    static var assistantPromptPath: String? { value("HK_ASSISTANT_PROMPT") }

    /// Opens the assistant's drawer at launch (HK_ASSISTANT=1, or =settings).
    static var opensAssistant: Bool { value("HK_ASSISTANT") == "1" || opensAssistantSettings }

    /// Opens the assistant's settings over its drawer at launch (HK_ASSISTANT=settings).
    static var opensAssistantSettings: Bool { value("HK_ASSISTANT") == "settings" }

    /// Opens the voicing panel at launch (HK_VOICING=1, =demo with a few keys voiced, =calibration).
    static var voicing: String? { value("HK_VOICING") }

    /// A colour theme by id (graphite, midnight, walnut, stageBlack, ivory, paper, daylight).
    static var theme: String? { value("HK_THEME") }

    /// The fretboard's mode for this run (HK_FRETBOARD=solo or chords), without saving it.
    static var fretboardMode: FretboardMode? { value("HK_FRETBOARD").flatMap(FretboardMode.init(rawValue:)) }

    /// The fretboard's tuning for this run, by id (HK_FRETBOARD_TUNING), without saving it.
    static var fretboardTuning: String? { value("HK_FRETBOARD_TUNING") }

    static var fretboardLeftHanded: Bool { value("HK_FRETBOARD_LEFT") == "1" }

    /// A button accordion for this run (HK_KEYPAD=c3, c5, b3, b5 or gc), without saving it.
    static var keypad: (system: AccordionSystem, rows: Int)? {
        guard let choice = value("HK_KEYPAD") else { return nil }
        if choice == "gc" { return (.diatonicGC, 2) }
        guard let system = AccordionSystem(rawValue: String(choice.prefix(1))),
              let rows = Int(choice.dropFirst()), AccordionLayout.chromaticRowChoices.contains(rows) else { return nil }
        return (system, rows)
    }

    static var pullsBellows: Bool { value("HK_BELLOWS") == "pull" }

    /// A passage of the take to mark and go round, in seconds.
    static var section: (Double, Double)? {
        guard let parts = value("HK_SECTION")?.split(separator: ",").compactMap({ Double($0) }), parts.count == 2 else { return nil }
        return (parts[0], parts[1])
    }

    /// A chord of the chart to show on the keys at launch, from 0.
    static var shownChord: Int? { value("HK_CHORD").flatMap(Int.init) }

    static var stressSeconds: Double? { value("HK_STRESS").flatMap(Double.init) }

    static var showsAdvanced: Bool { value("HK_ADVANCED") == "1" }

    static var notes: [Int] {
        value("HK_NOTES")?.split(separator: ",").compactMap { Int($0) } ?? []
    }

    private static func value(_ key: String) -> String? {
        #if DEBUG
        let value = ProcessInfo.processInfo.environment[key]
        return value?.isEmpty == false ? value : nil
        #else
        return nil
        #endif
    }
}
