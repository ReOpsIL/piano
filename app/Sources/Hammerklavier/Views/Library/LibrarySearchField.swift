import AppKit
import SwiftUI

/// The library's search text field: a borderless `NSTextField` styled to sit
/// inside the SwiftUI-drawn search well.
///
/// AppKit rather than a SwiftUI `TextField` because the library needs precise
/// control over keyboard focus: focus it as the panel opens, re-focus it on ⌘F,
/// and — when a letter is typed while focus is elsewhere — focus it
/// *synchronously* with the caret at the end, so that very keystroke lands in
/// the field (SwiftUI's `FocusState` applies on a later run-loop pass and
/// selects the whole text, which would make the next key replace the query).
struct LibrarySearchField: NSViewRepresentable {
    @Binding var text: String
    var placeholder: String
    /// Changes whenever the model asks for focus (⌘F).
    var focusRequest: Int
    /// Receives a closure that focuses the field immediately.
    var registerFocuser: (@escaping () -> Void) -> Void

    func makeCoordinator() -> Coordinator {
        Coordinator(text: $text)
    }

    func makeNSView(context: Context) -> SearchTextField {
        let field = SearchTextField()
        field.isBordered = false
        field.drawsBackground = false
        field.focusRingType = .none
        field.font = .systemFont(ofSize: 14, weight: .regular)
        field.textColor = NSColor(Palette.textPrimary)
        field.usesSingleLineMode = true
        field.lineBreakMode = .byTruncatingTail
        field.cell?.isScrollable = true
        field.cell?.wraps = false
        field.placeholderAttributedString = NSAttributedString(string: placeholder, attributes: [
            .foregroundColor: NSColor(Palette.textTertiary),
            .font: NSFont.systemFont(ofSize: 14, weight: .regular),
        ])
        field.delegate = context.coordinator
        field.stringValue = text
        context.coordinator.lastFocusRequest = focusRequest
        registerFocuser { [weak field] in field?.focusWithCaretAtEnd() }
        return field
    }

    func updateNSView(_ field: SearchTextField, context: Context) {
        context.coordinator.text = $text
        if field.stringValue != text { field.stringValue = text }
        if context.coordinator.lastFocusRequest != focusRequest {
            context.coordinator.lastFocusRequest = focusRequest
            field.focusWithCaretAtEnd()
        }
    }

    @MainActor
    final class Coordinator: NSObject, NSTextFieldDelegate {
        var text: Binding<String>
        var lastFocusRequest = 0

        init(text: Binding<String>) {
            self.text = text
        }

        func controlTextDidChange(_ notification: Notification) {
            guard let field = notification.object as? NSTextField else { return }
            if text.wrappedValue != field.stringValue { text.wrappedValue = field.stringValue }
        }
    }
}

/// The text field itself: takes focus as soon as it is on screen.
final class SearchTextField: NSTextField {
    override func viewDidMoveToWindow() {
        super.viewDidMoveToWindow()
        guard window != nil else { return }
        // Wait one turn so the window has finished inserting the panel.
        Task { @MainActor [weak self] in self?.focusWithCaretAtEnd() }
    }

    /// Makes the field first responder with the caret after the last character
    /// (not the default select-all), and tints the caret amber.
    func focusWithCaretAtEnd() {
        guard let window else { return }
        if currentEditor() == nil { window.makeFirstResponder(self) }
        guard let editor = currentEditor() as? NSTextView else { return }
        editor.insertionPointColor = NSColor(Palette.accent)
        editor.selectedRange = NSRange(location: (editor.string as NSString).length, length: 0)
    }
}
