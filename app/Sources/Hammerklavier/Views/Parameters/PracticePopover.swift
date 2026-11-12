import SwiftUI

/// The metronome icon by the transport, lit while a practice tool is on, and what it opens.
struct PracticeButton: View {
    @Environment(EngineController.self) private var controller
    @State private var isOpen = false

    var body: some View {
        let practice = controller.practice
        Button {
            isOpen.toggle()
        } label: {
            Image(systemName: practice.saved.metronome ? "metronome.fill" : "metronome")
                .font(.system(size: 11, weight: .semibold))
                .foregroundStyle(practice.isActive ? Palette.accent : Palette.textTertiary)
                .frame(width: 22, height: 18)
                .contentShape(Rectangle())
        }
        .buttonStyle(.plain)
        .focusEffectDisabled()
        .help("Practice: the metronome, and slowing down or looping a part of a take")
        .accessibilityLabel("Practice")
        .accessibilityValue(practice.isActive ? "On" : "Off")
        .popover(isPresented: $isOpen, arrowEdge: .bottom) {
            PracticePanel()
                .environment(controller)
        }
    }
}

private struct PracticePanel: View {
    @Environment(EngineController.self) private var controller

    var body: some View {
        let practice = controller.practice
        let take = controller.take
        VStack(alignment: .leading, spacing: 14) {
            section("metronome") {
                HStack(spacing: 10) {
                    LedToggle(title: "Click", isOn: practice.saved.metronome, action: practice.toggleMetronome)
                        .help("A click on every beat, the first of the bar higher. It is never in a take. (⇧⌘M)")
                    ScrubField(label: "Level", text: "\(Int((practice.saved.level * 100).rounded()))%",
                               value: Double(practice.saved.level), range: 0...1, step: 0.01, defaultValue: 0.6,
                               nudge: 0.1, height: 26) { practice.setLevel(Float($0)) }
                        .frame(width: 130)
                    Menu {
                        ForEach(PracticeModel.barLengths, id: \.self) { beats in
                            Button("\(beats) beats to the bar") { practice.setBeatsPerBar(beats) }
                        }
                    } label: {
                        BandCapsule(text: "\(practice.saved.beatsPerBar)/bar", width: 80)
                    }
                    .menuStyle(.button)
                    .buttonStyle(.plain)
                    .menuIndicator(.hidden)
                    .fixedSize()
                    .help("Beats to the bar: the first of them clicks higher.")
                }
                Text("At \(Int(controller.band.tempo.rounded())) BPM, the tempo by the transport. A take recorded with it on starts on a bar, so played back with it, it keeps time.")
                    .font(.system(size: 11))
                    .foregroundStyle(Palette.textSecondary)
                    .fixedSize(horizontal: false, vertical: true)
            }

            section("playback speed") {
                SegmentedChoice(options: PracticeModel.speeds.map { SegmentedChoice<Float>.Option($0, "\(Int(($0 * 100).rounded()))%") },
                                selection: Binding(get: { practice.saved.speed }, set: { practice.setSpeed($0) }))
                Text("For playing a take back slower, to learn it. The notes keep their pitch.")
                    .font(.system(size: 11))
                    .foregroundStyle(Palette.textSecondary)
            }

            section("loop a section") {
                if take.loadedLength > 0 {
                    HStack(spacing: 10) {
                        LedToggle(title: "Loop", isOn: practice.loopOn) { practice.setLoop(!practice.loopOn) }
                            .help("Plays the section round and round, from its start.")
                        Text("\(Self.time(practice.loopStart)) – \(Self.time(practice.loopEnd))")
                            .font(Typography.readout)
                            .monospacedDigit()
                            .foregroundStyle(practice.loopOn ? Palette.accentHot : Palette.textSecondary)
                        Spacer(minLength: 0)
                        Button("Start here") {
                            practice.setSection(start: take.seconds, end: practice.loopEnd, length: take.loadedLength)
                        }
                        .buttonStyle(.capsule)
                        .disabled(!take.isPlaying)
                        .help("The section starts where playback is now.")
                        Button("End here") {
                            practice.setSection(start: practice.loopStart, end: take.seconds, length: take.loadedLength)
                        }
                        .buttonStyle(.capsule)
                        .disabled(!take.isPlaying)
                        .help("The section ends where playback is now.")
                    }
                    SectionBar(length: take.loadedLength, start: practice.loopStart, end: practice.loopEnd,
                               position: take.isPlaying ? take.seconds : nil, isOn: practice.loopOn) { start, end in
                        practice.setSection(start: start, end: end, length: take.loadedLength)
                    }
                    .frame(height: 28)
                    Text("Drag the ends, or the section itself. \(take.loadedName.map { "Take: \($0)" } ?? "")")
                        .font(.system(size: 11))
                        .foregroundStyle(Palette.textSecondary)
                        .lineLimit(1)
                        .truncationMode(.middle)
                } else {
                    Text("Record a take, or open one from the … menu, to slow it down or loop a part of it.")
                        .font(.system(size: 11))
                        .foregroundStyle(Palette.textSecondary)
                        .fixedSize(horizontal: false, vertical: true)
                }
            }
        }
        .padding(16)
        .frame(width: 420)
        .background(Palette.surfaceBottom)
    }

    private func section(_ title: String, @ViewBuilder content: () -> some View) -> some View {
        VStack(alignment: .leading, spacing: 8) {
            Text(title)
                .font(Typography.groupLabel)
                .tracking(Typography.captionTracking)
                .foregroundStyle(Palette.textTertiary)
            content()
        }
    }

    static func time(_ seconds: Double) -> String {
        let tenths = Int((seconds * 10).rounded())
        return String(format: "%d:%02d.%d", tenths / 600, (tenths / 10) % 60, tenths % 10)
    }
}

/// The take from end to end, the section on it with a handle at each end, and where playback is.
private struct SectionBar: View {
    let length: Double
    let start: Double
    let end: Double
    /// Where playback is, if it is playing.
    let position: Double?
    let isOn: Bool
    let onChange: (Double, Double) -> Void

    private enum Grip { case start, end, whole }
    @State private var grip: Grip?
    @State private var dragFrom: (start: Double, end: Double, x: CGFloat)?

    var body: some View {
        GeometryReader { geometry in
            let width = max(geometry.size.width, 1)
            let x = { (seconds: Double) in CGFloat(seconds / max(length, 0.001)) * width }
            ZStack(alignment: .leading) {
                Capsule().fill(Palette.well).frame(height: 8)
                Rectangle()
                    .fill((isOn ? Palette.accent : Palette.textTertiary).opacity(isOn ? 0.55 : 0.3))
                    .frame(width: max(x(end) - x(start), 2), height: 8)
                    .offset(x: x(start))
                handle.offset(x: x(start) - 4)
                handle.offset(x: x(end) - 4)
                if let position {
                    Rectangle()
                        .fill(Palette.textPrimary)
                        .frame(width: 1.5, height: 20)
                        .offset(x: x(position))
                }
            }
            .frame(height: geometry.size.height)
            .contentShape(Rectangle())
            .gesture(
                DragGesture(minimumDistance: 0)
                    .onChanged { value in
                        if dragFrom == nil {
                            // The nearer end, unless the press is well inside the section: then all of it.
                            let a = abs(value.startLocation.x - x(start)), b = abs(value.startLocation.x - x(end))
                            let inside = value.startLocation.x > x(start) + 8 && value.startLocation.x < x(end) - 8
                            grip = inside && min(a, b) > 10 ? .whole : a <= b ? .start : .end
                            dragFrom = (start, end, value.startLocation.x)
                        }
                        guard let from = dragFrom, let grip else { return }
                        let moved = Double((value.location.x - from.x) / width) * length
                        switch grip {
                        case .start: onChange(from.start + moved, from.end)
                        case .end: onChange(from.start, from.end + moved)
                        case .whole:
                            let span = from.end - from.start
                            let a = min(max(from.start + moved, 0), length - span)
                            onChange(a, a + span)
                        }
                    }
                    .onEnded { _ in
                        dragFrom = nil
                        grip = nil
                    }
            )
        }
        .accessibilityElement()
        .accessibilityLabel("Loop section")
        .accessibilityValue("\(Int(start)) to \(Int(end)) seconds")
    }

    private var handle: some View {
        RoundedRectangle(cornerRadius: 2)
            .fill(isOn ? Palette.accentHot : Palette.textSecondary)
            .frame(width: 8, height: 20)
    }
}
