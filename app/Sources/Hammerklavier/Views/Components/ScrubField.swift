import SwiftUI

/// A compact labelled value for tight spaces. Scroll over it or drag up or right to change it, and
/// double-click to reset. Given `nudge`, it also shows − and + buttons, and scrolling moves by that.
struct ScrubField: View {
    let label: String
    let text: String
    let value: Double
    let range: ClosedRange<Double>
    let step: Double
    let defaultValue: Double
    /// One press of a button or one notch of the wheel. Without it, one `step` and no buttons.
    var nudge: Double?
    /// `Control.height`, like every control in a row (see `Control`).
    var height: CGFloat = Control.height
    let onChange: (Double) -> Void

    @State private var dragStart: Double?
    @State private var isHovering = false
    @State private var scrollSteps = ScrollSteps()
    @State private var scrollID = UUID()
    /// Read by the wheel, whose handler outlives this copy of the view.
    @State private var latest = Latest()

    /// The current value and action, for a handler registered once when the pointer arrives.
    @MainActor private final class Latest {
        var value = 0.0
        var change: (Double) -> Void = { _ in }
    }

    /// Pixels of travel that cross the whole range: long ranges stay fine-grained.
    private static let pixelsPerStep = 3.0

    var body: some View {
        HStack(spacing: 6) {
            // The drag and the double-click live on the label and value only, so a click on a
            // button is only ever a click.
            HStack(spacing: 6) {
                Text(label)
                    .font(Typography.knobLabel)
                    .foregroundStyle(Palette.textSecondary)
                    .lineLimit(1)
                    .fixedSize()
                Spacer(minLength: 4)
                Text(text)
                    .font(Typography.knobValue)
                    .foregroundStyle(dragStart == nil ? Palette.textPrimary : Palette.accent)
                    .lineLimit(1)
                    .fixedSize()
            }
            .padding(.leading, 12)
            .frame(maxHeight: .infinity)
            .contentShape(Rectangle())
            .gesture(dragGesture)
            .onTapGesture(count: 2) { onChange(defaultValue) }
            if let nudge {
                stepButton("minus", label: "Less") { set(value - nudge) }
                stepButton("plus", label: "More") { set(value + nudge) }
            }
        }
        .padding(.trailing, nudge == nil ? 12 : 5)
        .frame(height: height)
        .frame(maxWidth: .infinity)
        .controlCapsule(isLit: isHovering || dragStart != nil)
        .animation(.easeOut(duration: 0.12), value: isHovering)
        .blocksWindowDrag()
        .onHover(perform: hover)
        .onDisappear { hover(false) }
        .help("\(label): scroll or drag to change, double-click to reset")
        .accessibilityElement(children: .ignore)
        .accessibilityLabel(label)
        .accessibilityValue(text)
        .accessibilityAdjustableAction { direction in
            set(value + (direction == .increment ? step : -step))
        }
    }

    private func stepButton(_ symbol: String, label: String, action: @escaping () -> Void) -> some View {
        Button(action: action) {
            Image(systemName: symbol)
                .font(.system(size: 8, weight: .bold))
                .foregroundStyle(Palette.textSecondary)
                .frame(width: 18, height: 18)
                .background(Circle().fill(Palette.ink.opacity(0.06)))
                .contentShape(Circle())
        }
        .buttonStyle(.plain)
        .focusEffectDisabled()
        .accessibilityLabel("\(self.label): \(label)")
    }

    private func hover(_ inside: Bool) {
        isHovering = inside
        guard inside else {
            ScrollWheelMonitor.shared.deactivate(scrollID)
            return
        }
        scrollSteps.reset()
        let steps = scrollSteps, latest = latest, amount = nudge ?? step
        latest.value = value
        latest.change = set
        ScrollWheelMonitor.shared.activate(scrollID) { delta, precise in
            let count = steps.take(delta, precise: precise)
            guard count != 0 else { return }
            latest.value -= Double(count) * amount  // the wheel counts down a list; up raises a value
            latest.change(latest.value)
        }
    }

    private var dragGesture: some Gesture {
        DragGesture(minimumDistance: 2)
            .onChanged { gesture in
                let start = dragStart ?? value
                if dragStart == nil { dragStart = value }
                let pixels = gesture.translation.width - gesture.translation.height
                set(start + pixels / Self.pixelsPerStep * step)
            }
            .onEnded { _ in dragStart = nil }
    }

    private func set(_ newValue: Double) {
        let snapped = (newValue / step).rounded() * step
        let clamped = min(max(snapped, range.lowerBound), range.upperBound)
        latest.value = clamped
        onChange(clamped)
    }
}
