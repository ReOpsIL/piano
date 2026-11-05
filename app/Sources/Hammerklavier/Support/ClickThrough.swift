import SwiftUI

extension View {
    /// Lets the first click on an inactive window reach the controls
    /// ("click-through"), so a knob, pedal or key responds immediately even
    /// while another app (a DAW, a score viewer) is frontmost — the behaviour
    /// musicians expect from instrument windows. Without it, the first click
    /// only activates the window and is swallowed. Requires macOS 15; on
    /// macOS 14 the default (activate-only) behaviour remains.
    @ViewBuilder
    func clickThrough() -> some View {
        if #available(macOS 15.0, *) {
            allowsWindowActivationEvents(true)
        } else {
            self
        }
    }
}
