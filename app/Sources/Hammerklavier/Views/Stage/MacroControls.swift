import SwiftUI

/// The patch's four macros as faders, on the Macros page and the stage view.
struct MacroRow: View {
    @Environment(EngineController.self) private var controller
    var height: CGFloat = 54

    var body: some View {
        let macros = controller.macros
        HStack(spacing: 14) {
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

    var body: some View {
        let position = controller.macroPositions[index]
        VStack(alignment: .leading, spacing: 6) {
            Text(definition.name)
                .font(Typography.groupLabel)
                .tracking(1.2)
                .foregroundStyle(position == 0.5 ? Palette.textSecondary : Palette.accentHot)
            GeometryReader { geometry in
                let width = geometry.size.width
                let x = CGFloat(position) * width
                ZStack(alignment: .leading) {
                    RoundedRectangle(cornerRadius: 6, style: .continuous)
                        .fill(Palette.well)
                        .overlay(RoundedRectangle(cornerRadius: 6, style: .continuous).strokeBorder(Palette.rimLight, lineWidth: 1))
                    Rectangle()
                        .fill(Palette.accent.opacity(0.35))
                        .frame(width: abs(x - width / 2))
                        .offset(x: min(x, width / 2))
                    Rectangle()
                        .fill(Palette.hairline)
                        .frame(width: 1)
                        .offset(x: width / 2)
                    Capsule()
                        .fill(Palette.accentHot)
                        .frame(width: 4)
                        .padding(.vertical, 4)
                        .offset(x: max(0, min(width - 4, x - 2)))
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
        }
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
}
