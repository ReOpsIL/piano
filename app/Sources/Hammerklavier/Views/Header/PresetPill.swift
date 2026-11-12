import SwiftUI

/// The header's single preset control: a pill showing the instrument glyph,
/// the preset name, its category in a muted caption and an amber "modified"
/// dot. Clicking it opens the library, and scrolling over it steps through the
/// sounds; ⌘[ / ⌘] and ⌘L live in the Play menu.
///
/// It deliberately has no arrows or menu chevrons: the library is one click (or
/// ⌘L) away and far better at browsing.
struct PresetPill: View {
    @Environment(EngineController.self) private var controller
    @State private var isHovering = false

    var body: some View {
        let instrument = controller.scroller.pending?.instrument ?? controller.instrument
        Button {
            controller.browser.toggle()
        } label: {
            HStack(spacing: 10) {
                InstrumentGlyph(instrument: instrument, size: 24, isLit: isHovering)
                VStack(alignment: .leading, spacing: 1) {
                    HStack(spacing: 6) {
                        Text(controller.scroller.pending?.name ?? controller.presetName)
                            .font(Typography.presetName)
                            .foregroundStyle(Palette.textPrimary)
                            .lineLimit(1)
                            .truncationMode(.tail)
                        ModifiedDot(isModified: controller.isModified && controller.scroller.pending == nil)
                    }
                    Text(controller.scroller.pending?.category ?? controller.presetCategory ?? "Unsaved sound")
                        .font(Typography.caption)
                        .tracking(Typography.captionTracking)
                        .foregroundStyle(Palette.textTertiary)
                        .lineLimit(1)
                }
                Spacer(minLength: 4)
                Image(systemName: "square.grid.2x2")
                    .font(.system(size: 10, weight: .semibold))
                    .foregroundStyle(isHovering ? Palette.accent : Palette.textTertiary)
            }
            .padding(.leading, 6)
            .padding(.trailing, 14)
            .frame(width: 288, height: 38)  // room for the longest factory names
            .background(background)
            .contentShape(Capsule())
        }
        .buttonStyle(.plain)
        .focusEffectDisabled()
        .onHover(perform: hover)
        .onDisappear { hover(false) }
        .animation(.easeOut(duration: 0.15), value: isHovering)
        .help(helpText)
        .accessibilityLabel("Preset: \(controller.presetName)")
        .accessibilityValue(controller.isModified ? "modified" : "")
        .accessibilityHint("Opens the preset library")
    }

    /// While the pointer is here, scrolling changes the sound.
    private func hover(_ inside: Bool) {
        isHovering = inside
        let scrollID = "presetPill"
        if inside {
            let scroller = controller.scroller
            ScrollWheelMonitor.shared.activate(scrollID) { delta, precise in
                scroller.scroll(delta, precise: precise)
            }
        } else {
            ScrollWheelMonitor.shared.deactivate(scrollID)
        }
    }

    private var background: some View {
        Capsule()
            .fill(LinearGradient(colors: [isHovering ? Palette.surfaceTop : Palette.surfaceBottom, Palette.well],
                                 startPoint: .top, endPoint: .bottom))
            .overlay {
                Capsule().strokeBorder(
                    isHovering ? Palette.accent.opacity(0.35) : Palette.hairline,
                    lineWidth: 1)
            }
    }

    private var helpText: String {
        let description = controller.library.item(for: controller.loadedPreset)?.description
        return [description, "Click or press ⌘L to open the library · Scroll to step through sounds · ⌘[ ⌘] previous/next"]
            .compactMap { $0 }
            .joined(separator: "\n")
    }
}

/// A small amber dot shown while the sound differs from the loaded preset.
struct ModifiedDot: View {
    let isModified: Bool

    var body: some View {
        Circle()
            .fill(Palette.accent)
            .frame(width: 5, height: 5)
            .glow(radius: 3)
            .opacity(isModified ? 1 : 0)
            .scaleEffect(isModified ? 1 : 0.4)
            .animation(.spring(response: 0.3, dampingFraction: 0.7), value: isModified)
            .help("Modified since the preset was loaded")
            .accessibilityHidden(true)
    }
}
