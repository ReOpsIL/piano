import SwiftUI

/// MIDI status: an activity LED plus the connected source name(s). Click it for the keyboard's
/// settings: the inputs and the touch.
struct MIDIIndicator: View {
    @Environment(EngineController.self) private var controller
    @State private var showsPanel = false

    var body: some View {
        let names = controller.midi.sourceNames
        Button {
            showsPanel.toggle()
        } label: {
            HStack(spacing: 7) {
                LED(isOn: controller.midi.activity)
                VStack(alignment: .leading, spacing: 1) {
                    Text("midi")
                        .font(Typography.caption)
                        .tracking(1.2)
                        .foregroundStyle(Palette.textTertiary)
                        .fixedSize()
                    Text(summary(names))
                        .font(Typography.readout)
                        .foregroundStyle(names.isEmpty ? Palette.textTertiary : Palette.textSecondary)
                        .lineLimit(1)
                        .frame(maxWidth: 150, alignment: .leading)
                }
            }
            .fixedSize()
            .contentShape(Rectangle())
        }
        .buttonStyle(.plain)
        .focusEffectDisabled()
        .help((names.isEmpty ? "No MIDI sources connected" : "Connected: " + names.joined(separator: ", "))
              + ". Click for the keyboard's touch.")
        .accessibilityLabel("MIDI")
        .accessibilityValue(names.isEmpty ? "No input" : names.joined(separator: ", "))
        .popover(isPresented: $showsPanel, arrowEdge: .bottom) {
            KeyboardPanel(names: names).environment(controller)
        }
    }

    private func summary(_ names: [String]) -> String {
        switch names.count {
        case 0: "No input"
        case 1: names[0]
        default: "\(names[0]) +\(names.count - 1)"
        }
    }
}

/// The keyboard's settings: where MIDI comes from, and how hard a key must be played.
private struct KeyboardPanel: View {
    @Environment(EngineController.self) private var controller
    let names: [String]
    /// Set when Yours was chosen with nothing to fit it to: a fit needs a keyboard to play.
    @State private var asksForKeyboard = false

    var body: some View {
        let model = controller.midiSettings
        VStack(alignment: .leading, spacing: 10) {
            Text("Keyboard")
                .font(Typography.groupLabel)
                .foregroundStyle(Palette.textPrimary)

            Text(names.isEmpty ? "No MIDI input connected." : names.joined(separator: "\n"))
                .font(Typography.readout)
                .foregroundStyle(names.isEmpty ? Palette.textTertiary : Palette.textSecondary)
                .fixedSize(horizontal: false, vertical: true)

            Divider()

            Text("Touch")
                .font(Typography.caption)
                .tracking(1.2)
                .foregroundStyle(Palette.textTertiary)

            Picker("Touch", selection: Binding(get: { model.touch.kind }, set: { kind in
                guard kind == .fitted, !model.hasFit else { asksForKeyboard = false; model.choose(kind); return }
                if names.isEmpty { asksForKeyboard = true } else { model.startFit() }
            })) {
                ForEach(KeyboardTouch.Kind.allCases, id: \.self) { kind in
                    Text(kind.title).tag(kind)
                }
            }
            .pickerStyle(.segmented)
            .labelsHidden()

            if asksForKeyboard && names.isEmpty {
                Text("Connect a keyboard to fit the touch to your playing.")
                    .font(Typography.caption)
                    .foregroundStyle(Palette.textSecondary)
                    .fixedSize(horizontal: false, vertical: true)
            }

            HStack(alignment: .top, spacing: 12) {
                TouchCurve(table: model.touch.table(), last: model.lastKey?.raw)
                    .frame(width: 84, height: 84)
                    .accessibilityHidden(true)
                VStack(alignment: .leading, spacing: 6) {
                    Text(description(of: model.touch.kind))
                        .font(Typography.caption)
                        .foregroundStyle(Palette.textSecondary)
                        .fixedSize(horizontal: false, vertical: true)
                    if let last = model.lastKey {
                        Text("Last key \(last.raw) → \(last.heard)")
                            .font(Typography.readout)
                            .foregroundStyle(Palette.textPrimary)
                            .accessibilityLabel("Last key sent \(last.raw), heard as \(last.heard)")
                    }
                }
            }

            if let step = model.fitting {
                FitStepView(step: step, count: model.stepCount, cancel: model.cancelFit)
            } else {
                Button(model.hasFit ? "Fit to My Playing Again…" : "Fit to My Playing…", action: model.startFit)
                    .disabled(names.isEmpty)
                    .help(names.isEmpty ? "Connect a keyboard to fit the touch to your playing." : "Play a few notes softly, normally and loudly, and the touch is fitted to them.")
            }

            Divider()

            SecondKeyboardSection(model: model)

            Divider()

            Toggle("Program changes pick songs", isOn: Binding(get: { model.followsProgramChanges },
                                                             set: { model.followsProgramChanges = $0 }))
            Text("Program 1 is the first song of the open set, or the first favourite when no set is open.")
                .font(Typography.caption)
                .foregroundStyle(Palette.textSecondary)
                .fixedSize(horizontal: false, vertical: true)
        }
        .padding(14)
        .frame(width: 300)
        .onAppear { model.beginListening() }
        .onDisappear { model.endListening() }
    }

    private func description(of kind: KeyboardTouch.Kind) -> String {
        switch kind {
        case .light: "A gentle touch plays louder. For a heavy keyboard."
        case .normal: "Velocities pass as the keyboard sends them."
        case .heavy: "Keys must be played harder. For a light keyboard."
        case .fitted: "Fitted to your playing: soft, normal and loud reach pp, mf and ff."
        }
    }
}

/// A second keyboard: which part it plays, and the channel it sends on.
private struct SecondKeyboardSection: View {
    let model: MIDISettingsModel

    var body: some View {
        let second = model.secondKeyboard
        VStack(alignment: .leading, spacing: 6) {
            Text("Second keyboard")
                .font(Typography.caption)
                .tracking(1.2)
                .foregroundStyle(Palette.textTertiary)
            Picker("Plays", selection: Binding(get: { second.part }, set: { model.secondKeyboard.part = $0 })) {
                Text("None").tag(KeyboardPart?.none)
                ForEach(KeyboardPart.displayOrder) { part in
                    Text(part.title).tag(KeyboardPart?.some(part))
                }
            }
            if let part = second.part {
                Picker("On channel", selection: Binding(get: { second.channel }, set: { model.secondKeyboard.channel = $0 })) {
                    ForEach(1...16, id: \.self) { Text("\($0)").tag($0) }
                }
                Text("Set the second keyboard to send on channel \(second.channel). It plays \(part.title) across its whole range, and the other keyboard stops playing \(part.title). The part must be on.")
                    .font(Typography.caption)
                    .foregroundStyle(Palette.textSecondary)
                    .fixedSize(horizontal: false, vertical: true)
            }
        }
    }
}

/// One step of a fit: what to play and how many notes are in.
private struct FitStepView: View {
    let step: MIDISettingsModel.Step
    let count: Int
    let cancel: () -> Void

    var body: some View {
        VStack(alignment: .leading, spacing: 6) {
            Text("Step \(step.rawValue + 1) of \(MIDISettingsModel.Step.allCases.count)")
                .font(Typography.caption)
                .tracking(1.2)
                .foregroundStyle(Palette.textTertiary)
            Text(step.instruction + ".")
                .font(Typography.presetName)
                .foregroundStyle(Palette.textPrimary)
                .fixedSize(horizontal: false, vertical: true)
            HStack(spacing: 5) {
                ForEach(0..<MIDISettingsModel.notesPerStep, id: \.self) { index in
                    Circle()
                        .fill(index < count ? Palette.accent : Palette.ink.opacity(0.15))
                        .frame(width: 9, height: 9)
                }
                Spacer()
                Button("Cancel", action: cancel)
            }
            .accessibilityElement(children: .combine)
            .accessibilityLabel("\(count) of \(MIDISettingsModel.notesPerStep) notes")
        }
        .padding(10)
        .background(RoundedRectangle(cornerRadius: 6).fill(Palette.ink.opacity(0.05)))
    }
}

/// The touch as a curve: what the keyboard sends across, what the sounds hear up. The diagonal
/// is Normal; the last key played is marked.
private struct TouchCurve: View {
    let table: [UInt8]
    let last: Int?

    var body: some View {
        Canvas { context, size in
            let w = size.width, h = size.height
            func point(_ input: Int, _ output: Double) -> CGPoint {
                CGPoint(x: Double(input) / 127 * w, y: h - output / 127 * h)
            }
            context.fill(Path(CGRect(origin: .zero, size: size)), with: .color(Palette.ink.opacity(0.05)))
            var diagonal = Path()
            diagonal.move(to: point(0, 0))
            diagonal.addLine(to: point(127, 127))
            context.stroke(diagonal, with: .color(Palette.ink.opacity(0.18)),
                           style: StrokeStyle(lineWidth: 1, dash: [3, 3]))
            guard table.count == 128 else { return }
            var curve = Path()
            curve.move(to: point(0, 0))
            for input in 1..<128 { curve.addLine(to: point(input, Double(table[input]))) }
            context.stroke(curve, with: .color(Palette.accent), lineWidth: 2)
            if let last, (1..<128).contains(last) {
                let p = point(last, Double(table[last]))
                context.fill(Path(ellipseIn: CGRect(x: p.x - 3.5, y: p.y - 3.5, width: 7, height: 7)),
                             with: .color(Palette.textPrimary))
            }
        }
        .clipShape(RoundedRectangle(cornerRadius: 4))
    }
}
