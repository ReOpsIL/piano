import SwiftUI

/// One pedal: a pill-shaped control whose amber fill shows the pedal position
/// reported by the engine (so MIDI pedals and half-pedalling show up too).
///
/// Mouse: press and hold for a momentary pedal; a quick click (shorter than
/// `latchThreshold`) latches it down until the next click — handy for
/// sustaining while playing with the mouse.
struct PedalControl: View {
    let pedal: Pedal

    @Environment(EngineController.self) private var controller
    @State private var pressStart: Date?
    @State private var latched = false
    @State private var isHovering = false

    private static let latchThreshold: TimeInterval = 0.25

    var body: some View {
        let value = controller.status.value(of: pedal)
        let down = value > 0.01
        HStack(spacing: 10) {
            PedalGlyph(pressed: down)
                .frame(width: 14, height: 18)
            Text(pedal.title.lowercased())
                .font(Typography.groupLabel)
                .tracking(1.6)
                .foregroundStyle(down ? Palette.textPrimary : Palette.textSecondary)
                .lineLimit(1)
                .fixedSize()
            Spacer(minLength: 0)
            if latched {
                Text("latched")
                    .font(Typography.caption)
                    .foregroundStyle(Palette.accent.opacity(0.8))
            }
        }
        .padding(.horizontal, 14)
        .frame(height: 34)
        .background {
            GeometryReader { proxy in
                Capsule()
                    .fill(LinearGradient(colors: [Palette.accentDeep.opacity(0.55), Palette.accent.opacity(0.35)],
                                         startPoint: .leading, endPoint: .trailing))
                    .frame(width: proxy.size.width * CGFloat(value))
                    .animation(.easeOut(duration: 0.08), value: value)
            }
        }
        .background(Capsule().fill(isHovering ? Palette.surfaceTop : Palette.surfaceBottom))
        .overlay(Capsule().strokeBorder(down ? Palette.accent.opacity(0.55) : Palette.hairline, lineWidth: 1))
        .clipShape(Capsule())
        .glow(radius: 8, opacity: down ? 0.35 : 0)
        .contentShape(Capsule())
        .onHover { isHovering = $0 }
        .gesture(pressGesture)
        .blocksWindowDrag()
        .onChange(of: down) { _, isDown in
            // A pedal released elsewhere (MIDI, Space) cancels our latch.
            if !isDown, pressStart == nil { latched = false }
        }
        .help("\(pedal.title) pedal — hold to press, click to latch")
        .accessibilityElement(children: .ignore)
        .accessibilityLabel("\(pedal.title) pedal")
        .accessibilityValue(down ? "down" : "up")
        .accessibilityAddTraits(.isButton)
    }

    private var pressGesture: some Gesture {
        DragGesture(minimumDistance: 0)
            .onChanged { _ in
                guard pressStart == nil else { return }
                pressStart = Date()
                controller.setPedal(pedal, 1)
            }
            .onEnded { _ in
                let held = pressStart.map { Date().timeIntervalSince($0) } ?? 1
                pressStart = nil
                if latched {
                    latched = false
                    controller.setPedal(pedal, 0)
                } else if held < Self.latchThreshold {
                    latched = true
                } else {
                    controller.setPedal(pedal, 0)
                }
            }
    }
}

/// A small stylised piano pedal: a rounded paddle on a stem, amber when down.
private struct PedalGlyph: View {
    let pressed: Bool

    var body: some View {
        VStack(spacing: 0) {
            Capsule()
                .fill(pressed ? Palette.accent : Palette.textTertiary)
                .frame(width: 3, height: pressed ? 6 : 8)
            RoundedRectangle(cornerRadius: 3, style: .continuous)
                .fill(pressed ? AnyShapeStyle(Palette.accentGradient) : AnyShapeStyle(Palette.textTertiary))
                .frame(width: 12, height: 8)
                .offset(y: pressed ? 2 : 0)
        }
        .glow(radius: 4, opacity: pressed ? 0.8 : 0)
        .animation(.easeOut(duration: 0.1), value: pressed)
    }
}
