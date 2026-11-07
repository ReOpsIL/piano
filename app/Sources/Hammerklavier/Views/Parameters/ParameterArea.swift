import SwiftUI

/// The pages of parameter cards. Only one shows at a time, so the keyboard and
/// the parts stay in view however many controls an instrument has.
enum ParameterPage: String, CaseIterable, Identifiable {
    case sound = "Sound"
    case body = "Body"
    case motion = "Mod & Voices"
    case arp = "Arpeggiator"
    case effects = "Effects & Room"
    case ambience = "Ambience"
    case band = "Band"
    case keyboard = "Keyboard & Tuning"

    var id: String { rawValue }

    /// The pages of the sound itself, which carry the macro strip: every control a macro moves
    /// is on one of them, so the knobs it turns are in view.
    var showsMacros: Bool {
        switch self {
        case .sound, .body, .motion, .effects: true
        default: false
        }
    }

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
            // The tempo is the player's, set in the transport and on the Band page, not a card.
            guard group.name != "Tempo", ParameterPage.of(group: group.name) == page,
                  instrument.isIncluded(in: group.instruments) else {
                return nil
            }
            let showsAdvanced = controller.advancedGroups.contains(group.name)
            let visible = group.visibleParameters(for: instrument, excluding: Self.headerParameterIDs,
                                                   showsAdvanced: showsAdvanced)
            return visible.isEmpty ? nil : (group.name, visible, group.hasAdvancedParameters(for: instrument))
        }
        VStack(spacing: 10) {
            ParameterPagePicker()
            if page.showsMacros {
                // Its own view per page, so each page's handles report where they are.
                MacroStrip(page: page)
                    .id(page)
            }
            // The spectrum takes the room the cards leave. It is off unless asked for, but the
            // Effects & Room page has it whenever it fits: that is where the EQ and tone controls
            // are. There it gives way before the controls would have to scroll.
            Group {
                if showsSpectrum {
                    VStack(spacing: 10) {
                        fittedContent(page: page, cards: cards)
                            .layoutPriority(1)  // the controls first; the spectrum gets what is left
                        spectrum
                    }
                } else if page == .effects {
                    ViewThatFits(in: .vertical) {
                        VStack(spacing: 10) {
                            pageContent(page: page, cards: cards)
                                .layoutPriority(1)
                            spectrum
                        }
                        fittedContent(page: page, cards: cards)
                    }
                } else {
                    fittedContent(page: page, cards: cards)
                }
            }
            .animation(.spring(response: 0.45, dampingFraction: 0.88), value: instrument)
            .animation(.spring(response: 0.45, dampingFraction: 0.88), value: page)
            .animation(.spring(response: 0.45, dampingFraction: 0.88), value: controller.advancedGroups)
        }
        .frame(maxHeight: .infinity, alignment: .top)
        // The sliders' connections are drawn over the page, from each slider to its knobs.
        .overlay { MacroLinkLines(page: page) }
        .coordinateSpace(.named(MacroCanvas.space))
        .environment(macroCanvas)
    }

    @State private var macroCanvas = MacroCanvas()

    private var spectrum: some View {
        SpectrumView()
            .frame(minHeight: Self.spectrumMinHeight, maxHeight: Self.spectrumMaxHeight)
            .transition(.opacity)
    }

    /// The page, or the page in a scroll view if it is taller than the space, so the regions
    /// around it never move.
    private func fittedContent(page: ParameterPage, cards: [(String, [ParameterState], Bool)]) -> some View {
        ViewThatFits(in: .vertical) {
            pageContent(page: page, cards: cards)
            ScrollView(.vertical) { pageContent(page: page, cards: cards) }
                .scrollIndicators(.automatic)
        }
    }

    @AppStorage("showsSpectrum") private var showsSpectrum = false

    private static let spectrumMinHeight: CGFloat = 64
    private static let spectrumMaxHeight: CGFloat = 220

    @ViewBuilder
    private func pageContent(page: ParameterPage, cards: [(String, [ParameterState], Bool)]) -> some View {
        if page == .band {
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
            // Eight tabs and the transport only just fit the narrowest window, so they close up if not.
            ViewThatFits(in: .horizontal) {
                tabs(spacing: 14, tracking: 1.6)
                tabs(spacing: 10, tracking: 0.9)
                tabs(spacing: 8, tracking: 0.3)
            }
            Spacer(minLength: 0)
            SpectrumToggle(isForced: shownPage == .effects)
            TransportBar()
        }
    }

    private func tabs(spacing: CGFloat, tracking: CGFloat) -> some View {
        HStack(spacing: spacing) {
            ForEach(ParameterPage.available(for: controller.instrument)) { page in
                let isSelected = shownPage == page
                Button {
                    controller.parameterPage = page
                } label: {
                    Text(page.rawValue.lowercased())
                        .font(Typography.groupLabel)
                        .tracking(tracking)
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
                .accessibilityLabel(page.rawValue)
                .accessibilityAddTraits(isSelected ? [.isButton, .isSelected] : .isButton)
            }
        }
    }
}

/// Shows or hides the spectrum under the cards. On Effects & Room it shows when there is room.
private struct SpectrumToggle: View {
    let isForced: Bool
    @AppStorage("showsSpectrum") private var showsSpectrum = false

    var body: some View {
        let isShown = showsSpectrum || isForced
        Button { showsSpectrum.toggle() } label: {
            Image(systemName: "waveform.path")
                .font(.system(size: 11, weight: .semibold))
                .foregroundStyle(isShown ? Palette.accent : Palette.textTertiary)
                .frame(width: 22, height: 18)
                .contentShape(Rectangle())
        }
        .buttonStyle(.plain)
        .focusEffectDisabled()
        .help(isForced ? "The spectrum shows with the EQ when there is room. Click to keep it on every page."
              : showsSpectrum ? "Hide the spectrum" : "Show the spectrum under the controls")
        .accessibilityLabel("Spectrum")
        .accessibilityValue(isShown ? "Shown" : "Hidden")
    }
}
