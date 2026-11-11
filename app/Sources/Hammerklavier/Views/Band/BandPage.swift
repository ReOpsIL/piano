import AppKit
import SwiftUI

/// The band: choose a style and a chart, press Play, and play over it.
///
/// Laid out in cards like every other page: what to play and Play itself, the chart, the
/// players, and the feel and practice settings, which are set once and so stay folded away.
///
/// Learn to Comp turns the page into a lesson: its choices, and the chords falling onto the keys.
/// Stopped, a click on a chord of the chart shows it on the keys, to learn it before Play.
struct BandPage: View {
    @Environment(EngineController.self) private var controller
    @AppStorage("bandPracticeOpen") private var isPracticeOpen = false
    var body: some View {
        let band = controller.band
        return VStack(alignment: .leading, spacing: 10) {
            // What to play, and Play.
            HStack(alignment: .bottom, spacing: 10) {
                BandPlayButton(band: band)
                BandMenu(title: "Style", value: band.style.name, id: "band-style",
                         sections: Self.sections(band.styles.map { ($0.family, $0.name) }),
                         selected: band.style.index) { band.choose(style: $0) }
                BandLibraryButton(band: band)
                BandMenu(title: "Key", value: band.keyLabel(band.key), id: "band-key", width: 64,
                         sections: [("", (0..<12).map { ($0, band.keyLabel($0)) })],
                         selected: band.key) { band.choose(key: $0) }
                ScrubField(label: "Tempo", text: "\(Int(band.tempo))", value: Double(band.tempo), range: 40...300,
                           step: 1, defaultValue: Double(band.style.tempo), nudge: 1, height: BandCapsule.height) { controller.setTempo(Float($0)) }
                    .frame(width: 150)
                    .help("The one tempo: the band and the arpeggiators share it.")
                BandBalanceStrip(band: band)
                    .frame(width: 190)
                LedToggle(title: "Learn to Comp", symbol: "graduationcap", isOn: band.lesson.isOn) {
                    band.lesson.setOn(!band.lesson.isOn)
                }
                .help("A lesson in comping over the band: what to play on each chord, and when. Watch it played, then play it yourself.")
                Spacer(minLength: 0)
                if band.isPlaying {
                    Text(band.isCountingIn ? "COUNT-IN" : "CHORUS \(band.pass + 1)")
                        .font(Typography.caption)
                        .foregroundStyle(Palette.led)
                        .fixedSize()
                }
            }
            .bandCard()

            if band.lesson.isOn {
                CompLessonCard(lesson: band.lesson)
                    .bandCard()
                // Stopped, the chart takes the lane's place, to learn its chords from one click at a time.
                if band.isPlaying {
                    CompLane(band: band)
                        .frame(minHeight: 140, maxHeight: .infinity)
                } else {
                    BandChartView(band: band)
                        .bandCard()
                }
            } else {
                setup(band)
            }
        }
        .frame(maxWidth: .infinity, alignment: .leading)
        // In a lesson the lane takes what the cards leave, so the page fills the space above the keys.
        .containerRelativeFrame(.vertical, alignment: .top)
    }

    /// The chart, the players, and feel and practice.
    @ViewBuilder
    private func setup(_ band: BandModel) -> some View {
        BandChartView(band: band)
            .bandCard()

        HStack(alignment: .bottom, spacing: 8) {
            ForEach(BandPlayer.allCases) { player in
                BandPlayerStrip(player: player, band: band, sounds: sounds(for: player))
            }
            Spacer(minLength: 0)
        }
        .bandCard(title: "players")

        VStack(alignment: .leading, spacing: 10) {
            Button {
                withAnimation(.spring(response: 0.35, dampingFraction: 0.86)) { isPracticeOpen.toggle() }
            } label: {
                HStack(spacing: 6) {
                    Image(systemName: "chevron.right")
                        .font(.system(size: 8, weight: .bold))
                        .rotationEffect(.degrees(isPracticeOpen ? 90 : 0))
                    Text("feel & practice")
                        .groupLabelStyle()
                    if !isPracticeOpen {
                        Text(Self.practiceSummary(band))
                            .font(.system(size: 11))
                            .foregroundStyle(Palette.textTertiary)
                            .lineLimit(1)
                    }
                    Spacer(minLength: 0)
                }
                .foregroundStyle(Palette.textSecondary)
                .contentShape(Rectangle())
            }
            .buttonStyle(.plain)
            .focusEffectDisabled()
            .accessibilityLabel("Feel and practice")
            .accessibilityValue(isPracticeOpen ? "Shown" : "Hidden")
            if isPracticeOpen {
                practice(band)
                    .transition(.opacity)
            }
        }
        .bandCard()
    }

    @ViewBuilder
    private func practice(_ band: BandModel) -> some View {
        HStack(spacing: 8) {
            ScrubField(label: "Busy", text: Self.percent(band.busy), value: Double(band.busy), range: 0...1,
                       step: 0.01, defaultValue: 0.5, nudge: 0.05, height: BandCapsule.height) { band.setBusy(Float($0)) }
                .frame(width: 136)
                .help("How much the band plays: sparse at the bottom, busy at the top.")
            ScrubField(label: "Feel", text: Self.percent(band.feel), value: Double(band.feel), range: 0...1,
                       step: 0.01, defaultValue: 0.5, nudge: 0.05, height: BandCapsule.height) { band.setFeel(Float($0)) }
                .frame(width: 136)
                .help("How far timing and touch stray from exact.")
            ScrubField(label: "Swing", text: Self.percent(band.swing), value: Double(band.swing),
                       range: 0.5...0.75, step: 0.005, defaultValue: Double(band.style.swing), nudge: 0.01, height: BandCapsule.height) { band.setSwing(Float($0)) }
                .frame(width: 136)
                .help("How late the off-beats fall. A triplet swing is about 67%.")
            ScrubField(label: "Count-In", text: band.countIn == 0 ? "Off" : "\(band.countIn) bar", value: Double(band.countIn),
                       range: 0...4, step: 1, defaultValue: 0, nudge: 1, height: BandCapsule.height) { band.setCountIn(Int($0)) }
                .frame(width: 136)
            ScrubField(label: "Choruses", text: band.choruses == 0 ? "On" : "\(band.choruses)", value: Double(band.choruses),
                       range: 0...64, step: 1, defaultValue: 0, nudge: 1, height: BandCapsule.height) { band.setChoruses(Int($0)) }
                .frame(width: 136)
                .help("How many times round before it ends itself. At the bottom it goes on until you stop it.")
            ScrubField(label: "Climb", text: band.tempoClimb == 0 ? "Off" : "+\(Int(band.tempoClimb))", value: Double(band.tempoClimb),
                       range: 0...20, step: 1, defaultValue: 0, nudge: 1, height: BandCapsule.height) { band.setTempoClimb(Float($0)) }
                .frame(width: 136)
                .help("Beats per minute added each time round, to build up speed.")
            Spacer(minLength: 0)
        }
        HStack(spacing: 8) {
            BandMenu(title: "", value: "Keys: " + band.keyCycle.title, id: "band-cycle", width: 170,
                     sections: [("", BandKeyCycle.allCases.map { ($0.rawValue, $0.title) })],
                     selected: band.keyCycle.rawValue) { band.setKeyCycle(BandKeyCycle(rawValue: $0) ?? .off) }
                .help("Moves through the keys each time round, so a form gets played in all twelve.")
            BandMenu(title: "", value: band.playsIntro ? "Intro: Last 4 Bars" : "Intro: None", id: "band-intro", width: 170,
                     sections: [("", [(0, "Intro: None"), (1, "Intro: Last 4 Bars")])],
                     selected: band.playsIntro ? 1 : 0) { band.setPlaysIntro($0 == 1) }
                .help("Begin with the chart's last four bars, as a band brings a tune in. Not with a lesson or marked bars, or on a chart of fewer than eight bars.")
            BandMenu(title: "", value: band.endsWithTag ? "Ending: Tag" : "Ending: Last Chord", id: "band-ending", width: 170,
                     sections: [("", [(0, "Ending: Last Chord"), (1, "Ending: Tag")])],
                     selected: band.endsWithTag ? 1 : 0) { band.setEndsWithTag($0 == 1) }
                .help("End with a tag: the last four bars twice more, then the last chord. Not with a lesson or marked bars, or on a chart of fewer than eight bars.")
            Toggle(isOn: Binding(get: { band.followsLeftHand }, set: { band.setFollowsLeftHand($0) })) {
                Text("Left hand sets the chords")
                    .font(Typography.knobLabel)
                    .foregroundStyle(Palette.textSecondary)
            }
            .toggleStyle(.checkbox)
            .help("While the band plays, the chord held below middle C replaces the chart, and those keys do not sound.")
            Toggle(isOn: Binding(get: { band.chordOnKeys }, set: { band.setChordOnKeys($0) })) {
                Text("Chord on keys")
                    .font(Typography.knobLabel)
                    .foregroundStyle(Palette.textSecondary)
            }
            .toggleStyle(.checkbox)
            .help("While the band plays, the keyboard lights the notes of the chord it is on, the root strongest.")
            Toggle(isOn: Binding(get: { band.scaleOnKeys }, set: { band.setScaleOnKeys($0) })) {
                Text("Scale")
                    .font(Typography.knobLabel)
                    .foregroundStyle(Palette.textSecondary)
            }
            .toggleStyle(.checkbox)
            .help("While the band plays, marks with a small dot the notes of a scale that fits the chord it is on. With Chord on keys off, it shows the scale alone.")
            BandMenu(title: "", value: band.markRange.title, id: "band-mark-range", width: 130,
                     sections: [("", BandMarkRange.allCases.map { ($0.rawValue, $0.title) })],
                     selected: band.markRange.rawValue) { band.setMarkRange(BandMarkRange(rawValue: $0) ?? .oneOctave) }
                .disabled(!band.chordOnKeys && !band.scaleOnKeys)
                .opacity(band.chordOnKeys || band.scaleOnKeys ? 1 : 0.5)
                .help("Where the keyboard shows the chord and the scale: every octave, or one or two octaves from middle C.")
            Spacer(minLength: 0)
        }
    }

    /// What the folded card holds, in a line, so nothing set there is out of sight.
    private static func practiceSummary(_ band: BandModel) -> String {
        var parts = ["busy \(percent(band.busy))", "feel \(percent(band.feel))", "swing \(percent(band.swing))"]
        if band.countIn > 0 { parts.append("count-in \(band.countIn)") }
        if band.choruses > 0 { parts.append("\(band.choruses) choruses") }
        if band.tempoClimb > 0 { parts.append("climb +\(Int(band.tempoClimb))") }
        if band.keyCycle != .off { parts.append("keys \(band.keyCycle.title.lowercased())") }
        if band.followsLeftHand { parts.append("left hand sets the chords") }
        return parts.joined(separator: " · ")
    }

    private func sounds(for player: BandPlayer) -> [String] {
        let items = controller.library.items
        switch player {
        case .guitar: return items.filter { $0.category == "Guitars" }.map(\.name)
        case .bass: return items.filter { $0.category == "Basses" || ($0.category == "Bass & Leads" && $0.tags.contains("bass")) }.map(\.name)
        case .drums: return items.filter { $0.category == "Drums" }.map(\.name)
        case .keys: return items.filter { ["Grand Pianos", "Uprights & Vintage", "Electric Pianos"].contains($0.category) }.map(\.name)
        }
    }

    static func sections(_ entries: [(family: String, name: String)]) -> [(String, [(Int, String)])] {
        var sections: [(String, [(Int, String)])] = []
        for (index, entry) in entries.enumerated() {
            if sections.last?.0 == entry.family {
                sections[sections.count - 1].1.append((index, entry.name))
            } else {
                sections.append((entry.family, [(index, entry.name)]))
            }
        }
        return sections
    }

    private static func percent(_ value: Float) -> String { "\(Int((value * 100).rounded()))%" }
}

/// One player: on or off, which sound, how loud.
private struct BandPlayerStrip: View {
    let player: BandPlayer
    let band: BandModel
    let sounds: [String]

    var body: some View {
        let isPlaying = band.plays(player)
        HStack(alignment: .bottom, spacing: 4) {
            Button { band.toggleMute(player) } label: {
                Circle()
                    .fill(band.isMuted(player) ? Palette.well : Palette.led)
                    .overlay(Circle().strokeBorder(Palette.hairline, lineWidth: 1))
                    .frame(width: 12, height: 12)
                    .padding(.bottom, 7)
                    .contentShape(Rectangle())
            }
            .buttonStyle(.plain)
            .focusEffectDisabled()
            .help(band.isMuted(player) ? "\(player.title) is out: press to bring it back." : "Take \(player.title.lowercased()) out, and play that part yourself.")
            .accessibilityLabel("\(player.title) \(band.isMuted(player) ? "out" : "in")")

            BandMenu(title: player.title, value: isPlaying ? band.sound(of: player) : "Not in this style", id: "band-\(player.title)", width: 150,
                     sections: [("", Array(sounds.enumerated()).map { ($0.offset, $0.element) })],
                     selected: sounds.firstIndex(of: band.sound(of: player)) ?? -1) { band.setSound(sounds[$0], of: player) }
            let level = band.level(of: player)
            ScrubField(label: "", text: "\(Int(level))", value: Double(level), range: -30...6, step: 1,
                       defaultValue: 0, nudge: 1, height: BandCapsule.height) { band.setLevel(Float($0), of: player) }
                .frame(width: 92)
                .help("\(player.title) level in dB")
        }
        .opacity(isPlaying ? 1 : 0.45)
    }
}

/// Play, End and Stop. One press ends at the next bar on a last chord; a second stops at once.
struct BandPlayButton: View {
    let band: BandModel

    var body: some View {
        let label = band.isStarting ? "…" : band.isEnding ? "STOP" : band.isPlaying ? "END" : "PLAY"
        Button(action: band.togglePlay) {
            HStack(spacing: 6) {
                Image(systemName: band.isPlaying ? "stop.fill" : "play.fill")
                    .font(.system(size: 11, weight: .bold))
                Text(label)
                    .font(Typography.groupLabel)
                    .tracking(1.2)
            }
            .foregroundStyle(band.isPlaying ? Palette.led : Palette.accentHot)
            .frame(width: 78, height: BandCapsule.height)
            .background(Capsule().fill(Palette.well))
            .overlay(Capsule().strokeBorder(band.isPlaying ? Palette.led.opacity(0.5) : Palette.accent.opacity(0.4), lineWidth: 1))
            .contentShape(Capsule())
        }
        .buttonStyle(.plain)
        .focusEffectDisabled()
        .help(band.isPlaying ? "End on a last chord at the next bar. Press again to stop at once." : "Start the band")
        .accessibilityLabel(label)
    }
}

/// A labelled menu that also steps with the scroll wheel while the pointer is over it.
struct BandMenu: View {
    let title: String
    let value: String
    let id: String
    var width: CGFloat = 170
    let sections: [(String, [(Int, String)])]
    let selected: Int
    let choose: (Int) -> Void

    @State private var steps = ScrollSteps()

    var body: some View {
        VStack(alignment: .leading, spacing: 3) {
            if !title.isEmpty {
                Text(title)
                    .font(Typography.caption)
                    .foregroundStyle(Palette.textTertiary)
            }
            Menu {
                ForEach(sections, id: \.0) { section in
                    // An untitled group gets no Section: an empty heading still takes a line.
                    if section.0.isEmpty {
                        ForEach(section.1, id: \.0) { entry in
                            Button(entry.1) { choose(entry.0) }
                        }
                    } else {
                        Section(section.0) {
                            ForEach(section.1, id: \.0) { entry in
                                Button(entry.1) { choose(entry.0) }
                            }
                        }
                    }
                }
            } label: {
                BandCapsule(text: value, width: width, symbol: "chevron.up.chevron.down")
            }
            .menuStyle(.button)
            .buttonStyle(.plain)
            .menuIndicator(.hidden)
            .fixedSize()
        }
        .onHover(perform: hover)
        .onDisappear { hover(false) }
        .accessibilityLabel(title)
        .accessibilityValue(value)
    }

    private func hover(_ inside: Bool) {
        guard inside else {
            ScrollWheelMonitor.shared.deactivate(id)
            return
        }
        steps.reset()
        let steps = steps, order = sections.flatMap { $0.1.map(\.0) }, selected = selected, choose = choose
        var position = order.firstIndex(of: selected) ?? 0
        ScrollWheelMonitor.shared.activate(id) { delta, precise in
            let count = steps.take(delta, precise: precise)
            guard count != 0 else { return }
            let next = min(max(position + count, 0), order.count - 1)
            guard next != position else { return }
            position = next
            choose(order[next])
        }
    }
}

/// The look shared by the band's pickers.
struct BandCapsule: View {
    let text: String
    let width: CGFloat
    let symbol: String

    /// The height of every control on the band page, sliders included, so a row lines up.
    static let height: CGFloat = 26

    var body: some View {
        HStack(spacing: 8) {
            Text(text)
                .font(.system(size: 11, weight: .semibold, design: .rounded))
                .foregroundStyle(Palette.accentHot)
                .lineLimit(1)
            Spacer(minLength: 0)
            Image(systemName: symbol)
                .font(.system(size: 8, weight: .bold))
                .foregroundStyle(Palette.textTertiary)
        }
        .padding(.horizontal, 12)
        .frame(width: width, height: Self.height)
        .background(Capsule().fill(Palette.well))
        .overlay(Capsule().strokeBorder(Palette.accent.opacity(0.3), lineWidth: 1))
        .contentShape(Capsule())
    }
}

/// The chart, a bar to a cell, lit where the band has got to. Click two bars to go round them.
private struct BandChartView: View {
    let band: BandModel

    @State private var isEditing = false
    @State private var text = ""
    @State private var name = ""
    @FocusState private var focused: Bool

    private var columns: Int { band.bars.count > 16 ? 8 : 4 }

    var body: some View {
        VStack(alignment: .leading, spacing: 5) {
            if isEditing {
                HStack(spacing: 8) {
                    TextField("Dm7 G7 | Cmaj7 | Cmaj7", text: $text)
                        .textFieldStyle(.plain)
                        .font(.system(size: 13, weight: .medium, design: .rounded))
                        .foregroundStyle(Palette.textPrimary)
                        .focused($focused)
                        .onSubmit(use)
                        .padding(.horizontal, 10)
                        .frame(height: 28)
                        .recessedWell(cornerRadius: 8)
                    Button("Use", action: use).buttonStyle(.plain).foregroundStyle(Palette.accentHot)
                    Button("Cancel") { isEditing = false }.buttonStyle(.plain).foregroundStyle(Palette.textSecondary)
                }
                HStack(spacing: 8) {
                    TextField("Name, to keep it in My Charts", text: $name)
                        .textFieldStyle(.plain)
                        .font(.system(size: 12))
                        .foregroundStyle(Palette.textPrimary)
                        .padding(.horizontal, 10)
                        .frame(width: 260, height: 24)
                        .recessedWell(cornerRadius: 8)
                    Button("Save to My Charts") {
                        band.saveChart(named: name, chart: text)
                        if band.chartProblem == nil { isEditing = false }
                    }
                    .buttonStyle(.plain)
                    .foregroundStyle(Palette.accentHot)
                    Spacer()
                }
                Text(band.chartProblem ?? "Bars split by |, and chords share a bar evenly. A dot holds a chord: C . . G7")
                    .font(.system(size: 11))
                    .foregroundStyle(band.chartProblem == nil ? Palette.textTertiary : Palette.warning)
            } else {
                LazyVGrid(columns: Array(repeating: GridItem(.flexible(), spacing: 3), count: columns), spacing: 3) {
                    ForEach(Array(band.bars.enumerated()), id: \.offset) { index, chords in
                        cell(index, chords)
                    }
                }
                HStack(spacing: 12) {
                    Button("Edit chords") {
                        text = band.bars.joined(separator: " | ")
                        name = band.chart?.isUser == true ? band.chart?.name ?? "" : ""
                        band.clearChartProblem()
                        isEditing = true
                        focused = true
                    }
                    .buttonStyle(.plain)
                    .font(.system(size: 11))
                    .foregroundStyle(Palette.accent)
                    Text(footnote)
                        .font(.system(size: 11))
                        .foregroundStyle(Palette.textTertiary)
                        .lineLimit(1)
                    Spacer()
                }
            }
        }
    }

    private func cell(_ index: Int, _ chords: String) -> some View {
        let isHere = band.isPlaying && !band.isCountingIn && index == band.bar
        let inLoop = band.loop?.contains(index) == true
        let font = Font.system(size: columns > 4 ? 10 : 12, weight: .semibold, design: .rounded)
        return Group {
            if band.isPlaying {
                Button { band.tapBar(index) } label: {
                    Text(chords)
                        .font(font)
                        .foregroundStyle(isHere ? Palette.surfaceBottom : Palette.textPrimary)
                        .lineLimit(1)
                        .minimumScaleFactor(0.6)
                        .frame(maxWidth: .infinity, maxHeight: .infinity)
                        .contentShape(Rectangle())
                }
                .buttonStyle(.plain)
                .help("Click two bars to go round them while you practise.")
            } else {
                stoppedCell(index, chords, font: font)
            }
        }
        .frame(maxWidth: .infinity, minHeight: columns > 4 ? 18 : 22)
        .background(RoundedRectangle(cornerRadius: 5, style: .continuous)
            .fill(isHere ? Palette.accent : Palette.ink.opacity(0.04)))
        .overlay(RoundedRectangle(cornerRadius: 5, style: .continuous)
            .strokeBorder(inLoop ? Palette.led.opacity(0.7) : .clear, lineWidth: 1))
        .focusEffectDisabled()
    }

    /// Stopped, each chord of a bar is a button of its own that shows it on the keys; a bar with
    /// no chord of its own shows the one it holds. Shift-click still marks bars to go round.
    private func stoppedCell(_ index: Int, _ text: String, font: Font) -> some View {
        let words = text.split(separator: " ").map(String.init)
        let slots = band.chords(inBar: index)
        // Each word that is a chord, with its chord; a dot holds the one before.
        var next = 0
        let pieces: [(word: String, chord: Int?)] = words.map { word in
            guard word != ".", next < slots.count else { return (word, nil) }
            defer { next += 1 }
            return (word, slots[next])
        }
        return HStack(spacing: 0) {
            if pieces.isEmpty {
                chordButton(index, word: "", chord: band.chord(soundingAt: index), font: font)
            } else {
                ForEach(Array(pieces.enumerated()), id: \.offset) { _, piece in
                    if let chord = piece.chord {
                        chordButton(index, word: piece.word, chord: chord, font: font)
                    } else {
                        Text(piece.word)
                            .font(font)
                            .foregroundStyle(Palette.textTertiary)
                            .lineLimit(1)
                            .minimumScaleFactor(0.6)
                            .frame(maxWidth: .infinity, maxHeight: .infinity)
                            .contentShape(Rectangle())
                            .onTapGesture { tap(index, chord: nil) }
                    }
                }
            }
        }
    }

    private func chordButton(_ index: Int, word: String, chord: Int?, font: Font) -> some View {
        let isShown = chord != nil && chord == band.shownChord
        return Button { tap(index, chord: chord) } label: {
            Text(word)
                .font(font)
                .foregroundStyle(isShown ? Palette.led : Palette.textPrimary)
                .lineLimit(1)
                .minimumScaleFactor(0.6)
                .frame(maxWidth: .infinity, maxHeight: .infinity)
                .background(RoundedRectangle(cornerRadius: 4, style: .continuous)
                    .fill(isShown ? Palette.led.opacity(0.14) : .clear)
                    .padding(1))
                .contentShape(Rectangle())
        }
        .buttonStyle(.plain)
        .help("Click to see this chord on the keys. Shift-click two bars to go round them.")
        .accessibilityLabel(word.isEmpty ? "Bar \(index + 1), held" : word)
        .accessibilityAddTraits(isShown ? .isSelected : [])
    }

    /// A click shows a chord; with Shift it marks bars to go round, as a click does while playing.
    private func tap(_ index: Int, chord: Int?) {
        if NSEvent.modifierFlags.contains(.shift) {
            band.tapBar(index)
        } else {
            band.show(chord: chord)
        }
    }

    private var footnote: String {
        if band.loop != nil {
            return band.isPlaying ? "Going round the marked bars. Click a bar to clear." : "Going round the marked bars. Shift-click a bar to clear."
        }
        if !band.isPlaying, let shown = band.shownChord.map({ band.chartChords[$0] }) {
            return band.lesson.isOn && !shown.voicing.isEmpty
                ? "\(shown.name): \(BandChartNotes.names(shown.voicing)), as the lesson plays it. Click it again to hide."
                : "\(shown.name) on the keys. Click it again to hide; Shift-click bars to go round them."
        }
        if band.isPlaying { return band.style.description }
        return band.lesson.isOn
            ? "Click a chord to see the keys the lesson plays it on, then press Play. Shift-click two bars to go round them."
            : "Click a chord to see it on the keys. Shift-click two bars to go round them."
    }

    private func use() {
        band.setCustomChart(text)
        if band.chartProblem == nil { isEditing = false }
    }
}

extension View {
    /// A card of the Band page: the raised panel of the parameter cards, with an optional title.
    func bandCard(title: String? = nil) -> some View {
        VStack(alignment: .leading, spacing: 10) {
            if let title {
                Text(title).groupLabelStyle()
            }
            self
        }
        .padding(12)
        .frame(maxWidth: .infinity, alignment: .leading)
        .raisedPanel()
    }
}
