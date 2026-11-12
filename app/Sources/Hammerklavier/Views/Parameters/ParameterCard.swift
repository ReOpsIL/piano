import SwiftUI

/// One raised card per parameter group: engraved title, optional rebuild
/// shimmer, and the group's controls.
///
/// Controls are chosen by parameter kind: drawbars become a `DrawbarSet`
/// (which makes this a wide card), choices and switches come first as
/// compact controls, and everything else is a knob. Compact controls sit in a
/// box as tall as a knob dial, with their name underneath like a knob's, so
/// mixed rows line up.
struct ParameterCard: View {
    let name: String
    /// The parameters to show (already filtered for the active instrument).
    let parameters: [ParameterState]
    /// True if the card has an advanced view to switch to.
    var hasAdvanced = false

    @Environment(EngineController.self) private var controller

    /// Choices with more text than this become a menu instead of a row of segments.
    private static let longestSegmentedChoices = 44

    /// The narrowest a knob's cell gets; a longer label widens it.
    private static let knobWidth: CGFloat = 58

    /// Height of a knob's dial; compact controls are centred in a box this tall.
    private static let controlHeight: CGFloat = 44

    var body: some View {
        let drawbars = parameters.filter { $0.descriptor.kind == .drawbar }
        let compact = parameters.filter { $0.descriptor.kind == .choice || $0.descriptor.kind == .toggle }
        let knobs = parameters.filter { $0.descriptor.kind == .knob }
        let isRebuilding = controller.rebuildingGroups.contains(name)

        VStack(alignment: .leading, spacing: 8) {
            HStack(spacing: 8) {
                Text(name.lowercased())
                    .groupLabelStyle()
                if isRebuilding {
                    RebuildShimmer()
                        .transition(.opacity)
                }
                Spacer(minLength: 0)
                if hasAdvanced {
                    advancedToggle
                }
            }
            .frame(height: 14)
            .animation(.easeInOut(duration: 0.25), value: isRebuilding)

            // One row of controls, wrapping onto a second when the card is given less width.
            WrapLayout(spacing: 10) {
                if !drawbars.isEmpty {
                    DrawbarSet(parameters: drawbars)
                }
                ForEach(compact) { parameter in
                    compactControl(parameter)
                }
                ForEach(knobs) { parameter in
                    // As wide as the label needs, and no narrower than a dial and its margin.
                    Knob(parameter: parameter)
                        .frame(minWidth: Self.knobWidth)
                }
            }
            .frame(maxWidth: .infinity)
        }
        .padding(.horizontal, 12)
        .padding(.top, 10)
        .padding(.bottom, 9)
        // Fill the row height so cards next to the taller drawbar card line up.
        .frame(maxHeight: .infinity, alignment: .top)
        .raisedPanel()
    }

    private var advancedToggle: some View {
        let isOn = controller.advancedGroups.contains(name)
        return Button {
            controller.toggleAdvanced(name)
        } label: {
            HStack(spacing: 4) {
                LED(isOn: isOn, color: Palette.accent, size: 5)
                Text("advanced")
                    .font(Typography.caption)
                    .tracking(Typography.captionTracking)
                    .foregroundStyle(isOn ? Palette.accent : Palette.textTertiary)
            }
            .contentShape(Rectangle())
        }
        .buttonStyle(.plain)
        .focusEffectDisabled()
        .help(isOn ? "Hide the advanced controls" : "Show the advanced controls")
        .accessibilityLabel("Advanced \(name) controls")
        .accessibilityValue(isOn ? "Shown" : "Hidden")
    }

    @ViewBuilder
    private func compactControl(_ parameter: ParameterState) -> some View {
        VStack(spacing: 5) {
            Group {
                switch parameter.descriptor.kind {
                case .toggle: ToggleSwitch(parameter: parameter)
                default:
                    if parameter.descriptor.choices.joined().count > Self.longestSegmentedChoices {
                        ChoiceMenu(parameter: parameter)
                    } else {
                        ChoiceControl(parameter: parameter)
                    }
                }
            }
            .frame(height: Self.controlHeight)
            Text(parameter.descriptor.name)
                .font(Typography.knobLabel)
                .foregroundStyle(Palette.textSecondary)
                .lineLimit(1)
                .fixedSize()
        }
        .padding(.horizontal, 4)
    }
}
