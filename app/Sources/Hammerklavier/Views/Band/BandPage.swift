import SwiftUI

/// The band: choose a style and a chart, press Play, and play over it.
struct BandPage: View {
    @Environment(EngineController.self) private var controller

    var body: some View {
        let band = controller.band
        VStack(alignment: .leading, spacing: 12) {
            HStack(alignment: .center, spacing: 12) {
                BandPlayButton(band: band)
                BandMenu(title: "Style", value: band.style.name, id: "band-style",
                         sections: Self.sections(band.styles.map { ($0.family, $0.name) }),
                         selected: band.style.index) { band.choose(style: $0) }
                BandMenu(title: "Chords", value: band.progression?.name ?? "Your chart", id: "band-chords",
                         sections: Self.sections(band.progressions.map { ($0.family, $0.name) }),
                         selected: band.progression?.index ?? -1) { band.choose(progression: $0) }
                BandMenu(title: "Key", value: band.keyLabel(band.key), id: "band-key", width: 64,
                         sections: [("", (0..<12).map { ($0, band.keyLabel($0)) })],
                         selected: band.key) { band.choose(key: $0) }
                ScrubField(label: "Tempo", text: "\(Int(band.tempo))", value: Double(band.tempo), range: 40...300,
                           step: 1, defaultValue: Double(band.style.tempo), nudge: 1) { band.setTempo(Float($0)) }
                    .frame(width: 150)
                Spacer(minLength: 0)
            }
            Text(band.style.description)
                .font(.system(size: 11))
                .foregroundStyle(Palette.textSecondary)
                .lineLimit(1)

            BandChartView(band: band)

            HStack(spacing: 10) {
                BandMenu(title: "Guitar", value: band.guitarSound, id: "band-guitar", width: 160,
                         sections: named(guitars), selected: guitars.firstIndex(of: band.guitarSound) ?? -1) {
                    band.setGuitarSound(guitars[$0])
                }
                ScrubField(label: "Level", text: Self.decibels(band.guitarLevel), value: Double(band.guitarLevel),
                           range: -30...6, step: 1, defaultValue: -6, nudge: 1) { band.setGuitarLevel(Float($0)) }
                    .frame(width: 150)
                if band.style.hasBass {
                    BandMenu(title: "Bass", value: band.bassSound, id: "band-bass", width: 160,
                             sections: named(basses), selected: basses.firstIndex(of: band.bassSound) ?? -1) {
                        band.setBassSound(basses[$0])
                    }
                    ScrubField(label: "Level", text: Self.decibels(band.bassLevel), value: Double(band.bassLevel),
                               range: -30...6, step: 1, defaultValue: 0, nudge: 1) { band.setBassLevel(Float($0)) }
                        .frame(width: 150)
                }
                Spacer(minLength: 0)
            }

            HStack(spacing: 10) {
                ScrubField(label: "Busy", text: Self.percent(band.busy), value: Double(band.busy), range: 0...1,
                           step: 0.01, defaultValue: 0.5, nudge: 0.05) { band.setBusy(Float($0)) }
                    .frame(width: 150)
                    .help("How much the band plays: sparse at the bottom, busy at the top.")
                ScrubField(label: "Feel", text: Self.percent(band.feel), value: Double(band.feel), range: 0...1,
                           step: 0.01, defaultValue: 0.5, nudge: 0.05) { band.setFeel(Float($0)) }
                    .frame(width: 150)
                    .help("How far timing and touch stray from exact.")
                ScrubField(label: "Swing", text: Self.percent(band.swing), value: Double(band.swing),
                           range: 0.5...0.75, step: 0.005, defaultValue: Double(band.style.swing), nudge: 0.01) { band.setSwing(Float($0)) }
                    .frame(width: 150)
                    .help("How late the off-beats fall. A triplet swing is about 67%.")
                Toggle(isOn: Binding(get: { band.followsLeftHand }, set: { band.setFollowsLeftHand($0) })) {
                    Text("Left hand sets the chords")
                        .font(Typography.knobLabel)
                        .foregroundStyle(Palette.textSecondary)
                }
                .toggleStyle(.checkbox)
                .help("While the band plays, the chord held below middle C replaces the chart, and those keys do not sound.")
                Spacer(minLength: 0)
            }
        }
        .padding(14)
        .frame(maxWidth: .infinity, alignment: .leading)
        .recessedWell(cornerRadius: 12)
    }

    private var guitars: [String] {
        controller.library.items.filter { $0.category == "Guitars" }.map(\.name)
    }

    private var basses: [String] {
        controller.library.items.filter { $0.category == "Basses" || ($0.category == "Bass & Leads" && $0.tags.contains("bass")) }.map(\.name)
    }

    private func named(_ names: [String]) -> [(String, [(Int, String)])] {
        [("", Array(names.enumerated()).map { ($0.offset, $0.element) })]
    }

    private static func sections(_ entries: [(family: String, name: String)]) -> [(String, [(Int, String)])] {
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

    private static func decibels(_ value: Float) -> String {
        value > 0 ? "+\(Int(value)) dB" : "\(Int(value)) dB"
    }

    private static func percent(_ value: Float) -> String { "\(Int((value * 100).rounded()))%" }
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
            .frame(width: 78, height: 30)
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
private struct BandMenu: View {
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
            Text(title)
                .font(Typography.caption)
                .foregroundStyle(Palette.textTertiary)
            Menu {
                ForEach(sections, id: \.0) { section in
                    Section(section.0) {
                        ForEach(section.1, id: \.0) { entry in
                            Button(entry.1) { choose(entry.0) }
                        }
                    }
                }
            } label: {
                HStack(spacing: 8) {
                    Text(value)
                        .font(.system(size: 11, weight: .semibold, design: .rounded))
                        .foregroundStyle(Palette.accentHot)
                        .lineLimit(1)
                    Spacer(minLength: 0)
                    Image(systemName: "chevron.up.chevron.down")
                        .font(.system(size: 8, weight: .bold))
                        .foregroundStyle(Palette.textTertiary)
                }
                .padding(.horizontal, 12)
                .frame(width: width, height: 26)
                .background(Capsule().fill(Palette.well))
                .overlay(Capsule().strokeBorder(Palette.accent.opacity(0.3), lineWidth: 1))
                .contentShape(Capsule())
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

/// The chart, a bar to a cell, lit where the band has got to. Press Edit to type your own.
private struct BandChartView: View {
    let band: BandModel

    @State private var isEditing = false
    @State private var text = ""
    @FocusState private var focused: Bool

    private var columns: Int { band.bars.count > 16 ? 8 : 4 }

    var body: some View {
        VStack(alignment: .leading, spacing: 6) {
            if isEditing {
                HStack(spacing: 8) {
                    TextField("Dm7 G7 | Cmaj7 | Cmaj7", text: $text)
                        .textFieldStyle(.plain)
                        .font(.system(size: 13, weight: .medium, design: .rounded))
                        .foregroundStyle(Palette.textPrimary)
                        .focused($focused)
                        .onSubmit(commit)
                        .padding(.horizontal, 10)
                        .frame(height: 28)
                        .recessedWell(cornerRadius: 8)
                    Button("Use", action: commit).buttonStyle(.plain).foregroundStyle(Palette.accentHot)
                    Button("Cancel") { isEditing = false }.buttonStyle(.plain).foregroundStyle(Palette.textSecondary)
                }
                if let problem = band.chartProblem {
                    Text(problem).font(.system(size: 11)).foregroundStyle(Palette.warning)
                } else {
                    Text("Bars split by |, and chords share a bar evenly. A dot holds a chord: C . . G7")
                        .font(.system(size: 11)).foregroundStyle(Palette.textTertiary)
                }
            } else {
                LazyVGrid(columns: Array(repeating: GridItem(.flexible(), spacing: 4), count: columns), spacing: 4) {
                    ForEach(Array(band.bars.enumerated()), id: \.offset) { index, chords in
                        let isHere = band.isPlaying && index == band.bar
                        Text(chords)
                            .font(.system(size: columns > 4 ? 10 : 12, weight: .semibold, design: .rounded))
                            .foregroundStyle(isHere ? Palette.surfaceBottom : Palette.textPrimary)
                            .lineLimit(1)
                            .minimumScaleFactor(0.7)
                            .frame(maxWidth: .infinity, minHeight: columns > 4 ? 20 : 26)
                            .background(RoundedRectangle(cornerRadius: 5, style: .continuous)
                                .fill(isHere ? Palette.accent : Color.white.opacity(0.04)))
                    }
                }
                HStack {
                    Button("Edit chords") {
                        text = band.bars.joined(separator: " | ")
                        band.setCustomChartProblemCleared()
                        isEditing = true
                        focused = true
                    }
                    .buttonStyle(.plain)
                    .font(.system(size: 11))
                    .foregroundStyle(Palette.textSecondary)
                    Spacer()
                }
            }
        }
    }

    private func commit() {
        band.setCustomChart(text)
        if band.chartProblem == nil { isEditing = false }
    }
}
