import SwiftUI

/// Dream: choose a mood, press Play, and let it play. A page of its own beside Band: it plays on
/// the band's parts, so starting either stops the other.
struct DreamPage: View {
    @Environment(EngineController.self) private var controller

    @State private var isNaming = false
    @State private var name = ""

    var body: some View {
        let dream = controller.dream
        VStack(alignment: .leading, spacing: 10) {
            VStack(alignment: .leading, spacing: 10) {
                HStack(alignment: .bottom, spacing: 10) {
                    DreamPlayButton(dream: dream)
                    BandMenu(title: "Mood", value: dream.mood?.name ?? "", id: "dream-mood", width: 140,
                             sections: Self.moodSections(dream),
                             selected: dream.saved.mood) { dream.choose(mood: $0) }
                        .help(dream.mood.map { "\($0.description) A playing dream starts again in a new mood." } ?? "")
                    BandMenu(title: "Key", value: DreamModel.keyNames[dream.key], id: "dream-key", width: 64,
                             sections: [("", (0..<12).map { ($0, DreamModel.keyNames[$0]) })],
                             selected: dream.key) { dream.choose(key: $0) }
                        .disabled(dream.saved.tuning.key != nil)
                        .help(dream.saved.tuning.key != nil ? "174 Hz is a home of its own: F." : "Home. A new key arrives with the next chord.")
                    BandMenu(title: "Scale", value: dream.scale?.name ?? "Mood's own", id: "dream-scale", width: 130,
                             sections: Self.scaleSections(dream),
                             selected: dream.saved.scale) { dream.setScale($0) }
                        .help("Play the mood in another scale: the modes, the minors, pentatonic and blues, or a jazz scale. It arrives with the next chord. Mood's own keeps its scale, and a raga's or maqam's tuning.")
                    ScrubField(label: "Density", text: "\(Int((dream.saved.density * 100).rounded()))%",
                               value: Double(dream.saved.density), range: 0...1, step: 0.01, defaultValue: 0.5, nudge: 0.05,
                               height: BandCapsule.height) { dream.setDensity(Float($0)) }
                        .frame(width: 140)
                        .help("Sparse at the bottom: one phrase and long silences. Fuller at the top: three phrases and a richer pad. Sections still move it up and down.")
                    BandMenu(title: "Timer", value: Self.timerLabel(dream.saved.minutes), id: "dream-timer", width: 100,
                             sections: [("", DreamModel.timers.map { ($0, Self.timerLabel($0)) })],
                             selected: dream.saved.minutes) { dream.setMinutes($0) }
                        .help("Fades out over the last minute and a half, and stops. Counted from Play.")
                    DreamCapsuleButton(title: "New piece", symbol: "dice", action: dream.newPiece)
                        .help("Another piece in the same mood: other sounds, surroundings, mode and phrases. The same piece always comes back from the same number.")
                    piecesMenu(dream)
                    Spacer(minLength: 0)
                    if let breathingIn = dream.breathingIn {
                        Text(breathingIn ? "Breathe in" : "Breathe out")
                            .font(Typography.control)
                            .foregroundStyle(Palette.textSecondary)
                            .contentTransition(.opacity)
                            .animation(.easeInOut(duration: 0.6), value: breathingIn)
                            .help("In while the pad swells, out while it falls.")
                    }
                    if dream.isPlaying {
                        Text(Self.clock(dream))
                            .font(Typography.readout)
                            .foregroundStyle(dream.isEnding ? Palette.textTertiary : Palette.led)
                            .monospacedDigit()
                            .help(dream.remainingSeconds == nil ? "Playing for" : "Time left")
                    }
                }
                HStack(spacing: 10) {
                    BandMenu(title: "", value: "Tuning: " + dream.saved.tuning.title, id: "dream-tuning", width: 150,
                             sections: [("", DreamModel.Tuning.allCases.map { ($0.rawValue, $0.title) })],
                             selected: dream.saved.tuning.rawValue) { dream.setTuning(DreamModel.Tuning(rawValue: $0) ?? .concert) }
                        .help("The dream's own tuning; your keyboard sound keeps its own. 174 Hz tunes F below middle C to 174 Hz, and plays in F.")
                    BandMenu(title: "", value: "Beats: " + dream.saved.beat.title, id: "dream-beat", width: 170,
                             sections: [("", DreamModel.Beat.allCases.map { ($0.rawValue, $0.title) })],
                             selected: dream.saved.beat.rawValue) { dream.setBeat(DreamModel.Beat(rawValue: $0) ?? .off) }
                        .help("A binaural beat: a soft tone in each ear, a few hertz apart, heard as a slow pulse. Needs headphones.")
                    exportControl(dream)
                    Text(pieceLine(dream))
                        .font(.system(size: 11))
                        .foregroundStyle(Palette.textTertiary)
                        .lineLimit(1)
                        .truncationMode(.tail)
                    Spacer(minLength: 0)
                }
                HStack(spacing: 8) {
                    Text("play along")
                        .groupLabelStyle()
                        .fixedSize()
                        .help("How the dream answers you at the keyboard.")
                    ForEach(DreamModel.Listen.allCases) { listen in
                        LedToggle(title: listen.title, symbol: listen.symbol, isOn: dream.isListening(listen)) {
                            dream.toggle(listen)
                        }
                        .help(listen.help)
                    }
                    Spacer(minLength: 0)
                }
            }
            .bandCard()

            DreamTimeline(dream: dream)
                .frame(minHeight: 140, maxHeight: .infinity)
        }
        .frame(maxWidth: .infinity, alignment: .leading)
        // The timeline takes what the card leaves, so the page fills the space above the keys.
        .containerRelativeFrame(.vertical, alignment: .top)
        .alert("Keep this piece", isPresented: $isNaming) {
            TextField("Name", text: $name)
            Button("Keep") { dream.keep(named: name) }
            Button("Cancel", role: .cancel) {}
        } message: {
            Text("It comes back exactly as it began: the mood, key, tuning and number.")
        }
    }

    /// The first moods, then those of each tradition under its name.
    private static func moodSections(_ dream: DreamModel) -> [(String, [(Int, String)])] {
        var sections: [(String, [(Int, String)])] = []
        for mood in dream.moods {
            if let last = sections.indices.last, sections[last].0 == mood.tradition {
                sections[last].1.append((mood.index, mood.name))
            } else {
                sections.append((mood.tradition, [(mood.index, mood.name)]))
            }
        }
        return sections
    }

    /// The mood's own, then the scales by family.
    private static func scaleSections(_ dream: DreamModel) -> [(String, [(Int, String)])] {
        var sections: [(String, [(Int, String)])] = []
        for scale in dream.scales {
            if let last = sections.indices.last, sections[last].0 == scale.family {
                sections[last].1.append((scale.index, scale.name))
            } else {
                sections.append((scale.family, [(scale.index, scale.name)]))
            }
        }
        return sections
    }

    private func pieceLine(_ dream: DreamModel) -> String {
        var line = "This piece: " + dream.pieceDescription
        if let mood = dream.mood, !mood.cycle.isEmpty, dream.scale == nil { line += " · drums in \(mood.cycle)" }
        if dream.isPlaying, dream.home >= 0, dream.home != dream.key {
            line += " · wandered to \(DreamModel.keyNames[dream.home]) for a while"
        }
        return line
    }

    private func piecesMenu(_ dream: DreamModel) -> some View {
        Menu {
            Button("Keep This Piece…") {
                name = dream.suggestedName
                isNaming = true
            }
            if !dream.pieces.isEmpty {
                Divider()
                ForEach(dream.pieces) { piece in
                    Button {
                        dream.load(piece)
                    } label: {
                        if piece.matches(dream.saved) {
                            Label(piece.name, systemImage: "checkmark")
                        } else {
                            Text(piece.name)
                        }
                    }
                }
            }
            if let current = dream.currentPiece {
                Divider()
                Button("Forget “\(current.name)”", role: .destructive) { dream.forget(current) }
            }
        } label: {
            BandCapsule(text: dream.currentPiece?.name ?? "Pieces", width: 150)
        }
        .menuStyle(.button)
        .buttonStyle(.plain)
        .menuIndicator(.hidden)
        .fixedSize()
        .help("Keep a piece you like, and come back to it.")
    }

    /// Save to a file, or how far a save has got, with a click to cancel it.
    @ViewBuilder
    private func exportControl(_ dream: DreamModel) -> some View {
        if let progress = dream.exportProgress {
            DreamCapsuleButton(title: "Saving \(Int(progress * 100))%", symbol: "xmark", action: dream.cancelExport)
                .help("Rendering the piece to a file, faster than it plays. Click to cancel.")
        } else {
            Menu {
                ForEach(DreamModel.exportLengths, id: \.self) { minutes in
                    Button(minutes < 60 ? "\(minutes) Minutes…" : minutes == 60 ? "1 Hour…" : "\(minutes) Minutes…") {
                        dream.export(minutes: minutes)
                    }
                }
            } label: {
                BandCapsule(text: "Save to file", width: 120)
            }
            .menuStyle(.button)
            .buttonStyle(.plain)
            .menuIndicator(.hidden)
            .fixedSize()
            .help("This piece as an audio file (AAC) of the length you choose, fading out at its end: for a playlist, or your phone at night. The dream playing now carries on.")
        }
    }

    private static func timerLabel(_ minutes: Int) -> String { minutes == 0 ? "Endless" : "\(minutes) min" }

    /// Time left on a timer, or time played without one.
    private static func clock(_ dream: DreamModel) -> String {
        let seconds = dream.remainingSeconds ?? dream.seconds
        let text = String(format: "%d:%02d", seconds / 60, seconds % 60)
        return dream.remainingSeconds == nil ? text : "\(text) left"
    }
}

/// Play, Stop with a fade, or Stop at once while fading.
private struct DreamPlayButton: View {
    let dream: DreamModel

    var body: some View {
        let label = dream.isStarting ? "…" : dream.isEnding ? "Stop" : dream.isPlaying ? "Fade" : "Play"
        Button(action: dream.togglePlay) {
            HStack(spacing: 6) {
                Image(systemName: dream.isPlaying ? "stop.fill" : "play.fill")
                    .font(.system(size: 10, weight: .bold))
                Text(label)
            }
            .foregroundStyle(dream.isPlaying ? Palette.led : Palette.accentHot)
            .frame(minWidth: 54)
        }
        .buttonStyle(CapsuleButtonStyle(tint: dream.isPlaying ? Palette.led : nil))
        .focusEffectDisabled()
        .help(dream.isPlaying ? "Fade out over a few seconds. Press again to stop at once." : "Start a dream")
        .accessibilityLabel(label)
    }
}

/// A small capsule button of the Dream page.
struct DreamCapsuleButton: View {
    let title: String
    let symbol: String
    let action: () -> Void

    var body: some View {
        Button(action: action) {
            HStack(spacing: 6) {
                Image(systemName: symbol)
                    .font(.system(size: 10, weight: .semibold))
                Text(title)
            }
        }
        .buttonStyle(.capsule)
        .focusEffectDisabled()
        .accessibilityLabel(title)
    }
}
