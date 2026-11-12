import AppKit
import SwiftUI

extension View {
    /// Keeps a drag on this control from moving the window.
    ///
    /// The window is movable by its background, so the instrument can be dragged by any empty
    /// part of it. AppKit decides that on mouse-down from the view under the pointer, and SwiftUI
    /// shapes are not views of their own, so a drag on a fader drawn with shapes can be taken
    /// for a drag on the background. A plain view underneath that refuses to move the window
    /// settles it; the click still reaches the control's gesture.
    package func blocksWindowDrag() -> some View {
        background(WindowDragBlocker())
    }
}

private struct WindowDragBlocker: NSViewRepresentable {
    func makeNSView(context: Context) -> NSView { BlockingView() }
    func updateNSView(_ nsView: NSView, context: Context) {}

    private final class BlockingView: NSView {
        override var mouseDownCanMoveWindow: Bool { false }
    }
}
