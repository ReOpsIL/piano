import AppKit
import SwiftUI

/// A rotary control bound to one engine parameter.
///
/// Interaction:
///  * vertical drag (up = increase); hold Shift for 10× finer control,
///  * scroll wheel / trackpad while hovering,
///  * double-click resets to the default,
///  * the value readout takes the name's place while hovering or dragging (one line for both,
///    as wide as the wider, so a card keeps no empty row for it and nothing shifts),
///  * the tooltip is the engine's parameter description.
///
/// The drag works in the knob's *normalised* space (0...1 after taper), so log
/// parameters feel even across their range, and keeps an un-snapped position
/// during the gesture so integer parameters still move with slow drags.
struct Knob: View {
    let parameter: ParameterState
    var diameter: CGFloat = 44
    var showsLabel = true

    @Environment(EngineController.self) private var controller
    @Environment(MacroCanvas.self) private var canvas: MacroCanvas?
    @State private var isHovering = false
    @State private var isDragging = false
    /// Un-snapped normalised position while dragging.
    @State private var dragPosition: Double = 0
    /// Translation seen at the previous drag event (drag is applied incrementally
    /// so toggling Shift mid-drag doesn't make the knob jump).
    @State private var lastTranslation: CGFloat = 0
    @State private var lastClick = Date.distantPast
    /// Fractional scroll notches not yet applied (integer parameters only).
    @State private var scrollRemainder: Double = 0

    /// Points of vertical travel for the full range (coarse).
    private static let travel: Double = 220
    private static let fineFactor: Double = 0.1

    private var descriptor: ParameterDescriptor { parameter.descriptor }
    private var position: Double { descriptor.normalized(parameter.value) }

    var body: some View {
        VStack(spacing: 5) {
            dial
                .frame(width: diameter, height: diameter)
                .overlay {
                    // Lit while a macro that moves this control is under the pointer, brighter
                    // while a connection is dragged over it, and faint while one could be.
                    Circle()
                        .strokeBorder(ringColor, style: StrokeStyle(lineWidth: 1.5, dash: ringIsDashed ? [3, 3] : []))
                        .padding(-5)
                        .glow(radius: 6, opacity: isLit || isDropTarget ? 0.6 : 0)
                        .allowsHitTesting(false)
                }
                .animation(.easeOut(duration: 0.2), value: isLit)
                .animation(.easeOut(duration: 0.12), value: isDropTarget)
                .onGeometryChange(for: CGRect.self) { $0.frame(in: .named(MacroCanvas.space)) } action: { frame in
                    // A layout measured but not shown reports no usable frame; keep the shown one.
                    guard frame.width > 0, frame.minX.isFinite, frame.minY.isFinite else { return }
                    canvas?.knobFrames[descriptor.id] = frame
                }
                .onAppear { canvas?.knobAppeared(descriptor.id) }
                .onDisappear { canvas?.knobDisappeared(descriptor.id) }
                .contentShape(Circle())
                .gesture(dragGesture)
                .blocksWindowDrag()
                .onHover(perform: hover)
                .help(descriptor.description)

            if showsLabel {
                ZStack {
                    Text(descriptor.name)
                        .font(Typography.knobLabel)
                        .foregroundStyle(Palette.textSecondary)
                        .opacity(showsValue ? 0 : 1)
                        .lineLimit(1)
                        .fixedSize()  // never shrunk: every label in a row is the same size
                    Text(ParameterFormatter.string(for: parameter.value, of: descriptor))
                        .font(Typography.knobValue)
                        .foregroundStyle(Palette.accent)
                        .opacity(showsValue ? 1 : 0)
                        .lineLimit(1)
                        .fixedSize()
                }
                .animation(.easeOut(duration: 0.15), value: showsValue)
            }
        }
        .accessibilityElement(children: .ignore)
        .accessibilityLabel(descriptor.name)
        .accessibilityValue(ParameterFormatter.string(for: parameter.value, of: descriptor))
        .accessibilityAdjustableAction { direction in
            let step = descriptor.isInteger ? descriptor.scrollStep : 0.02
            nudge(by: direction == .increment ? step : -step)
        }
    }

    private var isActive: Bool { isHovering || isDragging }
    /// True while a macro that moves this control is hovered or dragged.
    private var isLit: Bool { controller.litMacroTargets.contains(descriptor.id) }
    /// The value shows while the knob is handled, or moved by a macro.
    private var showsValue: Bool { isActive || isLit || isDropTarget }
    /// True while a connection dragged from a macro is over this knob.
    private var isDropTarget: Bool { canvas?.dropTarget == descriptor.id }
    /// True while a connection is being dragged that could join this knob.
    private var acceptsConnection: Bool {
        guard let drag = canvas?.drag else { return false }
        return !descriptor.requiresRebuild && ParameterPage.of(group: descriptor.group) == drag.slot.page
    }
    private var ringIsDashed: Bool { !isLit && !isDropTarget && acceptsConnection }
    private var ringColor: Color {
        if isDropTarget { return Palette.accentHot }
        if isLit { return Palette.accent.opacity(0.75) }
        return acceptsConnection ? Palette.textTertiary : .clear
    }

    // MARK: Drawing

    private var dial: some View {
        let track = max(2.5, diameter * 0.075)
        let origin = descriptor.arcOrigin
        return ZStack {
            // Recessed track for the full sweep.
            KnobArc(from: 0, to: 1)
                .stroke(Palette.well, style: StrokeStyle(lineWidth: track, lineCap: .round))
                .overlay {
                    KnobArc(from: 0, to: 1)
                        .stroke(Palette.ink.opacity(0.04), style: StrokeStyle(lineWidth: track + 1, lineCap: .round))
                }

            // Value arc, glowing.
            KnobArc(from: origin, to: position)
                .stroke(
                    AngularGradient(colors: [Palette.accentDeep, Palette.accent, Palette.accentHot],
                                    center: .center,
                                    startAngle: KnobGeometry.angle(for: 0),
                                    endAngle: KnobGeometry.angle(for: 1)),
                    style: StrokeStyle(lineWidth: track, lineCap: .round))
                .glow(radius: isActive ? 7 : 4, opacity: isActive ? 0.9 : 0.55)

            // Centre detent tick for bipolar parameters.
            if descriptor.isBipolar {
                Capsule()
                    .fill(Palette.textTertiary)
                    .frame(width: 1.5, height: track + 2)
                    .offset(y: -diameter / 2)
            }

            knobBody(inset: track + 4)
        }
        .padding(track / 2)
    }

    /// The turned-metal cap with its pointer dot.
    private func knobBody(inset: CGFloat) -> some View {
        GeometryReader { proxy in
            let size = proxy.size.width - inset * 2
            let center = CGPoint(x: proxy.size.width / 2, y: proxy.size.height / 2)
            let pointer = KnobGeometry.point(for: position, center: center, radius: size / 2 - max(3.5, size * 0.14))
            ZStack {
                Circle()
                    .fill(LinearGradient(colors: [Color(white: 0.22), Color(white: 0.10)],
                                         startPoint: .top, endPoint: .bottom))
                    .overlay {
                        Circle().strokeBorder(
                            LinearGradient(colors: [Color.white.opacity(0.22), Color.white.opacity(0.02)],
                                           startPoint: .top, endPoint: .bottom),
                            lineWidth: 1)
                    }
                    .overlay {
                        // Subtle concentric "machined" sheen.
                        Circle()
                            .fill(RadialGradient(colors: [Color.white.opacity(0.07), .clear],
                                                 center: .init(x: 0.5, y: 0.3), startRadius: 0, endRadius: size * 0.6))
                    }
                    .frame(width: size, height: size)
                    .shadow(color: .black.opacity(0.6), radius: 3, y: 2)
                    .position(center)

                Circle()
                    .fill(isActive ? Palette.accentHot : Palette.accent)
                    .frame(width: max(3, size * 0.12), height: max(3, size * 0.12))
                    .glow(radius: 4)
                    .position(pointer)
            }
        }
    }

    // MARK: Interaction

    private var dragGesture: some Gesture {
        DragGesture(minimumDistance: 0)
            .onChanged { gesture in
                if !isDragging {
                    isDragging = true
                    dragPosition = position
                    lastTranslation = 0
                }
                let delta = gesture.translation.height - lastTranslation
                lastTranslation = gesture.translation.height
                let fine = NSEvent.modifierFlags.contains(.shift)
                let scale = (fine ? Self.fineFactor : 1) / Self.travel
                dragPosition = (dragPosition - Double(delta) * scale).clamped(to: 0...1)
                controller.setValue(descriptor.value(fromNormalized: dragPosition), for: parameter)
            }
            .onEnded { gesture in
                isDragging = false
                let moved = abs(gesture.translation.height) + abs(gesture.translation.width)
                guard moved < 2 else { return }
                // A click without movement: detect double-clicks ourselves, since a
                // TapGesture(count: 2) would compete with the zero-distance drag.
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
        if inside {
            scrollRemainder = 0
            monitor.activate(descriptor.id) { delta, precise in
                // Trackpads report many small deltas; wheels report a few big ones
                // (one per notch), so normalise both to "notches".
                let notches = precise ? Double(delta) / 12 : Double(delta.sign == .minus ? -1 : 1)
                if descriptor.isInteger {
                    // Accumulate fractional trackpad notches so integer
                    // parameters step once per notch instead of once per event.
                    scrollRemainder += notches
                    let steps = scrollRemainder.rounded(.towardZero)
                    guard steps != 0 else { return }
                    scrollRemainder -= steps
                    controller.setValue(parameter.value + Float(steps), for: parameter)
                } else {
                    let fine = NSEvent.modifierFlags.contains(.shift)
                    nudge(by: notches * descriptor.scrollStep * (fine ? Self.fineFactor : 1))
                }
            }
        } else {
            monitor.deactivate(descriptor.id)
        }
    }

    /// Moves the knob by a normalised amount. Integer parameters move by at
    /// least one whole step so a nudge always changes the value.
    private func nudge(by amount: Double) {
        if descriptor.isInteger {
            let steps = max(1, (abs(amount) / descriptor.scrollStep).rounded())
            controller.setValue(parameter.value + Float(amount > 0 ? steps : -steps), for: parameter)
        } else {
            controller.setValue(descriptor.value(fromNormalized: position + amount), for: parameter)
        }
    }
}
