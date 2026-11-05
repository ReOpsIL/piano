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

    @Environment(EngineController.self) private var controller

    /// Height of a knob's dial; compact controls are centred in a box this tall.
    private static let controlHeight: CGFloat = 44

    var body: some View {
        let drawbars = parameters.filter { $0.descriptor.kind == .drawbar }
        let compact = parameters.filter { $0.descriptor.kind == .choice || $0.descriptor.kind == .toggle }
        let knobs = parameters.filter { $0.descriptor.kind == .knob }
        let isRebuilding = controller.rebuildingGroups.contains(name)

        VStack(alignment: .leading, spacing: 12) {
            HStack(spacing: 8) {
                Text(name.lowercased())
                    .groupLabelStyle()
                if isRebuilding {
                    RebuildShimmer()
                        .transition(.opacity)
                }
                Spacer(minLength: 0)
            }
            .frame(height: 14)
            .animation(.easeInOut(duration: 0.25), value: isRebuilding)

            HStack(alignment: .top, spacing: 10) {
                if !drawbars.isEmpty {
                    DrawbarSet(parameters: drawbars)
                }
                ForEach(compact) { parameter in
                    compactControl(parameter)
                }
                if !knobs.isEmpty {
                    HStack(alignment: .top, spacing: 4) {
                        ForEach(knobs) { parameter in
                            Knob(parameter: parameter)
                                .frame(width: 66)
                        }
                    }
                }
            }
            .frame(maxWidth: .infinity)
        }
        .padding(.horizontal, 12)
        .padding(.top, 12)
        .padding(.bottom, 10)
        // Fill the row height so cards next to the taller drawbar card line up.
        .frame(maxHeight: .infinity, alignment: .top)
        .raisedPanel()
    }

    @ViewBuilder
    private func compactControl(_ parameter: ParameterState) -> some View {
        VStack(spacing: 5) {
            Group {
                switch parameter.descriptor.kind {
                case .toggle: ToggleSwitch(parameter: parameter)
                default: ChoiceControl(parameter: parameter)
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
