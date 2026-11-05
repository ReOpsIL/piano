import AppKit

/// Routes scroll-wheel / trackpad scroll events to whichever knob the pointer
/// is hovering.
///
/// SwiftUI on macOS 14 has no scroll-wheel modifier for arbitrary views, and an
/// `NSView` overlay would steal clicks and drags from the knob. Instead, knobs
/// register a handler while hovered (`onHover`), and one local event monitor
/// forwards scroll events to that handler and swallows them — so scrolling
/// over a knob turns it instead of scrolling the enclosing parameter area.
@MainActor
final class ScrollWheelMonitor {
    static let shared = ScrollWheelMonitor()

    /// Receives the vertical scroll delta in points (positive = up/increase)
    /// and whether the delta is "precise" (trackpad) rather than wheel notches.
    typealias Handler = (_ delta: CGFloat, _ precise: Bool) -> Void

    private var monitor: Any?
    private var activeID: AnyHashable?
    private var handler: Handler?

    private init() {}

    /// Makes `handler` the scroll target while the pointer is over control `id`.
    func activate(_ id: AnyHashable, handler: @escaping Handler) {
        installIfNeeded()
        activeID = id
        self.handler = handler
    }

    /// Clears the target if it is still `id` (hover-out events can arrive after
    /// the next control's hover-in).
    func deactivate(_ id: AnyHashable) {
        guard activeID == id else { return }
        activeID = nil
        handler = nil
    }

    private func installIfNeeded() {
        guard monitor == nil else { return }
        monitor = NSEvent.addLocalMonitorForEvents(matching: .scrollWheel) { [weak self] event in
            // Natural scrolling inverts deltaY; undo that so "swipe up" always increases.
            let sign: CGFloat = event.isDirectionInvertedFromDevice ? -1 : 1
            let delta = event.scrollingDeltaY * sign
            let precise = event.hasPreciseScrollingDeltas
            let consumed = MainActor.assumeIsolated { () -> Bool in
                guard let handler = self?.handler else { return false }
                if delta != 0 { handler(delta, precise) }
                return true
            }
            return consumed ? nil : event
        }
    }
}
