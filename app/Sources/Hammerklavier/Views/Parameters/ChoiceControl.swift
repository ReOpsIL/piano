import SwiftUI

/// A compact segmented control for `HK_PARAM_FLAG_CHOICE` parameters, with
/// the labels from `hk_param_info.choices` ("Off|V1|V2|V3|C1|C2|C3").
///
/// Drawn as a recessed well with a raised, amber-lettered segment that slides
/// to the selection — the same light language as the knobs: amber means
/// "this is what sounds". Sized for 2–7 short labels; segment width follows
/// the longest label so every segment is the same size and the control reads
/// as a row of hardware buttons.
struct ChoiceControl: View {
    let parameter: ParameterState
    var segmentHeight: CGFloat = 22

    @Environment(EngineController.self) private var controller
    @Namespace private var selectionSpace

    private var descriptor: ParameterDescriptor { parameter.descriptor }

    private var selectedIndex: Int {
        Int((parameter.value - descriptor.minValue).rounded())
    }

    var body: some View {
        let labels = descriptor.choices
        HStack(spacing: 0) {
            ForEach(labels.indices, id: \.self) { index in
                segment(labels[index], index: index, width: segmentWidth(for: labels))
            }
        }
        .padding(2)
        .background(Capsule().fill(Palette.well.shadow(.inner(color: Palette.shadow(0.8), radius: 2, y: 1))))
        .overlay(Capsule().strokeBorder(Palette.ink.opacity(0.05), lineWidth: 1))
        .animation(.spring(response: 0.28, dampingFraction: 0.82), value: selectedIndex)
        .help(descriptor.description)
        .scrollsChoice(parameter)
        .accessibilityElement(children: .ignore)
        .accessibilityLabel(descriptor.name)
        .accessibilityValue(descriptor.choiceLabel(for: parameter.value) ?? "")
        .accessibilityAdjustableAction { direction in
            let step: Float = direction == .increment ? 1 : -1
            controller.setValue(parameter.value + step, for: parameter)
        }
    }

    private func segment(_ label: String, index: Int, width: CGFloat) -> some View {
        let isSelected = index == selectedIndex
        return Button {
            controller.setValue(descriptor.minValue + Float(index), for: parameter)
        } label: {
            Text(label)
                .font(.system(size: 10, weight: .semibold, design: .rounded))
                .foregroundStyle(isSelected ? Palette.accentHot : Palette.textSecondary)
                .lineLimit(1)
                .fixedSize()
                .frame(width: width, height: segmentHeight)
                .background {
                    if isSelected {
                        Capsule()
                            .fill(LinearGradient(colors: [Palette.isDark ? Color(white: 0.2) : Palette.surfaceTop, Palette.surfaceBottom],
                                                 startPoint: .top, endPoint: .bottom))
                            .overlay(Capsule().strokeBorder(Palette.accent.opacity(0.45), lineWidth: 1))
                            .shadow(color: Palette.accent.opacity(0.25), radius: 4)
                            .matchedGeometryEffect(id: "selection", in: selectionSpace)
                    }
                }
                .contentShape(Capsule())
        }
        .buttonStyle(.plain)
        .focusEffectDisabled()
    }

    /// Equal segments wide enough for the longest label (≈ 6.4 pt per
    /// character at 10 pt rounded semibold, plus padding).
    private func segmentWidth(for labels: [String]) -> CGFloat {
        let longest = labels.map(\.count).max() ?? 1
        return max(26, CGFloat(longest) * 6.4 + 14)
    }
}

/// Scrolling over a choice moves through its options, and stops at each end.
private struct ChoiceScrolling: ViewModifier {
    let parameter: ParameterState

    @Environment(EngineController.self) private var controller
    @State private var steps = ScrollSteps()

    func body(content: Content) -> some View {
        content
            .onHover(perform: hover)
            .onDisappear { hover(false) }
    }

    private func hover(_ inside: Bool) {
        let scrollID = "choice-\(parameter.descriptor.id)"
        if inside {
            steps.reset()
            let controller = controller, parameter = parameter, steps = steps
            ScrollWheelMonitor.shared.activate(scrollID) { delta, precise in
                let count = steps.take(delta, precise: precise)
                guard count != 0 else { return }
                controller.setValue(parameter.value + Float(count), for: parameter)
            }
        } else {
            ScrollWheelMonitor.shared.deactivate(scrollID)
        }
    }
}

extension View {
    fileprivate func scrollsChoice(_ parameter: ParameterState) -> some View {
        modifier(ChoiceScrolling(parameter: parameter))
    }
}

/// A choice with too many options for a row of segments, such as the ambient scenes.
struct ChoiceMenu: View {
    let parameter: ParameterState

    @Environment(EngineController.self) private var controller

    private var descriptor: ParameterDescriptor { parameter.descriptor }

    var body: some View {
        Menu {
            ForEach(Array(descriptor.choices.enumerated()), id: \.offset) { index, label in
                Button(label) {
                    controller.setValue(descriptor.minValue + Float(index), for: parameter)
                }
            }
        } label: {
            HStack(spacing: 8) {
                Text(descriptor.choiceLabel(for: parameter.value) ?? "")
                    .font(.system(size: 11, weight: .semibold, design: .rounded))
                    .foregroundStyle(Palette.accentHot)
                    .lineLimit(1)
                Spacer(minLength: 0)
                Image(systemName: "chevron.up.chevron.down")
                    .font(.system(size: 8, weight: .bold))
                    .foregroundStyle(Palette.textTertiary)
            }
            .padding(.horizontal, 12)
            .frame(width: 118, height: 26)
            .background(Capsule().fill(Palette.well.shadow(.inner(color: Palette.shadow(0.8), radius: 2, y: 1))))
            .overlay(Capsule().strokeBorder(Palette.accent.opacity(0.3), lineWidth: 1))
            .contentShape(Capsule())
        }
        .menuStyle(.borderlessButton)
        .menuIndicator(.hidden)
        .fixedSize()
        .help(descriptor.description)
        .scrollsChoice(parameter)
        .accessibilityLabel(descriptor.name)
        .accessibilityValue(descriptor.choiceLabel(for: parameter.value) ?? "")
    }
}
