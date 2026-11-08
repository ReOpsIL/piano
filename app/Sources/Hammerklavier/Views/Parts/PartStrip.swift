import SwiftUI

/// The four keyboard parts: one card each, with the settings of the selected
/// part beneath them. Clicking a card selects the part, so the parameter cards
/// and the library act on it; its LED switches the part on or off.
struct PartStrip: View {
    @Environment(EngineController.self) private var controller

    var body: some View {
        VStack(spacing: 8) {
            HStack(spacing: 8) {
                ForEach(KeyboardPart.displayOrder) { part in
                    PartCard(part: part)
                }
            }
            PartSettingsBar(model: controller.model(of: controller.selectedPart))
        }
    }
}

/// One part: its LED, name and sound.
private struct PartCard: View {
    let part: KeyboardPart

    @Environment(EngineController.self) private var controller
    @State private var isHovering = false

    var body: some View {
        let model = controller.model(of: part)
        let isOn = part == .main || model.layout.enabled
        let isSelected = controller.selectedPart == part
        HStack(spacing: 10) {
            Button {
                controller.setPartEnabled(part, !model.layout.enabled)
            } label: {
                LED(isOn: isOn, color: Palette.accent, size: 8)
                    .frame(width: 22, height: 30)
                    .contentShape(Rectangle())
            }
            .buttonStyle(.plain)
            .focusEffectDisabled()
            .disabled(part == .main)
            .help(part == .main ? "Main always plays" : "Switch \(part.title) on or off")
            .accessibilityLabel("\(part.title) on")
            .accessibilityValue(isOn ? "On" : "Off")

            VStack(alignment: .leading, spacing: 1) {
                Text(part.title.lowercased())
                    .font(Typography.groupLabel)
                    .tracking(1.6)
                    .foregroundStyle(isSelected ? Palette.accent : Palette.textSecondary)
                HStack(spacing: 5) {
                    Text(soundName(isOn: isOn))
                        .font(Typography.knobLabel)
                        .foregroundStyle(isOn ? Palette.textPrimary : Palette.textTertiary)
                        .lineLimit(1)
                        .truncationMode(.tail)
                    // Edited since it was loaded: shown on every part, not only the one selected.
                    if controller.isModified(part) {
                        ModifiedDot(isModified: true)
                    }
                }
            }
            Spacer(minLength: 0)
        }
        .padding(.leading, 4)
        .padding(.trailing, 12)
        .frame(height: 42)
        .frame(maxWidth: .infinity)
        .background(RoundedRectangle(cornerRadius: 10, style: .continuous)
            .fill(isHovering || isSelected ? Palette.surfaceTop : Palette.surfaceBottom))
        .overlay(RoundedRectangle(cornerRadius: 10, style: .continuous)
            .strokeBorder(isSelected ? Palette.accent.opacity(0.55) : Palette.hairline, lineWidth: 1))
        .contentShape(Rectangle())
        .onHover(perform: hover)
        .onDisappear { hover(false) }
        .onTapGesture { controller.selectPart(part) }
        .help("\(part.role) Scroll here to step through sounds.")
        .accessibilityElement(children: .contain)
        .accessibilityLabel("\(part.title) part")
        .accessibilityAddTraits(isSelected ? [.isButton, .isSelected] : .isButton)
    }

    /// While the pointer is here, scrolling changes this part's sound.
    private func hover(_ inside: Bool) {
        isHovering = inside
        let scrollID = "part\(part.rawValue)"
        if inside {
            let scroller = controller.scroller
            let part = part
            ScrollWheelMonitor.shared.activate(scrollID) { delta, precise in
                scroller.scroll(delta, precise: precise, part: part)
            }
        } else {
            ScrollWheelMonitor.shared.deactivate(scrollID)
        }
    }

    private func soundName(isOn: Bool) -> String {
        if controller.selectedPart == part, let pending = controller.scroller.pending { return pending.name }
        guard isOn || controller.presetName(of: part) != nil else { return "Off" }
        return controller.presetName(of: part) ?? "Default Piano"
    }
}

/// Level, pan, transpose, key and velocity range of one part.
private struct PartSettingsBar: View {
    let model: PartModel

    @Environment(EngineController.self) private var controller

    var body: some View {
        let layout = model.layout
        let part = model.part
        HStack(spacing: 8) {
            ScrubField(label: "Level", text: Self.decibels(layout.levelDb), value: Double(layout.levelDb),
                       range: -60...6, step: 0.5, defaultValue: 0) { value in
                controller.updateLayout(part) { $0.levelDb = Float(value) }
            }
            ScrubField(label: "Pan", text: Self.pan(layout.pan), value: Double(layout.pan),
                       range: -1...1, step: 0.02, defaultValue: 0) { value in
                controller.updateLayout(part) { $0.pan = Float(value) }
            }
            ScrubField(label: "Transpose", text: Self.semitones(layout.transpose), value: Double(layout.transpose),
                       range: -48...48, step: 1, defaultValue: 0) { value in
                controller.updateLayout(part) { $0.transpose = Int(value) }
            }
            ScrubField(label: "Lowest Key", text: NoteName.of(layout.keyLow), value: Double(layout.keyLow),
                       range: Double(HammerklavierKeys.first)...Double(layout.keyHigh), step: 1,
                       defaultValue: Double(HammerklavierKeys.first)) { value in
                controller.updateLayout(part) { $0.keyLow = Int(value) }
            }
            ScrubField(label: part == .lower ? "Split" : "Highest Key", text: NoteName.of(layout.keyHigh),
                       value: Double(layout.keyHigh),
                       range: Double(layout.keyLow)...Double(HammerklavierKeys.last), step: 1,
                       defaultValue: Double(HammerklavierKeys.last)) { value in
                controller.updateLayout(part) { $0.keyHigh = Int(value) }
            }
            ScrubField(label: "Softest", text: "\(layout.velocityLow)", value: Double(layout.velocityLow),
                       range: 1...Double(layout.velocityHigh), step: 1, defaultValue: 1) { value in
                controller.updateLayout(part) { $0.velocityLow = Int(value) }
            }
            ScrubField(label: "Hardest", text: "\(layout.velocityHigh)", value: Double(layout.velocityHigh),
                       range: Double(layout.velocityLow)...127, step: 1, defaultValue: 127) { value in
                controller.updateLayout(part) { $0.velocityHigh = Int(value) }
            }
            PartOption(title: "Pedals", isOn: layout.receivePedals,
                       help: "Sustain and the other pedals affect this part") {
                controller.updateLayout(part) { $0.receivePedals.toggle() }
            }
            if part != .main {  // Main must always be able to play chords
                PartOption(title: "Low Note", isOn: layout.lowNotePriority,
                           help: "Play only the lowest note held in this part's range") {
                    controller.updateLayout(part) { $0.lowNotePriority.toggle() }
                }
            }
        }
    }

    private static func decibels(_ value: Float) -> String {
        value <= -60 ? "-∞ dB" : String(format: "%+.1f dB", value)
    }

    private static func pan(_ value: Float) -> String {
        let percent = Int((abs(value) * 100).rounded())
        return percent == 0 ? "Centre" : "\(value < 0 ? "L" : "R") \(percent)"
    }

    private static func semitones(_ value: Int) -> String {
        value == 0 ? "0" : String(format: "%+d", value)
    }
}

/// A small on/off button in the settings bar.
private struct PartOption: View {
    let title: String
    let isOn: Bool
    let help: String
    let action: () -> Void

    var body: some View {
        Button(action: action) {
            HStack(spacing: 6) {
                LED(isOn: isOn, color: Palette.accent, size: 6)
                Text(title)
                    .font(Typography.knobLabel)
                    .foregroundStyle(isOn ? Palette.textPrimary : Palette.textSecondary)
                    .fixedSize()
            }
            .padding(.horizontal, 10)
            .frame(height: 30)
            .recessedWell(cornerRadius: 8)
            .contentShape(Rectangle())
        }
        .buttonStyle(.plain)
        .focusEffectDisabled()
        .help(help)
        .accessibilityLabel(title)
        .accessibilityValue(isOn ? "On" : "Off")
        .accessibilityAddTraits(.isToggle)
    }
}

/// Note names for MIDI note numbers, in the keyboard's C4 = 60 convention.
enum NoteName {
    private static let names = ["C", "C♯", "D", "E♭", "E", "F", "F♯", "G", "A♭", "A", "B♭", "B"]

    static func of(_ note: Int) -> String {
        "\(names[((note % 12) + 12) % 12])\(note / 12 - 1)"
    }
}
