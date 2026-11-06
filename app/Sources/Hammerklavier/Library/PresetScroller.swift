import CoreGraphics
import Foundation
import Observation

/// Steps through the library by scrolling over the preset pill or a part's card.
///
/// The name moves at once, and the sound loads when the scrolling pauses. A trackpad sends dozens of
/// events a second, and each load of a piano rebuilds its model, so loading every step would lag.
@MainActor
@Observable
final class PresetScroller {
    /// Where scrolling has reached, shown on the pill until it loads.
    private(set) var pending: LibraryItem?

    @ObservationIgnored private weak var controller: EngineController?
    @ObservationIgnored private var task: Task<Void, Never>?
    @ObservationIgnored private let steps = ScrollSteps()

    private static let settleDelay: Duration = .milliseconds(180)

    func attach(_ controller: EngineController) {
        self.controller = controller
    }

    /// Takes a scroll delta from `ScrollWheelMonitor`. Over a part's card, `part` names it: scrolling
    /// selects that part, and the sound it lands on switches the part on.
    func scroll(_ delta: CGFloat, precise: Bool, part: KeyboardPart? = nil) {
        guard let controller, !controller.browser.isOpen else { return }
        let count = steps.take(delta, precise: precise)
        guard count != 0 else { return }
        if let part, part != controller.selectedPart {
            task?.cancel()
            pending = nil
            controller.selectPart(part)
        }
        step(by: count)
    }

    private func step(by offset: Int) {
        guard let controller else { return }
        let items = controller.library.items
        guard !items.isEmpty else { return }
        let reference = pending?.reference ?? controller.loadedPreset
        let current = controller.library.position(of: reference) ?? (offset > 0 ? -1 : 0)
        pending = items[((current + offset) % items.count + items.count) % items.count]

        task?.cancel()
        task = Task { @MainActor [weak self] in
            try? await Task.sleep(for: Self.settleDelay)
            guard !Task.isCancelled, let self, let item = self.pending else { return }
            self.pending = nil
            self.steps.reset()
            self.controller?.load(item)
            self.controller?.preview.play(PreviewPhrase.notes(for: item))
        }
    }
}
