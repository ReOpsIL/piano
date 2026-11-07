import SwiftUI

/// The pages of parameter cards. Only one shows at a time, so the keyboard and
/// the parts stay in view however many controls an instrument has.
enum ParameterPage: String, CaseIterable, Identifiable {
    case macros = "Macros"
    case sound = "Sound"
    case body = "Body"
    case motion = "Mod & Voices"
    case arp = "Arp & Tempo"
    case effects = "Effects & Room"
    case ambience = "Ambience"
    case band = "Band"
    case keyboard = "Keyboard & Tuning"

    var id: String { rawValue }

    /// The page a parameter group belongs to. Anything not listed is part of
    /// the instrument itself, so a new instrument's groups land on Sound.
    static func of(group: String) -> ParameterPage {
        switch group {
        case "Scale", "Soundboard", "Case", "Microphones": .body
        case "Poly Mod", "Modulation", "Voices": .motion
        case "Tempo", "Arpeggiator": .arp
        case "Effects", "Room", "Output": .effects
        case "Ambience", "Surroundings": .ambience
        case "Keyboard", "Tuning": .keyboard
        default: .sound
        }
    }

    /// The pages an instrument has. Only acoustic pianos have a wooden body, and only the
    /// synthesizer has enough controls to need a second page for its modulation and voices.
    static func available(for instrument: Instrument) -> [ParameterPage] {
        allCases.filter { page in
            switch page {
            case .body: instrument == .acoustic
            case .motion: instrument == .synth
            default: true
            }
        }
    }
}

/// The parameter cards of the current page, generated from the engine's
/// parameter and group tables and filtered for the selected part's instrument.
///
/// Groups appear in `hk_group_get_info` order. A group (or parameter) is shown
/// only if its instrument mask contains the active instrument and it is not
/// hidden; the header-mounted master volume is excluded, and a group left
/// empty by the filtering disappears. Switching instruments (usually by
/// loading a preset) animates cards in and out and slides the rest into place.
struct ParameterArea: View {
    @Environment(EngineController.self) private var controller

    /// Parameters that live in the header instead of a card.
    static let headerParameterIDs: Set<String> = ["volume"]

    var body: some View {
        let instrument = controller.instrument
        // Leaving an instrument for one without this page shows Sound; the choice returns with it.
        let page = ParameterPage.available(for: instrument).contains(controller.parameterPage)
            ? controller.parameterPage : .sound
        let cards = controller.groups.compactMap { group -> (String, [ParameterState], Bool)? in
            guard ParameterPage.of(group: group.name) == page, instrument.isIncluded(in: group.instruments) else {
                return nil
            }
            let showsAdvanced = controller.advancedGroups.contains(group.name)
            let visible = group.visibleParameters(for: instrument, excluding: Self.headerParameterIDs,
                                                   showsAdvanced: showsAdvanced)
            return visible.isEmpty ? nil : (group.name, visible, group.hasAdvancedParameters(for: instrument))
        }
        VStack(spacing: 10) {
            ParameterPagePicker()
            Group {
                if page == .macros {
                    MacroRow()
                } else if page == .band {
                    BandPage()
                } else {
                    CardFlowLayout(spacing: 12) {
                        ForEach(cards, id: \.0) { name, parameters, hasAdvanced in
                            ParameterCard(name: name, parameters: parameters, hasAdvanced: hasAdvanced)
                                .transition(.opacity.combined(with: .scale(scale: 0.97)))
                        }
                    }
                }
            }
            .animation(.spring(response: 0.45, dampingFraction: 0.88), value: instrument)
            .animation(.spring(response: 0.45, dampingFraction: 0.88), value: page)
            .animation(.spring(response: 0.45, dampingFraction: 0.88), value: controller.advancedGroups)
        }
    }
}

/// The row of page tabs above the cards.
private struct ParameterPagePicker: View {
    @Environment(EngineController.self) private var controller

    private var shownPage: ParameterPage {
        ParameterPage.available(for: controller.instrument).contains(controller.parameterPage)
            ? controller.parameterPage : .sound
    }

    var body: some View {
        HStack(spacing: 14) {
            ForEach(ParameterPage.available(for: controller.instrument)) { page in
                let isSelected = shownPage == page
                Button {
                    controller.parameterPage = page
                } label: {
                    Text(page.rawValue.lowercased())
                        .font(Typography.groupLabel)
                        .tracking(1.6)
                        .lineLimit(1)
                        .fixedSize()
                        .foregroundStyle(isSelected ? Palette.accent : Palette.textSecondary)
                        .padding(.vertical, 3)
                        .overlay(alignment: .bottom) {
                            Capsule()
                                .fill(Palette.accent)
                                .frame(height: 1.5)
                                .opacity(isSelected ? 1 : 0)
                        }
                        .contentShape(Rectangle())
                }
                .buttonStyle(.plain)
                .focusEffectDisabled()
                .accessibilityAddTraits(isSelected ? [.isButton, .isSelected] : .isButton)
            }
            Spacer(minLength: 0)
            TransportBar()
        }
    }
}
