import Accordion
import Foundation

/// What the player plays on screen and from the Mac's keys: the piano keyboard, or the treble
/// buttons of a button accordion. Kept in the app's defaults (`@AppStorage` under these keys), never
/// in a patch, since it is how the player's hands work and not part of the sound. A debug run can
/// override it (`HK_KEYPAD`) without saving anything.
enum KeypadSettings {
    static let styleKey = "keypadStyle"
    static let systemKey = "accordionSystem"
    static let rowsKey = "accordionRows"

    /// The two playing surfaces.
    enum Style: String, CaseIterable, Identifiable {
        case piano, accordion

        var id: String { rawValue }

        var title: String {
            switch self {
            case .piano: "Piano keyboard"
            case .accordion: "Button accordion"
            }
        }
    }

    /// The saved choices made whole: nil for the piano keyboard, else the accordion's system and rows.
    static func accordion(style: String, system: String, rows: Int) -> (system: AccordionSystem, rows: Int)? {
        if let debug = DebugLaunchOptions.keypad { return debug }
        guard Style(rawValue: style) == .accordion else { return nil }
        let system = AccordionSystem(rawValue: system) ?? .cSystem
        let rows = AccordionLayout.chromaticRowChoices.contains(rows) ? rows : 3
        return (system, rows)
    }

    /// The choices as saved now, for the keyboard's first layout before any view is drawn.
    static var current: (system: AccordionSystem, rows: Int)? {
        let defaults = UserDefaults.standard
        return accordion(style: defaults.string(forKey: styleKey) ?? Style.piano.rawValue,
                         system: defaults.string(forKey: systemKey) ?? AccordionSystem.cSystem.rawValue,
                         rows: defaults.object(forKey: rowsKey) as? Int ?? 3)
    }
}
