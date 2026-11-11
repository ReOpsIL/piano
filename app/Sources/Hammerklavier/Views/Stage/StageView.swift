import SwiftUI

/// The screen to play from: what is playing, what comes next and the chord, in type large enough
/// to read from the stool, with little that can be mis-clicked. Arrow keys step the set.
struct StageView: View {
    @Environment(EngineController.self) private var controller
    @State private var isEditing = false

    var body: some View {
        ZStack {
            LinearGradient(colors: [Palette.backgroundTop, Palette.backgroundBottom], startPoint: .top, endPoint: .bottom)
                .ignoresSafeArea()
            HStack(alignment: .top, spacing: 26) {
                SetColumn(isEditing: $isEditing)
                    .frame(width: 280)
                VStack(alignment: .leading, spacing: 18) {
                    StageTopBar(isEditing: $isEditing)
                    Spacer(minLength: 8)
                    NowPlaying()
                    Spacer(minLength: 8)
                    VStack(spacing: 10) {
                        ForEach(controller.macroPages) { page in
                            MacroStrip(page: page, isEditable: false, trackHeight: 26)
                        }
                    }
                    MorphStrip()
                        .frame(height: 44)
                }
            }
            .padding(.horizontal, 30)
            .padding(.top, 44)
            .padding(.bottom, 26)
        }
    }
}

/// The top right: leave, edit, and the health of the audio.
private struct StageTopBar: View {
    @Environment(EngineController.self) private var controller
    @Binding var isEditing: Bool

    var body: some View {
        HStack(spacing: 16) {
            Text(controller.selectedPartHint)
                .font(Typography.caption)
                .tracking(1.2)
                .foregroundStyle(Palette.textTertiary)
            Spacer()
            LoopControls()
            PerformanceReadout()
            Button("Edit Set") { isEditing.toggle() }
            Button("Leave Stage View") { controller.isStageViewOpen = false }
                .help("Esc also leaves")
        }
        .controlSize(.small)
    }
}

/// The patch, what follows it and the chord.
private struct NowPlaying: View {
    @Environment(EngineController.self) private var controller

    var body: some View {
        VStack(alignment: .leading, spacing: 10) {
            if let song = controller.setLists.song {
                Text(song.name)
                    .font(.system(size: 24, weight: .medium, design: .rounded))
                    .foregroundStyle(Palette.textSecondary)
                    .lineLimit(1)
            }
            Text(controller.presetName)
                .font(.system(size: 76, weight: .semibold, design: .rounded))
                .foregroundStyle(Palette.textPrimary)
                .lineLimit(2)
                .minimumScaleFactor(0.5)
            if let next = controller.nextPatchName {
                Text("next: \(next)")
                    .font(.system(size: 26, weight: .regular, design: .rounded))
                    .foregroundStyle(Palette.accent)
                    .lineLimit(1)
            }
            Text(controller.chordDisplay.chord?.name ?? " ")
                .font(.system(size: 110, weight: .semibold, design: .rounded))
                .foregroundStyle(controller.chordDisplay.isDimmed ? Palette.textTertiary : Palette.accentHot)
                .lineLimit(1)
                .minimumScaleFactor(0.5)
        }
    }
}

/// The set on the left, or the favourites if there is no set yet.
private struct SetColumn: View {
    @Environment(EngineController.self) private var controller
    @Binding var isEditing: Bool

    var body: some View {
        let sets = controller.setLists
        VStack(alignment: .leading, spacing: 10) {
            if isEditing {
                SetListHeader()
            } else {
                Text(sets.current?.name ?? "Favourites")
                    .font(Typography.groupLabel)
                    .tracking(1.6)
                    .foregroundStyle(Palette.textTertiary)
            }
            ScrollViewReader { scroller in
                ScrollView(.vertical, showsIndicators: false) {
                    VStack(alignment: .leading, spacing: 4) {
                        if sets.current == nil || (sets.songs.isEmpty && !isEditing) {
                            ForEach(controller.favoriteItems) { item in
                                row(item.name, isCurrent: item.reference == controller.loadedPreset) { controller.load(item) }
                            }
                        }
                        ForEach(Array(sets.songs.enumerated()), id: \.element.id) { index, song in
                            if isEditing {
                                SongEditor(song: song)
                            } else {
                                row(song.name, isCurrent: index == sets.songIndex) { sets.select(song: song.id) }
                                    .id(song.id)
                            }
                        }
                    }
                }
                .onChange(of: sets.songIndex) { _, _ in
                    if let id = sets.song?.id { withAnimation { scroller.scrollTo(id, anchor: .center) } }
                }
            }
            if isEditing {
                Button("Add Song with This Patch") {
                    sets.addSong(named: "Song \(sets.songs.count + 1)", first: controller.loadedPreset)
                }
                StepControlEditor()
            } else {
                Text("→ next  ← back  ↓ next song  ↑ last song")
                    .font(Typography.caption)
                    .foregroundStyle(Palette.textTertiary)
            }
        }
    }

    private func row(_ title: String, isCurrent: Bool, action: @escaping () -> Void) -> some View {
        Button(action: action) {
            Text(title)
                .font(.system(size: 17, weight: isCurrent ? .semibold : .regular, design: .rounded))
                .foregroundStyle(isCurrent ? Palette.accentHot : Palette.textSecondary)
                .lineLimit(1)
                .frame(maxWidth: .infinity, alignment: .leading)
                .padding(.horizontal, 10)
                .frame(height: 34)
                .background(RoundedRectangle(cornerRadius: 8, style: .continuous)
                    .fill(isCurrent ? Palette.ink.opacity(0.07) : .clear))
                .contentShape(Rectangle())
        }
        .buttonStyle(.plain)
        .focusEffectDisabled()
    }
}

/// Which set is open, and new, rename and delete.
private struct SetListHeader: View {
    @Environment(EngineController.self) private var controller

    var body: some View {
        let sets = controller.setLists
        HStack(spacing: 6) {
            if sets.lists.isEmpty {
                Text("No set yet").foregroundStyle(Palette.textSecondary)
            } else {
                Picker("Set", selection: Binding(get: { sets.selectedID ?? UUID() }, set: { sets.selectList($0) })) {
                    ForEach(sets.lists) { Text($0.name).tag($0.id) }
                }
                .labelsHidden()
            }
            Button("New") { sets.addList(named: "Set \(sets.lists.count + 1)") }
            if sets.current != nil {
                Button("Delete", role: .destructive) { sets.deleteList() }
            }
        }
        .controlSize(.small)
        if sets.current != nil {
            TextField("Set name", text: Binding(get: { sets.current?.name ?? "" }, set: { sets.renameList(to: $0) }))
                .textFieldStyle(.roundedBorder)
                .controlSize(.small)
        }
    }
}

/// One song while editing: its name, its patches and where it sits.
private struct SongEditor: View {
    let song: SetSong
    @Environment(EngineController.self) private var controller

    var body: some View {
        let sets = controller.setLists
        VStack(alignment: .leading, spacing: 4) {
            HStack(spacing: 4) {
                TextField("Song", text: Binding(get: { song.name }, set: { sets.renameSong(song.id, to: $0) }))
                    .textFieldStyle(.roundedBorder)
                Button { sets.moveSong(song.id, by: -1) } label: { Image(systemName: "chevron.up") }
                    .accessibilityLabel("Move \(song.name) up")
                Button { sets.moveSong(song.id, by: 1) } label: { Image(systemName: "chevron.down") }
                    .accessibilityLabel("Move \(song.name) down")
                Button { sets.deleteSong(song.id) } label: { Image(systemName: "trash") }
                    .accessibilityLabel("Delete \(song.name)")
            }
            ForEach(Array(song.patches.enumerated()), id: \.offset) { index, patch in
                HStack {
                    Text(patch.name)
                        .font(Typography.caption)
                        .foregroundStyle(Palette.textSecondary)
                        .lineLimit(1)
                    Spacer()
                    Button { sets.removePatch(at: index, from: song.id) } label: { Image(systemName: "minus.circle") }
                        .buttonStyle(.plain)
                        .accessibilityLabel("Remove \(patch.name)")
                }
                .padding(.leading, 8)
            }
            Button("Add Current Patch") {
                if let patch = controller.loadedPreset { sets.addPatch(patch, to: song.id) }
            }
            .disabled(controller.loadedPreset == nil)
            HStack(spacing: 4) {
                Image(systemName: "music.quarternote.3")
                    .foregroundStyle(song.band == nil ? Palette.textTertiary : Palette.accent)
                    .accessibilityHidden(true)
                Text(song.bandSummary ?? "Band as it is")
                    .font(Typography.caption)
                    .foregroundStyle(song.band == nil ? Palette.textTertiary : Palette.textSecondary)
                    .lineLimit(1)
                Spacer()
                Button(song.band == nil ? "Remember the Band" : "Update") {
                    sets.setBand(controller.band.settingsSnapshot, summary: controller.band.settingsSummary, for: song.id)
                }
                .help("Keep the band's style, chart, key, tempo and sounds with this song. Going to the song sets the band up again.")
                if song.band != nil {
                    Button { sets.setBand(nil, summary: nil, for: song.id) } label: { Image(systemName: "xmark.circle") }
                        .buttonStyle(.plain)
                        .accessibilityLabel("Forget the band for \(song.name)")
                }
            }
            .padding(.leading, 8)
        }
        .controlSize(.small)
        .padding(8)
        .background(RoundedRectangle(cornerRadius: 8, style: .continuous).fill(Palette.ink.opacity(0.04)))
    }
}

/// How the set can be stepped from the instrument.
private struct StepControlEditor: View {
    @Environment(EngineController.self) private var controller

    var body: some View {
        let sets = controller.setLists
        VStack(alignment: .leading, spacing: 6) {
            Toggle("Two pedal taps step the set", isOn: Binding(
                get: { sets.step.doubleTapPedal },
                set: { value in
                    var step = sets.step
                    step.doubleTapPedal = value
                    sets.setStep(step)
                }))
            HStack {
                Text(stepLabel(sets.step))
                    .font(Typography.caption)
                    .foregroundStyle(Palette.textSecondary)
                Spacer()
                if controller.isLearningStep {
                    Button("Cancel") { controller.cancelStepLearn() }
                } else {
                    Button("Learn") { controller.learnStepControl() }
                    if sets.step.note != nil || sets.step.controller != nil {
                        Button("Clear") {
                            var step = sets.step
                            step.note = nil
                            step.controller = nil
                            sets.setStep(step)
                        }
                    }
                }
            }
            if controller.isLearningStep {
                Text("Press a key or move a controller.")
                    .font(Typography.caption)
                    .foregroundStyle(Palette.accent)
            }
        }
        .controlSize(.small)
    }

    private func stepLabel(_ step: StepControl) -> String {
        if let note = step.note { return "Steps on MIDI note \(note)" }
        if let controller = step.controller { return "Steps on MIDI CC \(controller)" }
        return "No MIDI step control"
    }
}
