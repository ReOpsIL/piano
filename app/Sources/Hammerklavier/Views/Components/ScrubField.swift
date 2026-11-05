import SwiftUI

/// A compact labelled value for tight spaces. Drag up or right to raise it,
/// scroll over it for fine steps, and double-click to reset.
struct ScrubField: View {
    let label: String
    let text: String
    let value: Double
    let range: ClosedRange<Double>
    let step: Double
    let defaultValue: Double
    let onChange: (Double) -> Void

    @State private var dragStart: Double?
    @State private var isHovering = false

    /// Pixels of travel that cross the whole range: long ranges stay fine-grained.
    private static let pixelsPerStep = 3.0

    var body: some View {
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
        .padding(.horizontal, 10)
        .frame(height: 30)
        .frame(maxWidth: .infinity)
        .recessedWell(cornerRadius: 8)
        .overlay(RoundedRectangle(cornerRadius: 8, style: .continuous)
            .strokeBorder(isHovering ? Palette.accent.opacity(0.3) : .clear, lineWidth: 1))
        .contentShape(Rectangle())
        .onHover { isHovering = $0 }
        .gesture(dragGesture)
        .onTapGesture(count: 2) { onChange(defaultValue) }
        .help("\(label): drag to change, double-click to reset")
        .accessibilityElement(children: .ignore)
        .accessibilityLabel(label)
        .accessibilityValue(text)
        .accessibilityAdjustableAction { direction in
            set(value + (direction == .increment ? step : -step))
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
        onChange(min(max(snapped, range.lowerBound), range.upperBound))
    }
}
