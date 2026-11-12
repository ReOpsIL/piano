import SwiftUI

/// The balance of Main and Coupled, for live playing. The pedal on the keyboard
/// stays on sustain, so this is played from the mouse or the Mac keyboard: drag
/// or scroll it, double-click for both parts, `M` glides between the ends, and
/// `,` and `.` nudge it. It needs Coupled, so without it the strip rests. Its context menu sets
/// how long a glide takes.
struct MorphStrip: View {
    @Environment(EngineController.self) private var controller
    @State private var isHovering = false

    /// Morph travel per wheel notch.
    private static let scrollStep = 0.04
    private static let scrollID = "morph"

    var body: some View {
        let isActive = controller.model(of: .coupled).layout.enabled
        let position = CGFloat(controller.morph)
        GeometryReader { proxy in
            ZStack(alignment: .leading) {
                // The centre mark: both parts at full level.
                Rectangle()
                    .fill(Palette.textTertiary)
                    .frame(width: 1, height: 12)
                    .offset(x: proxy.size.width / 2)
                HStack {
                    Text("main")
                    Spacer()
                    Text("coupled")
                }
                .font(Typography.caption)
                .tracking(Typography.captionTracking)
                .foregroundStyle(Palette.textTertiary)
                .padding(.horizontal, 14)
                Circle()
                    .fill(isActive ? AnyShapeStyle(Palette.accentGradient) : AnyShapeStyle(Palette.textTertiary))
                    .frame(width: 14, height: 14)
                    .glow(radius: 6, opacity: isActive ? 0.7 : 0)
                    .offset(x: (proxy.size.width - 34) * position + 10)
            }
            .frame(maxHeight: .infinity)
            .contentShape(Capsule())
            .gesture(
                DragGesture(minimumDistance: 0)
                    .onChanged { gesture in
                        guard isActive else { return }
                        controller.cancelMorphGlide()
                        controller.setMorph(Float((gesture.location.x - 17) / (proxy.size.width - 34)))
                    }
            )
            .onTapGesture(count: 2) {
                guard isActive else { return }
                controller.cancelMorphGlide()
                controller.setMorph(0.5)
            }
        }
        .frame(height: 34)
        .background(Capsule().fill(isHovering ? Palette.surfaceTop : Palette.surfaceBottom))
        .overlay(Capsule().strokeBorder(Palette.hairline, lineWidth: 1))
        .opacity(isActive ? 1 : 0.55)
        .blocksWindowDrag()
        .onHover(perform: hover)
        .contextMenu {
            Section("Glide Time (M)") {
                ForEach(EngineController.morphGlideTimes, id: \.self) { seconds in
                    Toggle(Self.glideLabel(seconds), isOn: Binding(
                        get: { controller.morphGlideTime == seconds },
                        set: { if $0 { controller.setMorphGlideTime(seconds) } }))
                }
            }
        }
        .help("Balance of Main and Coupled. Drag or scroll it, or press M to glide (\(Self.glideLabel(controller.morphGlideTime)), right-click to change), and , or . to nudge.")
        .accessibilityElement(children: .ignore)
        .accessibilityLabel("Morph")
        .accessibilityValue("\(Int((controller.morph * 100).rounded())) percent toward Coupled")
    }

    private static func glideLabel(_ seconds: Double) -> String {
        seconds < 1 ? "\(Int(seconds * 1000)) ms" : seconds == 1 ? "1 second" : "\(Int(seconds)) seconds"
    }

    private func hover(_ inside: Bool) {
        isHovering = inside
        let monitor = ScrollWheelMonitor.shared
        guard inside else {
            monitor.deactivate(Self.scrollID)
            return
        }
        monitor.activate(Self.scrollID) { [controller] delta, precise in
            guard controller.model(of: .coupled).layout.enabled else { return }
            // Trackpads report many small deltas, wheels one per notch.
            let notches = precise ? Double(delta) / 12 : Double(delta.sign == .minus ? -1 : 1)
            controller.cancelMorphGlide()
            controller.setMorph(controller.morph + Float(notches * Self.scrollStep))
        }
    }
}
