import SwiftUI

/// The patch's four macros as large faders in cards, for the stage view.
struct MacroRow: View {
    @Environment(EngineController.self) private var controller
    var height: CGFloat = 54

    var body: some View {
        let macros = controller.macros
        HStack(alignment: .top, spacing: 12) {
            ForEach(macros.indices, id: \.self) { index in
                MacroFader(index: index, definition: macros[index], trackHeight: height, isCompact: false)
            }
        }
    }
}

/// The four macros as one slim strip above the cards of the sound pages. Hovering or dragging
/// a macro lights the knobs it moves, so the page shows what it does as it turns them.
struct MacroStrip: View {
    @Environment(EngineController.self) private var controller

    /// Height of each fader's track.
    private static let trackHeight: CGFloat = 14

    var body: some View {
        let macros = controller.macros
        HStack(alignment: .center, spacing: 16) {
            Text("macros")
                .groupLabelStyle()
                .fixedSize()
            ForEach(macros.indices, id: \.self) { index in
                MacroFader(index: index, definition: macros[index], trackHeight: Self.trackHeight, isCompact: true)
            }
        }
        .padding(.horizontal, 12)
        .padding(.vertical, 8)
        .raisedPanel()
    }
}

/// One macro: drag along it, scroll over it, and double-click to return to the patch as saved.
private struct MacroFader: View {
    let index: Int
    let definition: MacroDefinition
    let trackHeight: CGFloat
    /// The strip's form: no card and no help line under the track.
    let isCompact: Bool

    @Environment(EngineController.self) private var controller
    @State private var isDragging = false
    @State private var isHovering = false
    @State private var steps = ScrollSteps()

    /// Travel of one wheel notch: twenty notches from one end to the other.
    private static let scrollStep: Float = 0.05

    var body: some View {
        let position = controller.macroPositions[index]
        let isMoved = abs(position - 0.5) > 0.004
        let isLit = isHovering || isDragging
        VStack(alignment: .leading, spacing: isCompact ? 4 : 8) {
            HStack(alignment: .firstTextBaseline) {
                Text(definition.name.lowercased())
                    .groupLabelStyle()
                    .foregroundStyle(isMoved || isLit ? Palette.accentHot : Palette.textSecondary)
                    .lineLimit(1)
                Spacer(minLength: 6)
                // How far from the patch as saved, which is the centre.
                Text(isMoved ? Self.offset(position) : "as saved")
                    .font(Typography.knobValue)
                    .foregroundStyle(isMoved ? Palette.accent : Palette.textTertiary)
                    .lineLimit(1)
                    .fixedSize()
            }
            track(position: position)
            if !isCompact {
                Text(definition.help)
                    .font(.system(size: 11))
                    .foregroundStyle(Palette.textTertiary)
                    .lineLimit(2)
                    .fixedSize(horizontal: false, vertical: true)
            }
        }
        .padding(isCompact ? 0 : 12)
        .frame(maxWidth: .infinity, alignment: .leading)
        .background {
            if !isCompact {
                Color.clear.raisedPanel()
            }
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

    private func track(position: Float) -> some View {
        GeometryReader { geometry in
            let width = geometry.size.width
            let x = CGFloat(position) * width
            let radius = min(6, trackHeight / 2.5)
            ZStack(alignment: .leading) {
                RoundedRectangle(cornerRadius: radius, style: .continuous)
                    .fill(Palette.well)
                    .overlay(RoundedRectangle(cornerRadius: radius, style: .continuous).strokeBorder(Palette.rimLight, lineWidth: 1))
                // Quarter marks, and the centre a little stronger: the saved patch.
                ForEach([0.25, 0.5, 0.75], id: \.self) { mark in
                    Rectangle()
                        .fill(mark == 0.5 ? Palette.textTertiary : Palette.hairline)
                        .frame(width: 1, height: mark == 0.5 ? trackHeight * 0.6 : trackHeight * 0.35)
                        .offset(x: width * mark)
                }
                Rectangle()
                    .fill(LinearGradient(colors: [Palette.accentDeep.opacity(0.5), Palette.accent.opacity(0.45)],
                                         startPoint: x < width / 2 ? .trailing : .leading,
                                         endPoint: x < width / 2 ? .leading : .trailing))
                    .frame(width: abs(x - width / 2))
                    .padding(.vertical, 1)
                    .offset(x: min(x, width / 2))
                Capsule()
                    .fill(Palette.accentHot)
                    .frame(width: isCompact ? 5 : 6)
                    .padding(.vertical, isCompact ? 2 : 5)
                    .glow(radius: 6, opacity: isDragging ? 0.9 : 0.5)
                    .offset(x: max(0, min(width - 6, x - 3)))
            }
            .contentShape(Rectangle())
            .gesture(
                DragGesture(minimumDistance: 0)
                    .onChanged { value in
                        if !isDragging {
                            isDragging = true
                            controller.litMacro = index
                            controller.beginMacro(index)
                        }
                        controller.setMacro(index, to: Float(value.location.x / width))
                    }
                    .onEnded { _ in
                        isDragging = false
                        controller.endMacro()
                        if !isHovering, controller.litMacro == index { controller.litMacro = nil }
                    }
            )
            .simultaneousGesture(TapGesture(count: 2).onEnded { controller.resetMacro(index) })
        }
        .frame(height: trackHeight)
        .blocksWindowDrag()
        .onHover(perform: hover)
        .onDisappear { hover(false) }
    }

    /// Lights the controls the macro moves, and lets the wheel move it, up and right raising it.
    private func hover(_ inside: Bool) {
        isHovering = inside
        let id = "macro-\(index)"
        guard inside else {
            ScrollWheelMonitor.shared.deactivate(id)
            if !isDragging, controller.litMacro == index { controller.litMacro = nil }
            return
        }
        controller.litMacro = index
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
