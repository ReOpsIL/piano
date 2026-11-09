import SwiftUI

/// An on/off switch for `HK_PARAM_FLAG_TOGGLE` parameters: a small machined
/// slider with an amber LED beside it that lights when the function is on —
/// the way a stage instrument shows engaged tabs.
struct ToggleSwitch: View {
    let parameter: ParameterState

    @Environment(EngineController.self) private var controller
    @State private var isHovering = false

    private static let trackSize = CGSize(width: 34, height: 18)

    private var isOn: Bool { parameter.value >= 0.5 }

    var body: some View {
        Button {
            controller.setValue(isOn ? parameter.descriptor.minValue : parameter.descriptor.maxValue, for: parameter)
        } label: {
            HStack(spacing: 8) {
                LED(isOn: isOn, color: Palette.accent, size: 6)
                track
            }
            .contentShape(Rectangle())
        }
        .buttonStyle(.plain)
        .focusEffectDisabled()
        .onHover { isHovering = $0 }
        .animation(.spring(response: 0.25, dampingFraction: 0.75), value: isOn)
        .help(parameter.descriptor.description)
        .accessibilityLabel(parameter.descriptor.name)
        .accessibilityValue(isOn ? "On" : "Off")
        .accessibilityAddTraits(.isToggle)
    }

    private var track: some View {
        let size = Self.trackSize
        let thumb = size.height - 4
        return ZStack(alignment: isOn ? .trailing : .leading) {
            Capsule()
                .fill(Palette.well.shadow(.inner(color: Palette.shadow(0.85), radius: 2, y: 1)))
                .overlay {
                    Capsule()
                        .fill(LinearGradient(colors: [Palette.accentDeep.opacity(0.55), Palette.accent.opacity(0.35)],
                                             startPoint: .leading, endPoint: .trailing))
                        .opacity(isOn ? 1 : 0)
                }
                .overlay(Capsule().strokeBorder(isOn ? Palette.accent.opacity(0.5) : Palette.ink.opacity(0.06), lineWidth: 1))
            Circle()
                .fill(LinearGradient(colors: [Color(white: isHovering ? 0.34 : 0.28), Color(white: 0.13)],
                                     startPoint: .top, endPoint: .bottom))
                .overlay(Circle().strokeBorder(Color.white.opacity(0.18), lineWidth: 0.5))
                .shadow(color: .black.opacity(0.6), radius: 2, y: 1)
                .frame(width: thumb, height: thumb)
                .padding(2)
        }
        .frame(width: size.width, height: size.height)
    }
}
