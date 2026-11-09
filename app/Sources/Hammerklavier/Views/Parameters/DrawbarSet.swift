import AppKit
import SwiftUI

/// The organ's nine drawbars, drawn as the real thing: bars that slide out of
/// a recessed panel, numbered shafts, colour-coded caps engraved with their
/// footage, and the nine-digit registration lit in amber above them.
///
/// Pulling a bar *down* (out of the panel) makes its harmonic louder, exactly
/// like the instrument; values snap to the integers 0...8.
struct DrawbarSet: View {
    let parameters: [ParameterState]

    /// Points of travel per drawbar step.
    static let unit: CGFloat = 7.5
    static let barWidth: CGFloat = 26
    static let spacing: CGFloat = 7
    static let capHeight: CGFloat = 24

    var body: some View {
        VStack(spacing: 0) {
            registration
                .padding(.bottom, 4)
            panelEdge
            HStack(alignment: .top, spacing: Self.spacing) {
                ForEach(Array(parameters.enumerated()), id: \.element.id) { position, parameter in
                    Drawbar(parameter: parameter,
                            cap: DrawbarRegistration.cap(forID: parameter.descriptor.id, position: position))
                }
            }
            .padding(.horizontal, 6)
        }
        .fixedSize()
        .accessibilityElement(children: .contain)
        .accessibilityLabel("Drawbars \(DrawbarRegistration.string(for: parameters.map(\.value)))")
    }

    /// One amber digit above each bar — together they read as the
    /// registration ("888000000").
    private var registration: some View {
        HStack(spacing: Self.spacing) {
            ForEach(parameters) { parameter in
                let digit = DrawbarRegistration.string(for: [parameter.value])
                Text(digit)
                    .font(.system(size: 15, weight: .semibold, design: .rounded).monospacedDigit())
                    .foregroundStyle(digit == "0" ? Palette.textTertiary : Palette.accentHot)
                    .glow(radius: 4, opacity: digit == "0" ? 0 : 0.6)
                    .contentTransition(.numericText())
                    .frame(width: Self.barWidth)
            }
        }
        .padding(.horizontal, 6)
        .help("Registration (16' 5⅓' 8' 4' 2⅔' 2' 1⅗' 1⅓' 1')")
    }

    /// The lip of the organ's panel the bars slide out of.
    private var panelEdge: some View {
        RoundedRectangle(cornerRadius: 3, style: .continuous)
            .fill(Palette.well.shadow(.inner(color: Palette.shadow(1), radius: 2, y: 1)))
            .overlay(RoundedRectangle(cornerRadius: 3, style: .continuous)
                .strokeBorder(Palette.ink.opacity(0.06), lineWidth: 1))
            .frame(height: 7)
    }
}

/// One pull-out drawbar.
private struct Drawbar: View {
    let parameter: ParameterState
    let cap: DrawbarRegistration.Cap

    @Environment(EngineController.self) private var controller
    @State private var dragStart: Float?
    @State private var isHovering = false
    @State private var lastClick = Date.distantPast
    @State private var scrollRemainder: Double = 0

    private var descriptor: ParameterDescriptor { parameter.descriptor }
    private var steps: Int { Int(parameter.value.rounded()).clamped(to: 0...8) }
    private var travel: CGFloat { DrawbarSet.unit * 8 }

    var body: some View {
        ZStack(alignment: .top) {
            // The empty slot below the panel, showing how far the bar can go.
            Capsule()
                .fill(Color.black.opacity(0.28))
                .frame(width: 3, height: travel + DrawbarSet.capHeight - 6)
                .padding(.top, 3)
            VStack(spacing: 0) {
                shaft
                capView
            }
        }
        .frame(width: DrawbarSet.barWidth, height: travel + DrawbarSet.capHeight, alignment: .top)
        .contentShape(Rectangle())
        .gesture(dragGesture)
        .blocksWindowDrag()
        .onHover(perform: hover)
        .animation(.spring(response: 0.22, dampingFraction: 0.8), value: steps)
        .help("\(descriptor.name) — \(descriptor.description) Drag down to pull out.")
        .accessibilityElement(children: .ignore)
        .accessibilityLabel("Drawbar \(descriptor.name)")
        .accessibilityValue("\(steps)")
        .accessibilityAdjustableAction { direction in
            controller.setValue(parameter.value + (direction == .increment ? 1 : -1), for: parameter)
        }
    }

    /// The pulled-out part of the shaft, numbered from the cap upwards so the
    /// number at the panel edge is the current setting.
    private var shaft: some View {
        VStack(spacing: 0) {
            ForEach((1...max(steps, 1)).reversed(), id: \.self) { number in
                Text("\(number)")
                    .font(.system(size: 6.5, weight: .bold, design: .rounded))
                    .foregroundStyle(Color.white.opacity(0.55))
                    .frame(height: DrawbarSet.unit)
            }
        }
        .frame(width: 14, height: CGFloat(steps) * DrawbarSet.unit, alignment: .bottom)
        .clipped()
        .background(
            LinearGradient(colors: [Color(white: 0.20), Color(white: 0.09), Color(white: 0.16)],
                           startPoint: .leading, endPoint: .trailing))
        .overlay(alignment: .top) {
            // Shadow cast by the panel lip onto the shaft.
            LinearGradient(colors: [.black.opacity(0.6), .clear], startPoint: .top, endPoint: .bottom)
                .frame(height: 4)
        }
    }

    private var capView: some View {
        let shape = RoundedRectangle(cornerRadius: 5, style: .continuous)
        return Text(descriptor.name)
            .font(.system(size: 9, weight: .bold, design: .rounded))
            .foregroundStyle(cap.engraving)
            .lineLimit(1)
            .minimumScaleFactor(0.7)
            .frame(width: DrawbarSet.barWidth, height: DrawbarSet.capHeight)
            .background(shape.fill(LinearGradient(colors: cap.gradient, startPoint: .top, endPoint: .bottom)))
            .overlay(alignment: .top) {
                // Moulded rim light along the top of the cap.
                shape.strokeBorder(
                    LinearGradient(colors: [Color.white.opacity(cap == .white ? 0.9 : 0.3), .clear],
                                   startPoint: .top, endPoint: .center),
                    lineWidth: 1)
            }
            .overlay {
                shape.strokeBorder(isHovering || dragStart != nil ? Palette.accent.opacity(0.7) : .clear, lineWidth: 1)
            }
            .shadow(color: .black.opacity(0.55), radius: 3, y: 2)
    }

    // MARK: Interaction

    private var dragGesture: some Gesture {
        DragGesture(minimumDistance: 0)
            .onChanged { gesture in
                let start = dragStart ?? parameter.value
                if dragStart == nil { dragStart = start }
                let value = DrawbarRegistration.value(from: start, translation: gesture.translation.height,
                                                      unit: DrawbarSet.unit,
                                                      range: descriptor.minValue...descriptor.maxValue)
                controller.setValue(value, for: parameter)
            }
            .onEnded { gesture in
                dragStart = nil
                guard abs(gesture.translation.height) + abs(gesture.translation.width) < 2 else { return }
                // Double-click resets, as on the knobs.
                let now = Date()
                if now.timeIntervalSince(lastClick) < NSEvent.doubleClickInterval {
                    controller.resetToDefault(parameter)
                    lastClick = .distantPast
                } else {
                    lastClick = now
                }
            }
    }

    private func hover(_ inside: Bool) {
        isHovering = inside
        let monitor = ScrollWheelMonitor.shared
        guard inside else {
            monitor.deactivate(descriptor.id)
            return
        }
        scrollRemainder = 0
        monitor.activate(descriptor.id) { delta, precise in
            // Same notch normalisation as the knobs: up = more.
            scrollRemainder += precise ? Double(delta) / 12 : Double(delta.sign == .minus ? -1 : 1)
            let steps = scrollRemainder.rounded(.towardZero)
            guard steps != 0 else { return }
            scrollRemainder -= steps
            controller.setValue(parameter.value + Float(steps), for: parameter)
        }
    }
}
