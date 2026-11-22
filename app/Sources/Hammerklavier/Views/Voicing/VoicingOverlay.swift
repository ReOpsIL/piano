import SwiftUI
import Voicing

/// The voicing panel, over the sound pages: the keyboard below stays in view and playable, since
/// voicing is done by ear, one note at a time.
struct VoicingOverlay: View {
    @Environment(EngineController.self) private var controller

    private static let panelWidth: CGFloat = 1080
    /// Room left below the panel for the keyboard and the pedals.
    private static let keyboardRoom: CGFloat = 250

    var body: some View {
        let voicing = controller.voicing
        GeometryReader { proxy in
            ZStack(alignment: .top) {
                if voicing.isOpen {
                    VoicingPanel()
                        .frame(width: min(Self.panelWidth, proxy.size.width - 32),
                               height: max(360, proxy.size.height - Self.keyboardRoom))
                        .padding(.top, 54)
                        .transition(.asymmetric(
                            insertion: .scale(scale: 0.97, anchor: .top).combined(with: .opacity),
                            removal: .opacity))
                }
            }
            .frame(width: proxy.size.width, height: proxy.size.height, alignment: .top)
        }
        .allowsHitTesting(voicing.isOpen)
        .animation(.spring(response: 0.36, dampingFraction: 0.88), value: voicing.isOpen)
        .onChange(of: controller.keyboard.held) { old, new in voicing.keysChanged(from: old, to: new) }
        .ignoresSafeArea()
    }
}

/// Header, then either the keys (a key's quantities and their curves) or the piano's calibration.
struct VoicingPanel: View {
    @Environment(EngineController.self) private var controller
    private static let cornerRadius: CGFloat = 18

    var body: some View {
        let voicing = controller.voicing
        let shape = RoundedRectangle(cornerRadius: Self.cornerRadius, style: .continuous)
        VStack(spacing: 0) {
            VoicingHeader()
            Rectangle().fill(Palette.hairline).frame(height: 1)
            if !voicing.isAvailable {
                unavailable
            } else if voicing.page == .keys {
                VoicingKeysPage()
            } else {
                CalibrationPage()
            }
        }
        .frame(maxHeight: .infinity, alignment: .top)
        .background {
            shape.fill(LinearGradient(colors: [Palette.surfaceTop, Palette.backgroundBottom],
                                      startPoint: .top, endPoint: .bottom))
        }
        .clipShape(shape)
        .overlay { shape.strokeBorder(Palette.hairline, lineWidth: 1) }
        .shadow(color: Palette.shadow(0.55), radius: 30, y: 14)
        .contentShape(shape)
        .onTapGesture {}
        .onExitCommand { voicing.isOpen = false }
        .accessibilityElement(children: .contain)
        .accessibilityLabel("Voicing")
    }

    private var unavailable: some View {
        VStack(spacing: 8) {
            Image(systemName: "pianokeys")
                .font(.system(size: 28, weight: .light))
                .foregroundStyle(Palette.textTertiary)
            Text("Voicing is for acoustic pianos")
                .font(Typography.presetName)
                .foregroundStyle(Palette.textPrimary)
            Text("Choose a piano, fortepiano or harpsichord for this part to voice its keys.")
                .font(Typography.knobLabel)
                .foregroundStyle(Palette.textSecondary)
        }
        .frame(maxWidth: .infinity, maxHeight: .infinity)
    }
}

private struct VoicingHeader: View {
    @Environment(EngineController.self) private var controller

    var body: some View {
        let voicing = controller.voicing
        HStack(spacing: 12) {
            Text("Voicing")
                .font(Typography.wordmark)
                .tracking(3)
                .foregroundStyle(Palette.textPrimary)
            Text(controller.selectedPart == .main ? controller.presetName
                 : "\(controller.presetName) · \(controller.selectedPart.title)")
                .font(Typography.control)
                .foregroundStyle(Palette.textSecondary)
                .lineLimit(1)
            Spacer(minLength: 12)
            if voicing.isAvailable {
                SegmentedChoice(options: [.init(VoicingModel.Page.keys, "Keys"),
                                          .init(VoicingModel.Page.calibration, "Calibration")],
                                selection: Binding(get: { voicing.page }, set: { voicing.page = $0 }))
                    .fixedSize()
                LedToggle(title: "Voicing", isOn: !voicing.isBypassed, action: voicing.toggleBypass)
                    .help("Off plays the part without its voicing, to compare. Any edit turns it back on.")
                Button("Undo", action: controller.undoEdit)
                    .buttonStyle(.capsule)
                    .disabled(!controller.canUndoEdit)
                    .help("\(controller.undoTitle) (⌘Z)")
                Button("Redo", action: controller.redoEdit)
                    .buttonStyle(.capsule)
                    .disabled(!controller.canRedoEdit)
                    .help("\(controller.redoTitle) (⇧⌘Z)")
                if voicing.page == .keys {
                    Button("Clear All", action: voicing.resetAll)
                        .buttonStyle(.capsule)
                        .disabled(voicing.curves.isNeutral)
                        .help("Remove the whole key voicing: every key back to the patch's knobs")
                }
            }
            CloseButton(help: "Close Voicing (Esc)") { voicing.isOpen = false }
        }
        .padding(.horizontal, 18)
        .frame(height: 52)
    }
}

/// The piano model's own constants, as fitted to the reference pianos: every key at once. Each knob
/// starts at the fitted value (a double-click returns to it), and none of them is on the sound pages.
private struct CalibrationPage: View {
    @Environment(EngineController.self) private var controller

    var body: some View {
        ScrollView(.vertical) {
            VStack(alignment: .leading, spacing: 12) {
                HStack(spacing: 12) {
                    Text("The constants the piano model was fitted with, for every key at once. Each starts at its fitted value; double-click a knob to return to it.")
                        .font(Typography.knobLabel)
                        .foregroundStyle(Palette.textSecondary)
                    Spacer(minLength: 12)
                    Button("Back to Fitted", action: resetAll)
                        .buttonStyle(.capsule)
                        .disabled(!isChanged)
                        .help("Every calibration back to the value the model was fitted with")
                }
                CardFlowLayout(spacing: 12) {
                    ForEach(cards, id: \.0) { name, parameters in
                        ParameterCard(name: name, parameters: parameters, hasAdvanced: false)
                    }
                }
            }
            .padding(18)
            .frame(maxWidth: .infinity, alignment: .leading)
        }
        .frame(maxWidth: .infinity, maxHeight: .infinity)
        .scrollIndicators(.automatic)
    }

    private var parameters: [ParameterState] { cards.flatMap(\.1) }

    private var isChanged: Bool {
        parameters.contains { $0.value != $0.descriptor.defaultValue }
    }

    private func resetAll() {
        for parameter in parameters where parameter.value != parameter.descriptor.defaultValue {
            controller.setValue(parameter.descriptor.defaultValue, for: parameter)
        }
    }

    private var cards: [(String, [ParameterState])] {
        controller.groups.compactMap { group in
            guard ParameterPage.calibrationGroups.contains(group.name) else { return nil }
            let parameters = group.visibleParameters(for: .acoustic, showsAdvanced: true)
            return parameters.isEmpty ? nil : (group.name, parameters)
        }
    }
}
