import AppKit

/// Keyboard navigation for the preset library while it is open.
///
/// A local `NSEvent` monitor (rather than SwiftUI focus and `onKeyPress`) is
/// used because the search field keeps keyboard focus the whole time the
/// library is open: arrow keys, Return and Esc must reach the library *before*
/// the text field's field editor would interpret them (↑ would jump the caret,
/// Esc would clear the field). The monitor runs first, consumes navigation
/// keys, and lets everything else through to the field.
///
/// It only handles events for the window hosting the library, and steps aside
/// while a sheet (the Save/Rename alerts) is attached, so those dialogs keep
/// their normal Return/Esc behaviour.
@MainActor
final class LibraryKeyMonitor {
    enum Command {
        /// Move the list selection by `offset` rows (and audition it).
        case moveSelection(offset: Int, isRepeat: Bool)
        /// Move to the previous/next sidebar section.
        case moveSection(offset: Int)
        /// Return: keep the selection and close.
        case commit
        /// Esc: close, keeping whatever is loaded.
        case cancel
        /// ⌘F: put keyboard focus in the search field.
        case focusSearch
        /// A printable key while focus is elsewhere: focus the search field
        /// *now* so the very same key event is typed into it.
        case focusSearchForTyping
    }

    private var monitor: Any?
    private weak var window: NSWindow?
    private let perform: (Command) -> Void
    /// True if the search field contains text (←/→ then edit text instead of
    /// switching sections).
    private let hasQuery: () -> Bool

    private enum Key {
        static let returnKey: UInt16 = 36
        static let keypadEnter: UInt16 = 76
        static let escape: UInt16 = 53
        static let delete: UInt16 = 51
        static let left: UInt16 = 123
        static let right: UInt16 = 124
        static let down: UInt16 = 125
        static let up: UInt16 = 126
        static let pageUp: UInt16 = 116
        static let pageDown: UInt16 = 121
    }

    /// Rows skipped by Page Up / Page Down.
    private static let pageRows = 8

    init(window: NSWindow?, hasQuery: @escaping () -> Bool, perform: @escaping (Command) -> Void) {
        self.window = window
        self.hasQuery = hasQuery
        self.perform = perform
    }

    func install() {
        guard monitor == nil else { return }
        monitor = NSEvent.addLocalMonitorForEvents(matching: .keyDown) { [weak self] event in
            let consumed = MainActor.assumeIsolated { self?.handle(event) ?? false }
            return consumed ? nil : event
        }
    }

    func remove() {
        if let monitor { NSEvent.removeMonitor(monitor) }
        monitor = nil
    }

    /// Returns true if the event was consumed.
    private func handle(_ event: NSEvent) -> Bool {
        guard let window, event.window === window, window.attachedSheet == nil else { return false }
        let modifiers = event.modifierFlags.intersection([.command, .control, .option])
        let editing = window.firstResponder is NSTextView

        if modifiers == .command {
            if event.charactersIgnoringModifiers?.lowercased() == "f" {
                perform(.focusSearch)
                return true
            }
            return false // ⌘L, ⌘[, ⌘Q ... go to the menus.
        }
        guard modifiers.isEmpty else { return false }

        switch event.keyCode {
        case Key.escape:
            perform(.cancel)
        case Key.returnKey, Key.keypadEnter:
            perform(.commit)
        case Key.up:
            perform(.moveSelection(offset: -1, isRepeat: event.isARepeat))
        case Key.down:
            perform(.moveSelection(offset: 1, isRepeat: event.isARepeat))
        case Key.pageUp:
            perform(.moveSelection(offset: -Self.pageRows, isRepeat: event.isARepeat))
        case Key.pageDown:
            perform(.moveSelection(offset: Self.pageRows, isRepeat: event.isARepeat))
        case Key.left, Key.right:
            // With text in the field, the arrows move the caret as usual.
            if editing, hasQuery() { return false }
            perform(.moveSection(offset: event.keyCode == Key.left ? -1 : 1))
        default:
            if !editing, event.keyCode == Key.delete || Self.isPrintable(event) {
                perform(.focusSearchForTyping)
            }
            return false
        }
        return true
    }

    /// True for keys that type a character (not function/arrow keys, whose
    /// characters live in the private-use range, nor control characters).
    private static func isPrintable(_ event: NSEvent) -> Bool {
        guard let scalar = event.characters?.unicodeScalars.first else { return false }
        if scalar.value < 0x20 || scalar.value == 0x7F { return false }
        if (0xF700...0xF8FF).contains(scalar.value) { return false }
        return true
    }
}
