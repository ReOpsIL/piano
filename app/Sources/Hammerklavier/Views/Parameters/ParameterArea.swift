import SwiftUI

/// The pages of parameter cards. Only one shows at a time, so the keyboard and
/// the parts stay in view however many controls an instrument has.
///
/// The tabs follow this order: first the patch's own pages, then the arpeggiator, a way of
/// playing it, and last the players that play by themselves on the band's parts.
enum ParameterPage: String, CaseIterable, Identifiable {
    case sound = "Sound"
    case body = "Body"
    case motion = "Mod & Voices"
    case effects = "Effects & Room"
    case ambience = "Ambience"
    case keyboard = "Keyboard & Tuning"
    case arp = "Arpeggiator"
    case band = "Band"
    case dream = "Dream"
    /// The acoustic piano's calibration: never a tab, shown in the voicing panel only.
    case calibration = "Calibration"

    var id: String { rawValue }

    /// The groups of the piano's calibration, which only the voicing panel shows.
    static let calibrationGroups: Set<String> = ["Hammer Physics", "String Physics", "Bridge Physics", "Board Physics"]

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
        if calibrationGroups.contains(group) { return .calibration }
        return switch group {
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
            case .calibration: false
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
            //
            // Measured once per layout rather than with ViewThatFits: that lays the whole page out
            // once per candidate, every time anything in the window changes size, and kept the main
            // thread half busy with nothing playing.
            ControlsOverSpectrum(spacing: 10, spectrumHeight: Self.spectrumMinHeight...Self.spectrumMaxHeight,
                                 keepsSpectrum: showsSpectrum) {
                ScrollView(.vertical) { pageContent(page: page, cards: cards) }
                    .scrollBounceBehavior(.basedOnSize)
                    .scrollIndicators(.automatic)
                if showsSpectrum || page == .effects {
                    SpectrumView()
                        .clipped()
                        .transition(.opacity)
                }
            }
            // A new page appears at once; a new instrument's cards and an opened card still move.
            .animation(.spring(response: 0.45, dampingFraction: 0.88), value: instrument)
            .animation(.spring(response: 0.45, dampingFraction: 0.88), value: controller.advancedGroups)
        }
        .frame(maxHeight: .infinity, alignment: .top)
        // The sliders' connections are drawn over the page, from each slider to its knobs.
        .overlay { MacroLinkLines(page: page) }
        .coordinateSpace(.named(MacroCanvas.space))
        .environment(macroCanvas)
    }

    @State private var macroCanvas = MacroCanvas()

    @AppStorage("showsSpectrum") private var showsSpectrum = false

    private static let spectrumMinHeight: CGFloat = 64
    private static let spectrumMaxHeight: CGFloat = 220

    @ViewBuilder
    private func pageContent(page: ParameterPage, cards: [(String, [ParameterState], Bool)]) -> some View {
        if page == .band {
            BandPage()
        } else if page == .dream {
            DreamPage()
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
            // The tabs and the transport only just fit the narrowest window, so the tabs close up
            // when there is less room.
            tabs
                .layoutPriority(1)
            SoundEditButtons()
            Spacer(minLength: 0)
            SpectrumToggle(isForced: shownPage == .effects)
            TransportBar()
        }
    }

    /// Letter spacing of the tab names: as wide as the narrowest window allows.
    private static let tracking: CGFloat = 0.9

    private var tabs: some View {
        TabRowLayout(spacing: 6...14) {
            ForEach(ParameterPage.available(for: controller.instrument)) { page in
                let isSelected = shownPage == page
                Button {
                    controller.parameterPage = page
                } label: {
                    Text(page.rawValue.lowercased())
                        .font(Typography.groupLabel)
                        .tracking(Self.tracking)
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

/// The page's controls, with the spectrum under them in the room they leave.
///
/// The controls are measured once at the width given. The spectrum shows only if the room left is
/// at least the smallest it can be drawn, so it gives way before the controls would scroll, unless
/// the player asked to keep it: then it stays at its smallest and the controls scroll instead.
/// With one subview this is simply the controls, filling the region.
struct ControlsOverSpectrum: Layout {
    var spacing: CGFloat
    var spectrumHeight: ClosedRange<CGFloat>
    var keepsSpectrum: Bool

    func sizeThatFits(proposal: ProposedViewSize, subviews: Subviews, cache: inout ()) -> CGSize {
        guard let controls = subviews.first else { return .zero }
        let ideal = controls.sizeThatFits(ProposedViewSize(width: proposal.width, height: nil))
        return CGSize(width: proposal.width ?? ideal.width, height: proposal.height ?? ideal.height)
    }

    func placeSubviews(in bounds: CGRect, proposal: ProposedViewSize, subviews: Subviews, cache: inout ()) {
        guard let controls = subviews.first else { return }
        var spectrum: CGFloat = 0
        var controlsHeight = bounds.height
        if subviews.count > 1 {
            let needed = controls.sizeThatFits(ProposedViewSize(width: bounds.width, height: nil)).height
            let room = bounds.height - needed - spacing
            if room >= spectrumHeight.lowerBound {
                spectrum = min(room, spectrumHeight.upperBound)
                controlsHeight = needed  // the spectrum sits right under the cards
            } else if keepsSpectrum {
                spectrum = spectrumHeight.lowerBound
                controlsHeight = max(bounds.height - spectrum - spacing, 0)
            }
        }
        controls.place(at: bounds.origin, anchor: .topLeading,
                       proposal: ProposedViewSize(width: bounds.width, height: controlsHeight))
        for index in subviews.indices.dropFirst() {
            // A spectrum with no room is placed at no size, which draws nothing.
            subviews[index].place(at: CGPoint(x: bounds.minX, y: bounds.minY + controlsHeight + (spectrum > 0 ? spacing : 0)),
                                  anchor: .topLeading, proposal: ProposedViewSize(width: bounds.width, height: spectrum))
        }
    }
}

/// The page tabs in a row, as far apart as the room allows within `spacing`.
private struct TabRowLayout: Layout {
    var spacing: ClosedRange<CGFloat>

    private func widths(_ subviews: Subviews) -> [CGFloat] {
        subviews.map { $0.sizeThatFits(.unspecified).width }
    }

    private func gap(for width: CGFloat?, widths: [CGFloat]) -> CGFloat {
        guard widths.count > 1 else { return 0 }
        guard let width, width.isFinite else { return spacing.upperBound }
        let free = (width - widths.reduce(0, +)) / CGFloat(widths.count - 1)
        return min(max(free, spacing.lowerBound), spacing.upperBound)
    }

    func sizeThatFits(proposal: ProposedViewSize, subviews: Subviews, cache: inout ()) -> CGSize {
        let widths = widths(subviews)
        let gap = gap(for: proposal.width, widths: widths)
        let height = subviews.map { $0.sizeThatFits(.unspecified).height }.max() ?? 0
        return CGSize(width: widths.reduce(0, +) + gap * CGFloat(max(widths.count - 1, 0)), height: height)
    }

    func placeSubviews(in bounds: CGRect, proposal: ProposedViewSize, subviews: Subviews, cache: inout ()) {
        let widths = widths(subviews)
        let gap = gap(for: bounds.width, widths: widths)
        var x = bounds.minX
        for (subview, width) in zip(subviews, widths) {
            subview.place(at: CGPoint(x: x, y: bounds.midY), anchor: .leading, proposal: .unspecified)
            x += width + gap
        }
    }
}
