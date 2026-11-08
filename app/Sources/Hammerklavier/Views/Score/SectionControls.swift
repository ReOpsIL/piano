import SwiftUI

/// Practising a passage of the take loaded, beside the score: its start and end markers, the loop
/// that plays it round and round, and the speed it plays at.
///
/// The markers are set from where playback is, playing or stopped (a stop leaves the playhead where
/// it got to), so a passage is marked by playing to it. The Practice popover has the same section
/// as a bar to drag, and the Play menu has the markers and the loop as keys.
struct SectionControls: View {
    @Environment(EngineController.self) private var controller

    var body: some View {
        let practice = controller.practice
        let take = controller.take
        let marked = practice.hasSection || practice.loopOn
        VStack(alignment: .leading, spacing: 6) {
            HStack(spacing: 6) {
                SectionButton(title: "Start", value: PracticePanelTime.text(practice.loopStart), isLit: marked) {
                    practice.markStart(at: take.seconds)
                }
                .help("Mark the start of the section here, where playback is or where it stopped (⌥⌘[)")
                SectionButton(title: "End", value: PracticePanelTime.text(practice.loopEnd), isLit: marked) {
                    practice.markEnd(at: take.seconds)
                }
                .help("Mark the end of the section here, where playback is or where it stopped (⌥⌘])")
                SectionButton(title: "Loop", value: nil, isLit: practice.loopOn, symbol: "repeat",
                              action: practice.toggleLoop)
                    .help(practice.loopOn ? "Stop looping: play the take through (⌥⌘L)"
                                          : "Loop the section: Play starts at its start and goes round (⌥⌘L)")
                    .accessibilityValue(practice.loopOn ? "On" : "Off")
            }
            .contextMenu {
                Button("Whole Take", action: practice.clearSection)
                    .disabled(!practice.hasSection)
            }
            HStack(spacing: 4) {
                Image(systemName: "tortoise")
                    .font(.system(size: 10, weight: .semibold))
                    .foregroundStyle(practice.saved.speed < 1 ? Palette.accentHot : Palette.textTertiary)
                    .frame(width: 18)
                    .help("Playback speed: slow a take down to learn it. The notes keep their pitch.")
                ForEach(PracticeModel.speeds, id: \.self) { speed in
                    SpeedChoice(speed: speed, isOn: practice.saved.speed == speed) { practice.setSpeed(speed) }
                }
            }
        }
        .fixedSize()
    }
}

/// A capsule with a name, and a value or a symbol.
private struct SectionButton: View {
    let title: String
    let value: String?
    let isLit: Bool
    var symbol: String?
    let action: () -> Void

    var body: some View {
        Button(action: action) {
            HStack(spacing: 5) {
                if let symbol {
                    Image(systemName: symbol)
                        .font(.system(size: 10, weight: .bold))
                        .foregroundStyle(isLit ? Palette.led : Palette.textTertiary)
                }
                Text(title)
                    .font(.system(size: 11, weight: .semibold, design: .rounded))
                    .foregroundStyle(isLit && value == nil ? Palette.textPrimary : Palette.textSecondary)
                if let value {
                    Text(value)
                        .font(Typography.readout)
                        .monospacedDigit()
                        .foregroundStyle(isLit ? Palette.accentHot : Palette.textTertiary)
                }
            }
            .padding(.horizontal, 9)
            .frame(height: 22)
            .background(Capsule().fill(Palette.well))
            .overlay(Capsule().strokeBorder(isLit && value == nil ? Palette.led.opacity(0.45) : Palette.hairline,
                                            lineWidth: 1))
            .contentShape(Capsule())
        }
        .buttonStyle(.plain)
        .focusEffectDisabled()
        .accessibilityLabel(value == nil ? title : "Mark section \(title.lowercased())")
        .accessibilityValue(value ?? "")
    }
}

/// One playback speed.
private struct SpeedChoice: View {
    let speed: Float
    let isOn: Bool
    let action: () -> Void

    var body: some View {
        Button(action: action) {
            Text(PracticePanelTime.speed(speed))
                .font(.system(size: 10, weight: .semibold, design: .rounded).monospacedDigit())
                .foregroundStyle(isOn ? Palette.accentHot : Palette.textSecondary)
                .frame(width: 40, height: 18)
                .background(Capsule().fill(isOn ? Palette.accent.opacity(0.18) : Palette.well))
                .overlay(Capsule().strokeBorder(isOn ? Palette.accent.opacity(0.6) : Palette.hairline, lineWidth: 1))
                .contentShape(Capsule())
        }
        .buttonStyle(.plain)
        .focusEffectDisabled()
        .help("Play the take at \(PracticePanelTime.speed(speed)) speed")
        .accessibilityLabel("Speed \(PracticePanelTime.speed(speed))")
        .accessibilityAddTraits(isOn ? [.isButton, .isSelected] : .isButton)
    }
}

/// How the practice tools write times and speeds.
enum PracticePanelTime {
    /// A time in a take, to a tenth of a second.
    static func text(_ seconds: Double) -> String {
        let tenths = Int((seconds * 10).rounded())
        return String(format: "%d:%02d.%d", tenths / 600, (tenths / 10) % 60, tenths % 10)
    }

    static func speed(_ speed: Float) -> String { "\(Int((speed * 100).rounded()))%" }
}
