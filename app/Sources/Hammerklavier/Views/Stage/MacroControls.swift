import SwiftUI

/// The patch's four macros as faders, on the Macros page and the stage view.
struct MacroRow: View {
    @Environment(EngineController.self) private var controller
    var height: CGFloat = 54

    var body: some View {
        let macros = controller.macros
        HStack(alignment: .top, spacing: 12) {
            ForEach(macros.indices, id: \.self) { index in
                MacroFader(index: index, definition: macros[index], height: height)
            }
        }
    }
}

/// One macro: drag along it, and double-click to return to the patch as saved.
private struct MacroFader: View {
    let index: Int
    let definition: MacroDefinition
    let height: CGFloat

    @Environment(EngineController.self) private var controller
    @State private var isDragging = false
    @State private var steps = ScrollSteps()

    /// Travel of one wheel notch: twenty notches from one end to the other.
    private static let scrollStep: Float = 0.05

    var body: some View {
        let position = controller.macroPositions[index]
        let isMoved = abs(position - 0.5) > 0.004
        VStack(alignment: .leading, spacing: 8) {
            HStack(alignment: .firstTextBaseline) {
                Text(definition.name.lowercased())
                    .groupLabelStyle()
                    .foregroundStyle(isMoved ? Palette.accentHot : Palette.textSecondary)
                Spacer(minLength: 6)
                // How far from the patch as saved, which is the centre.
                Text(isMoved ? Self.offset(position) : "as saved")
                    .font(Typography.knobValue)
                    .foregroundStyle(isMoved ? Palette.accent : Palette.textTertiary)
            }
            GeometryReader { geometry in
                let width = geometry.size.width
                let x = CGFloat(position) * width
                ZStack(alignment: .leading) {
                    RoundedRectangle(cornerRadius: 6, style: .continuous)
                        .fill(Palette.well)
                        .overlay(RoundedRectangle(cornerRadius: 6, style: .continuous).strokeBorder(Palette.rimLight, lineWidth: 1))
                    // Quarter marks, and the centre a little stronger: the saved patch.
                    ForEach([0.25, 0.5, 0.75], id: \.self) { mark in
                        Rectangle()
                            .fill(mark == 0.5 ? Palette.textTertiary : Palette.hairline)
                            .frame(width: 1, height: mark == 0.5 ? height * 0.6 : height * 0.35)
                            .offset(x: width * mark)
                    }
                    Rectangle()
                        .fill(LinearGradient(colors: [Palette.accentDeep.opacity(0.5), Palette.accent.opacity(0.45)],
                                             startPoint: x < width / 2 ? .trailing : .leading,
                                             endPoint: x < width / 2 ? .leading : .trailing))
                        .frame(width: abs(x - width / 2))
                        .offset(x: min(x, width / 2))
                    Capsule()
                        .fill(Palette.accentHot)
                        .frame(width: 6)
                        .padding(.vertical, 5)
                        .glow(radius: 6, opacity: isDragging ? 0.9 : 0.5)
                        .offset(x: max(0, min(width - 6, x - 3)))
                }
                .contentShape(Rectangle())
                .gesture(
                    DragGesture(minimumDistance: 0)
                        .onChanged { value in
                            if !isDragging {
                                isDragging = true
                                controller.beginMacro(index)
                            }
                            controller.setMacro(index, to: Float(value.location.x / width))
                        }
                        .onEnded { _ in
                            isDragging = false
                            controller.endMacro()
                        }
                )
                .simultaneousGesture(TapGesture(count: 2).onEnded { controller.resetMacro(index) })
            }
            .frame(height: height)
            .blocksWindowDrag()
            .onHover(perform: hover)
            .onDisappear { hover(false) }
            Text(definition.help)
                .font(.system(size: 11))
                .foregroundStyle(Palette.textTertiary)
                .lineLimit(2)
                .fixedSize(horizontal: false, vertical: true)
        }
        .padding(12)
        .frame(maxWidth: .infinity, alignment: .leading)
        .raisedPanel()
        .help("\(definition.help) Double-click to return to the patch as saved.")
        .accessibilityElement()
        .accessibilityLabel(definition.name)
        .accessibilityValue("\(Int((position - 0.5) * 200)) percent")
        .accessibilityAdjustableAction { direction in
            controller.beginMacro(index)
            controller.setMacro(index, to: position + (direction == .increment ? 0.05 : -0.05))
            controller.endMacro()
        }
    }

    /// The wheel moves the macro while the pointer is over it, up and right raising it.
    private func hover(_ inside: Bool) {
        let id = "macro-\(index)"
        guard inside else {
            ScrollWheelMonitor.shared.deactivate(id)
            return
        }
        steps.reset()
        let steps = steps, controller = controller, index = index
        ScrollWheelMonitor.shared.activate(id) { delta, precise in
            let count = steps.take(delta, precise: precise)
            guard count != 0 else { return }
            controller.beginMacro(index)
            controller.setMacro(index, to: controller.macroPositions[index] - Float(count) * Self.scrollStep)
            controller.endMacro()
        }
    }

    /// The offset from the saved patch, -100 to +100.
    private static func offset(_ position: Float) -> String {
        let value = Int(((position - 0.5) * 200).rounded())
        return value > 0 ? "+\(value)" : "\(value)".replacingOccurrences(of: "-", with: "−")
    }
}
