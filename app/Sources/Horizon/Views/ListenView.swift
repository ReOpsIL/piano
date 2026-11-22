import DreamKit
import SwiftUI

/// The main window: the session across the top, the scale circle, and the piece now with its
/// controls. Mock: docs/world-dream-app.md, "The screens", screen 1.
struct ListenView: View {
    @Environment(HorizonModel.self) private var model
    @AppStorage("showsFlow") private var showsFlow = false
    @AppStorage("flowStyle") private var flowStyle = FlowStyle.light
    @State private var sheet: Sheet?

    /// The screens that open over the window.
    enum Sheet: String, Identifiable {
        case choose, scale
        var id: String { rawValue }
    }

    private var isFlowing: Bool { showsFlow || HorizonLaunchOptions.showsFlow }
    private var style: FlowStyle { HorizonLaunchOptions.flowStyle ?? flowStyle }

    var body: some View {
        VStack(spacing: 0) {
            HeaderBar(showsFlow: Binding(get: { isFlowing }, set: { showsFlow = $0 }),
                      style: Binding(get: { style }, set: { flowStyle = $0 }),
                      sheet: $sheet)
            Divider().overlay(Palette.hairline)
            if isFlowing && style == .timeline {
                // The timeline runs the whole width, under the piece and its controls.
                VStack(alignment: .leading, spacing: 22) {
                    NowPlaying(isWide: true)
                    TimelineFlowView()
                        .frame(minHeight: 180, maxHeight: .infinity)
                }
                .padding(.horizontal, 44)
                .padding(.vertical, 24)
                .frame(maxWidth: .infinity, maxHeight: .infinity)
            } else {
                HStack(alignment: .center, spacing: 44) {
                    Group {
                        if isFlowing {
                            FlowView()
                        } else {
                            ScaleCircle(dream: model.dream)
                        }
                    }
                    .frame(minWidth: 300, maxWidth: 440)
                    NowPlaying()
                        .frame(maxWidth: 560, alignment: .leading)
                }
                .padding(.horizontal, 44)
                .padding(.vertical, 28)
                .frame(maxWidth: .infinity, maxHeight: .infinity)
            }
            Divider().overlay(Palette.hairline)
            SettingsBar()
        }
        .background(LinearGradient(colors: [Palette.backgroundTop, Palette.backgroundBottom], startPoint: .top, endPoint: .bottom))
        .sheet(item: $sheet) { sheet in
            switch sheet {
            case .choose: ChooseView().environment(model)
            case .scale: ScaleView().environment(model)
            }
        }
        .onAppear { if let opening = HorizonLaunchOptions.sheet { sheet = Sheet(rawValue: opening) } }
        .overlay(alignment: .top) {
            if let problem = model.problem {
                Text(problem)
                    .font(Typography.control)
                    .foregroundStyle(Palette.warning)
                    .padding(8)
                    .background(Capsule().fill(Palette.well))
                    .padding(.top, 54)
            }
        }
    }
}

// MARK: - Header

private struct HeaderBar: View {
    @Environment(HorizonModel.self) private var model
    @Binding var showsFlow: Bool
    @Binding var style: FlowStyle
    @Binding var sheet: ListenView.Sheet?

    var body: some View {
        HStack(spacing: 18) {
            Text("HORIZON")
                .font(Typography.wordmark)
                .tracking(Typography.wordmarkTracking)
                .foregroundStyle(Palette.textPrimary)
                .padding(.leading, 70)  // clear of the traffic lights
            Spacer()
            SessionPicker()
            Spacer()
            HStack(spacing: 8) {
                Button("Choose") { sheet = .choose }
                    .buttonStyle(.capsule)
                    .help("Every mood, by tradition, with ragas by time of day")
                Button("Scale") { sheet = .scale }
                    .buttonStyle(.capsule)
                    .help("The scale playing, each note at its true pitch, and another scale to choose")
                FlowSwitch(isOn: $showsFlow, style: $style)
            }
        }
        .padding(.horizontal, 20)
        .frame(height: 52)
    }
}

/// The five sessions as capsules; the one chosen is lit.
struct SessionPicker: View {
    @Environment(HorizonModel.self) private var model
    var isCompact = false

    var body: some View {
        HStack(spacing: 6) {
            ForEach(Session.allCases) { session in
                let isOn = session == model.session
                Button { model.choose(session) } label: {
                    Text(session.title)
                        .foregroundStyle(isOn ? Palette.accentHot : Palette.textSecondary)
                        .frame(minWidth: isCompact ? 0 : 58)
                }
                .buttonStyle(CapsuleButtonStyle(isCompact: isCompact, isLit: isOn))
                .help(session.summary)
                .accessibilityAddTraits(isOn ? .isSelected : [])
            }
        }
    }
}

/// Flow on or off, and beside it a menu of how it shows the music: as light or as a timeline.
/// Choosing a style turns Flow on.
private struct FlowSwitch: View {
    @Binding var isOn: Bool
    @Binding var style: FlowStyle
    @State private var isHovering = false

    var body: some View {
        HStack(spacing: 4) {
            LedToggle(title: isOn ? "Flow · \(style.title)" : "Flow", symbol: style.symbol, isOn: isOn) { isOn.toggle() }
                .help(isOn ? "Back to the scale circle" : style.help)
            Menu {
                ForEach(FlowStyle.allCases) { choice in
                    Button {
                        style = choice
                        isOn = true
                    } label: {
                        Label(choice.title, systemImage: isOn && style == choice ? "checkmark" : choice.symbol)
                    }
                    .help(choice.help)
                }
            } label: {
                Image(systemName: "chevron.down")
                    .font(.system(size: 9, weight: .semibold))
                    .foregroundStyle(Palette.textSecondary)
                    .frame(width: 22, height: Control.height)
                    .controlCapsule(isLit: isHovering)
            }
            .menuStyle(.button)
            .buttonStyle(.plain)
            .menuIndicator(.hidden)
            .fixedSize()
            .onHover { isHovering = $0 }
            .help("How Flow shows the music: light round a circle, or a running timeline")
            .accessibilityLabel("Flow style")
        }
    }
}

// MARK: - Now playing

private struct NowPlaying: View {
    @Environment(HorizonModel.self) private var model
    /// Beside the timeline: the piece on the left and the transport on the right, with no
    /// coming-up notes (the timeline shows them) and no other moods (Choose has them).
    var isWide = false

    var body: some View {
        if isWide {
            HStack(alignment: .bottom, spacing: 44) {
                VStack(alignment: .leading, spacing: 16) {
                    title(size: 44)
                    piece
                }
                .frame(maxWidth: 600, alignment: .leading)
                Transport()
                    .frame(maxWidth: 440)
            }
            .frame(maxWidth: .infinity, alignment: .leading)
        } else {
            VStack(alignment: .leading, spacing: 22) {
                title(size: 56)
                piece
                Transport()
                ComingUp()
                OtherMoods()
            }
        }
    }

    private func title(size: CGFloat) -> some View {
        let dream = model.dream
        return VStack(alignment: .leading, spacing: 8) {
                Text(([model.session.title, dream.mood?.tradition.isEmpty == false ? dream.mood!.tradition : "Dream mood"]
                      + (dream.mood?.cycle.isEmpty == false ? [dream.mood!.cycle] : [])).joined(separator: " · ").uppercased())
                    .font(Typography.groupLabel)
                    .tracking(Typography.groupTracking)
                    .foregroundStyle(Tradition.of(dream.mood).colour)
                Text(dream.mood?.name ?? "Dream")
                    .font(.system(size: size, weight: .regular, design: .serif))
                    .foregroundStyle(Palette.textPrimary)
                Text(dream.mood?.description ?? "")
                    .font(.system(size: 14))
                    .foregroundStyle(Palette.textSecondary)
                    .fixedSize(horizontal: false, vertical: true)
            }
    }

    private var piece: some View {
        Text("This piece: " + model.dream.pieceDescription)
            .font(.system(size: 13))
            .foregroundStyle(Palette.textPrimary)
            .padding(.horizontal, 14)
            .padding(.vertical, 11)
            .frame(maxWidth: .infinity, alignment: .leading)
            .recessedWell(cornerRadius: 10)
    }
}

/// Play or fade, the clock, a new piece and saving to a file.
private struct Transport: View {
    @Environment(HorizonModel.self) private var model

    var body: some View {
        let dream = model.dream
        HStack(spacing: 16) {
            PlayButton(dream: dream, size: 64)
            VStack(alignment: .leading, spacing: 2) {
                Text(model.clock)
                    .font(.system(size: 30, weight: .medium, design: .rounded).monospacedDigit())
                    .foregroundStyle(Palette.textPrimary)
                Text(model.clockCaption)
                    .font(.system(size: 12))
                    .foregroundStyle(Palette.textSecondary)
            }
            Spacer()
            Button { dream.newPiece() } label: {
                Label("New piece", systemImage: "dice")
            }
            .buttonStyle(.capsule)
            .help("Another piece in this mood")
            SaveMenu(dream: dream)
        }
    }
}

/// Play, or fade out; pressed again while fading, it stops at once.
struct PlayButton: View {
    let dream: DreamModel
    let size: CGFloat

    var body: some View {
        let label = dream.isStarting ? "Starting" : dream.isEnding ? "Stop" : dream.isPlaying ? "Fade out" : "Play"
        Button(action: dream.togglePlay) {
            Image(systemName: dream.isPlaying && !dream.isEnding ? "pause.fill" : dream.isEnding ? "stop.fill" : "play.fill")
                .font(.system(size: size * 0.32, weight: .bold))
                .foregroundStyle(Color(red: 0.10, green: 0.07, blue: 0.02))
                .frame(width: size, height: size)
                .background(Circle().fill(dream.isStarting ? Palette.accentDeep : Palette.accent))
                .glow(Palette.accent, radius: 10, opacity: dream.isPlaying ? 0.5 : 0)
        }
        .buttonStyle(.plain)
        .focusEffectDisabled()
        .help(dream.isPlaying ? "Fade out over a few seconds. Press again to stop at once." : "Play")
        .accessibilityLabel(label)
    }
}

private struct SaveMenu: View {
    let dream: DreamModel

    var body: some View {
        if let progress = dream.exportProgress {
            Button { dream.cancelExport() } label: {
                Text("Saving \(Int(progress * 100)) %")
            }
            .buttonStyle(.capsule)
            .help("Click to cancel")
        } else {
            Menu {
                ForEach(DreamModel.exportLengths, id: \.self) { minutes in
                    Button("\(minutes) Minutes…") { dream.export(minutes: minutes) }
                }
            } label: {
                Text("Save to file").font(Typography.control).foregroundStyle(Palette.textPrimary).selectFrame()
            }
            .menuStyle(.button)
            .buttonStyle(.plain)
            .menuIndicator(.hidden)
            .fixedSize()
            .help("This piece as an audio file of the length you choose, fading out at its end.")
        }
    }
}

/// The phrase's next notes, nearest first and brightest.
private struct ComingUp: View {
    @Environment(HorizonModel.self) private var model

    var body: some View {
        let next = model.dream.nowPlaying.phraseNext
        VStack(alignment: .leading, spacing: 8) {
            Text("COMING UP")
                .font(Typography.caption)
                .tracking(Typography.captionTracking)
                .foregroundStyle(Palette.textTertiary)
            HStack(spacing: 8) {
                if next.isEmpty {
                    Text(model.dream.isPlaying ? "A rest" : "—")
                        .font(.system(size: 13))
                        .foregroundStyle(Palette.textTertiary)
                }
                let scale = TrueScale(dream: model.dream)
                ForEach(Array(next.enumerated()), id: \.offset) { index, note in
                    Text(NoteName.tuned(home: scale.home, cents: scale.cents(ofMIDI: note)))
                        .font(.system(size: 13, weight: index == 0 ? .semibold : .regular))
                        .foregroundStyle(index == 0 ? Palette.accentHot : Palette.textPrimary.opacity(1 - Double(index) * 0.15))
                        .padding(.horizontal, 12)
                        .padding(.vertical, 5)
                        .background(Capsule().fill(index == 0 ? Palette.accentHot.opacity(0.15) : Palette.ink.opacity(0.06 - Double(index) * 0.008)))
                }
            }
            .frame(height: 26)
        }
    }
}

/// The session's other moods, to move to in one click.
private struct OtherMoods: View {
    @Environment(HorizonModel.self) private var model

    var body: some View {
        let moods = model.moods(for: model.session)
        VStack(alignment: .leading, spacing: 8) {
            Text("ALSO FOR \(model.session.title.uppercased())")
                .font(Typography.caption)
                .tracking(Typography.captionTracking)
                .foregroundStyle(Palette.textTertiary)
            HStack(spacing: 6) {
                ForEach(moods, id: \.index) { mood in
                    let isOn = mood.index == model.dream.saved.mood
                    Button { model.dream.choose(mood: mood.index) } label: {
                        Text(mood.name).foregroundStyle(isOn ? Palette.accentHot : Palette.textPrimary)
                    }
                    .buttonStyle(CapsuleButtonStyle(isLit: isOn))
                    .help(mood.description)
                }
            }
        }
    }
}

// MARK: - Settings

/// Key, length, density, tuning and binaural beat along the bottom.
private struct SettingsBar: View {
    @Environment(HorizonModel.self) private var model

    var body: some View {
        let dream = model.dream
        HStack(alignment: .top, spacing: 22) {
            Setting(title: "KEY") {
                SelectMenu(value: ScaleCircle.noteNames[dream.key], isEnabled: dream.saved.tuning.key == nil) {
                    ForEach(0..<12, id: \.self) { key in
                        Button(ScaleCircle.noteNames[key]) { dream.choose(key: key) }
                    }
                }
            }
            Setting(title: "LENGTH") {
                SelectMenu(value: Session.timerTitle(dream.saved.minutes)) {
                    ForEach(model.session.timers, id: \.self) { minutes in
                        Button(Session.timerTitle(minutes)) { dream.setMinutes(minutes) }
                    }
                }
            }
            Setting(title: "DENSITY") {
                TrackSlider(value: Binding(get: { Double(dream.saved.density) }, set: { dream.setDensity(Float($0)) }),
                            range: 0...1, resting: Double(model.session.density))
                    .frame(width: 140, height: Control.height)
            }
            Setting(title: "TUNING") {
                SelectMenu(value: dream.saved.tuning.title) {
                    ForEach(DreamModel.Tuning.allCases, id: \.self) { tuning in
                        Button(tuning.title) { dream.setTuning(tuning) }
                    }
                }
            }
            Setting(title: "BINAURAL (HEADPHONES)") {
                SelectMenu(value: dream.saved.beat.title) {
                    ForEach(DreamModel.Beat.allCases, id: \.self) { beat in
                        Button(beat.title) { dream.setBeat(beat) }
                    }
                }
            }
            Spacer()
        }
        .padding(.horizontal, 44)
        .padding(.vertical, 16)
        .background(Palette.shadow(0.25))
    }
}

private struct Setting<Content: View>: View {
    let title: String
    @ViewBuilder let content: Content

    var body: some View {
        VStack(alignment: .leading, spacing: 6) {
            Text(title)
                .font(Typography.caption)
                .tracking(Typography.captionTracking)
                .foregroundStyle(Palette.textTertiary)
            content
        }
    }
}

/// A select box (see `SelectBox`): the value, and a menu of choices.
struct SelectMenu<Items: View>: View {
    let value: String
    var isEnabled = true
    @ViewBuilder let items: Items

    var body: some View {
        Menu { items } label: {
            Text(value).font(Typography.control).foregroundStyle(Palette.textPrimary).selectFrame()
        }
        .menuStyle(.button)
        .buttonStyle(.plain)
        .menuIndicator(.hidden)
        .fixedSize()
        .disabled(!isEnabled)
    }
}
