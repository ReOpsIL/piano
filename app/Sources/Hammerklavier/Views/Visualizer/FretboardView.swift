import Fretboard
import Notation
import SwiftUI

/// A guitar or bass neck above the pedals, showing what is played as a guitarist would play it.
///
/// Solo Line lights each note held at a fingering a hand can play, and while a take plays with a
/// score, rings its next few notes in the cool colour of the band's chords, fainter as they get
/// further away, joined by a faint line so the eye can follow it. Chords shows the chord held as a
/// grip: a chord box at the left, and the same grip on the neck. Both remember where the hand is.
///
/// Everything is drawn from the height it is given, so it grows with the strip, and the labels are
/// never smaller than the caption type. The neck, its frets, strings and inlays are real things and
/// keep their colours in every theme; the labels and the chord box are drawn in the theme's ink.
///
/// It is off until the player turns it on, from the "fretboard" caption beside the chord name, the
/// View menu, or the menu on the strip itself, which also holds the tuning, the number of frets
/// and the left-handed switch.
struct FretboardView: View {
    @Environment(EngineController.self) private var controller
    @AppStorage(FretboardSettings.modeKey) private var savedMode = FretboardMode.off.rawValue
    @AppStorage(FretboardSettings.tuningKey) private var savedTuning = Tuning.standard.id
    @AppStorage(FretboardSettings.leftHandedKey) private var savedLeftHanded = false
    @AppStorage(FretboardSettings.fretsKey) private var savedFrets = FretboardSettings.defaultFrets
    @State private var model = FretboardModel()

    var body: some View {
        let mode = FretboardSettings.mode(savedMode)
        let tuning = FretboardSettings.tuning(savedTuning)
        let neck = NeckLayout(frets: FretboardSettings.frets(savedFrets), strings: tuning.stringCount,
                              leftHanded: FretboardSettings.leftHanded(savedLeftHanded))
        GeometryReader { geometry in
            let height = geometry.size.height
            HStack(spacing: max(8, height * 0.08)) {
                if mode == .chords {
                    ChordBox(grip: model.grip, next: model.nextChord, tuning: tuning, leftHanded: neck.leftHanded,
                             dimmed: !model.isSounding)
                        .frame(width: min(height * 0.95, geometry.size.width * 0.3))
                }
                let drawing = NeckDrawing(tuning: tuning, neck: neck, mode: mode, current: model.current,
                                          upcoming: model.upcoming, grip: model.grip, isSounding: model.isSounding)
                Canvas { gc, size in drawing.draw(in: &gc, size: size) }
                .accessibilityElement()
                .accessibilityLabel(model.spoken(mode: mode, tuning: tuning))
            }
        }
        .padding(.horizontal, 10)
        .padding(.vertical, 6)
        .padding(.trailing, 22)
        .overlay(alignment: .topTrailing) {
            FretboardMenuButton()
                .padding(.top, 4)
                .padding(.trailing, 4)
        }
        .background(RoundedRectangle(cornerRadius: 8, style: .continuous).fill(Palette.well.opacity(0.6)))
        .clipShape(RoundedRectangle(cornerRadius: 8, style: .continuous))
        .onChange(of: controller.keyboard.held, initial: true) { refresh() }
        .onChange(of: controller.take.isPlaying) { refresh() }
        .onChange(of: "\(savedMode)|\(savedTuning)|\(savedFrets)") { refresh() }
        .onChange(of: controller.dream.nowPlaying) { refresh() }
        .onChange(of: controller.band.playingChord) { refresh() }
        .onChange(of: controller.band.nextChordName) { refresh() }
    }

    /// Reads what is held and what the take plays next, and brings the model up to date. With no
    /// key held while a dream plays, what the dream plays; while the band plays, its chord in
    /// Chords mode (Solo Line is left to the player's own line over it).
    private func refresh() {
        let mode = FretboardSettings.mode(savedMode)
        guard mode != .off else { return }
        var notes: [Int] = []
        for (index, isHeld) in controller.keyboard.held.enumerated() where isHeld {
            notes.append(index + HammerklavierKeys.first)
        }
        var upcoming: [Int] = []
        var nextChord: String?
        if controller.take.isPlaying, case .ready(let score, _) = controller.score.state {
            let seconds = controller.currentEngine?.playerStatus().position_seconds ?? controller.take.seconds
            let units = score.units(atSeconds: seconds)
            if mode == .solo {
                upcoming = model.upcomingNotes(in: score, named: controller.score.name ?? "", after: units)
            } else {
                nextChord = FretboardModel.nextChord(in: score, after: units)
            }
        }
        let dream = controller.dream.nowPlaying
        let followsDream = notes.isEmpty && controller.dream.isPlaying && !controller.take.isPlaying
        if followsDream {
            if mode == .solo {
                notes = dream.phrase
                upcoming = dream.phraseNext
            } else {
                notes = dream.chord
                nextChord = dream.nextChord
            }
        }
        let followsBand = notes.isEmpty && !followsDream && controller.band.isPlaying
            && !controller.take.isPlaying && mode == .chords
        if followsBand {
            notes = controller.band.playingChord
            nextChord = controller.band.nextChordName
        }
        model.update(notes: notes, upcoming: upcoming, nextChord: nextChord, mode: mode,
                     tuning: FretboardSettings.tuning(savedTuning), frets: FretboardSettings.frets(savedFrets),
                     everyChangeIsNew: followsDream || followsBand)
    }
}

// MARK: - The neck

/// The colours of the neck: real materials, the same in every theme.
private enum NeckColours {
    static let woodTop = Color(red: 0.30, green: 0.18, blue: 0.11)
    static let woodBottom = Color(red: 0.19, green: 0.11, blue: 0.07)
    static let bone = Color(red: 0.93, green: 0.90, blue: 0.82)
    static let fretWire = Color(red: 0.78, green: 0.77, blue: 0.73)
    static let inlay = Color(red: 0.90, green: 0.88, blue: 0.82)
    static let plainString = Color(red: 0.88, green: 0.88, blue: 0.86)
    static let woundString = Color(red: 0.80, green: 0.68, blue: 0.48)
    /// A note being played: lit amber, bright on the dark wood whatever the theme.
    static let lit = Color(red: 1.00, green: 0.76, blue: 0.34)
    /// Writing on a lit note.
    static let litInk = Color(red: 0.16, green: 0.09, blue: 0.03)
}

/// Draws the neck and what is on it into a canvas, every size taken from the canvas's height.
private struct NeckDrawing {
    let tuning: Tuning
    let neck: NeckLayout
    let mode: FretboardMode
    let current: [FretPosition]
    let upcoming: [FretPosition]
    let grip: Grip?
    let isSounding: Bool

    func draw(in gc: inout GraphicsContext, size: CGSize) {
        let numbersHeight = max(12, size.height * 0.15)
        let neckHeight = max(10, size.height - numbersHeight)
        let spacing = neckHeight / CGFloat(tuning.stringCount)
        let labelWidth = max(16, spacing * 1.3)
        // Room behind the nut for open strings and the marks of strings not played.
        let firstFret = CGFloat(abs(neck.wire(1) - neck.wire(0)))
        let neckWidth = max(10, (size.width - labelWidth) / (1 + 0.7 * firstFret))
        let behindNut = neckWidth * firstFret * 0.7
        let neckX = neck.leftHanded ? 0 : labelWidth + behindNut
        let labelX = neck.leftHanded ? size.width - labelWidth / 2 : labelWidth / 2
        let frame = CGRect(x: neckX, y: 0, width: neckWidth, height: neckHeight)
        let x = { (fraction: Double) in frame.minX + CGFloat(fraction) * frame.width }
        let y = { (string: Int) in frame.minY + CGFloat(neck.string(string)) * frame.height }
        // The narrowest fret space, which every note must fit.
        let narrowest = CGFloat(abs(neck.wire(neck.frets) - neck.wire(neck.frets - 1))) * frame.width
        let radius = max(4, min(spacing * 0.42, narrowest * 0.46))

        // Wood, inlays, frets, nut.
        let wood = Path(roundedRect: frame, cornerRadius: 3)
        gc.fill(wood, with: .linearGradient(Gradient(colors: [NeckColours.woodTop, NeckColours.woodBottom]),
                                            startPoint: CGPoint(x: 0, y: frame.minY), endPoint: CGPoint(x: 0, y: frame.maxY)))
        let inlay = max(2.5, spacing * 0.2)
        for fret in 1...neck.frets {
            let centre = x(neck.spot(fret))
            switch NeckLayout.markers(at: fret) {
            case 1:
                gc.fill(circle(CGPoint(x: centre, y: frame.midY), inlay), with: .color(NeckColours.inlay.opacity(0.75)))
            case 2:
                for share in [0.3, 0.7] {
                    gc.fill(circle(CGPoint(x: centre, y: frame.minY + frame.height * share), inlay),
                            with: .color(NeckColours.inlay.opacity(0.75)))
                }
            default: break
            }
        }
        let wire = max(1.2, neckHeight * 0.012)
        for fret in 1...neck.frets {
            let at = x(neck.wire(fret))
            gc.fill(Path(CGRect(x: at - wire / 2, y: frame.minY, width: wire, height: frame.height)),
                    with: .color(NeckColours.fretWire))
        }
        let nut = max(3, neckHeight * 0.035)
        let nutX = x(neck.wire(0))
        gc.fill(Path(CGRect(x: nutX - nut / 2, y: frame.minY, width: nut, height: frame.height)), with: .color(NeckColours.bone))

        // Strings: the low ones thicker and wound.
        let scale = max(1, spacing / 16)
        for string in 0..<tuning.stringCount {
            let share = tuning.stringCount > 1 ? 1 - CGFloat(string) / CGFloat(tuning.stringCount - 1) : 1
            let width = (0.8 + 1.7 * share) * scale
            let wound = tuning.isBass || tuning.strings[string] < 52
            var line = Path()
            line.move(to: CGPoint(x: frame.minX, y: y(string)))
            line.addLine(to: CGPoint(x: frame.maxX, y: y(string)))
            gc.stroke(line, with: .color(wound ? NeckColours.woundString : NeckColours.plainString), lineWidth: width)
        }

        // String names at the nut, fret numbers under the neck.
        let nameSize = max(10, min(spacing * 0.62, 26))
        for (string, name) in tuning.stringNames.enumerated() {
            gc.draw(Text(name).font(.system(size: nameSize, weight: .semibold, design: .rounded))
                .foregroundStyle(Palette.textSecondary), at: CGPoint(x: labelX, y: y(string)))
        }
        let numberSize = max(10, min(numbersHeight * 0.72, 22))
        let roomy = narrowest > numberSize * 1.6
        for fret in 1...neck.frets where roomy || NeckLayout.markers(at: fret) > 0 || fret == 1 {
            let marked = NeckLayout.markers(at: fret) > 0
            gc.draw(Text("\(fret)").font(.system(size: numberSize, weight: marked ? .bold : .medium, design: .rounded))
                .foregroundStyle(marked ? Palette.textSecondary : Palette.textTertiary),
                    at: CGPoint(x: x(neck.spot(fret)), y: frame.maxY + numbersHeight / 2))
        }

        let place = { (position: FretPosition) in CGPoint(x: x(neck.spot(position.fret)), y: y(position.string)) }
        switch mode {
        case .off:
            break
        case .solo:
            drawLine(in: &gc, place: place, radius: radius)
        case .chords:
            drawGrip(in: &gc, place: place, radius: radius, frame: frame, x: x, y: y)
        }
    }

    /// The notes held, lit, and the next ones, as rings that fade with distance.
    private func drawLine(in gc: inout GraphicsContext, place: (FretPosition) -> CGPoint, radius: CGFloat) {
        if !upcoming.isEmpty {
            var path = Path()
            let start = current.last.map(place) ?? place(upcoming[0])
            path.move(to: start)
            for position in upcoming { path.addLine(to: place(position)) }
            gc.stroke(path, with: .color(Palette.chordTone.opacity(0.35)),
                      style: StrokeStyle(lineWidth: max(1.5, radius * 0.16), lineCap: .round, lineJoin: .round))
        }
        for (index, position) in upcoming.enumerated().reversed() {
            let opacity = max(0.3, 0.9 - 0.14 * Double(index))
            let centre = place(position)
            let ring = circle(centre, radius * 0.9)
            gc.fill(ring, with: .color(NeckColours.woodBottom.opacity(0.85)))
            gc.stroke(ring, with: .color(Palette.chordTone.opacity(opacity)),
                      style: StrokeStyle(lineWidth: max(1.5, radius * 0.2), dash: position.isTransposed ? [radius * 0.3, radius * 0.2] : []))
            gc.draw(Text(Tuning.noteName(position.midi))
                .font(.system(size: radius * 0.8, weight: .semibold, design: .rounded))
                .foregroundStyle(Palette.chordTone.opacity(opacity)), at: centre)
        }
        let opacity = isSounding ? 1 : 0.4
        for position in current {
            drawLit(position, at: place(position), radius: radius, opacity: opacity, in: &gc)
        }
    }

    /// The grip of the chord held: a barre, the notes, and the open and silent strings by the nut.
    private func drawGrip(in gc: inout GraphicsContext, place: (FretPosition) -> CGPoint, radius: CGFloat, frame: CGRect,
                          x: (Double) -> CGFloat, y: (Int) -> CGFloat) {
        guard let grip else { return }
        let opacity = isSounding ? 1 : 0.45
        if let barre = grip.barre {
            let centre = x(neck.spot(barre.fret))
            let top = y(barre.to), bottom = y(barre.from)
            let bar = Path(roundedRect: CGRect(x: centre - radius * 0.7, y: top - radius * 0.7, width: radius * 1.4,
                                               height: bottom - top + radius * 1.4), cornerRadius: radius * 0.7)
            gc.fill(bar, with: .color(NeckColours.lit.opacity(0.45 * opacity)))
        }
        let root = grip.chord?.root
        for string in grip.frets.indices {
            let position = FretPosition(string: string, fret: grip.frets[string] ?? 0, midi: grip.notes[string] ?? 0)
            let centre = place(position)
            guard grip.frets[string] != nil else {
                // Not played: a cross behind the nut.
                let arm = radius * 0.45
                var cross = Path()
                cross.move(to: CGPoint(x: centre.x - arm, y: centre.y - arm))
                cross.addLine(to: CGPoint(x: centre.x + arm, y: centre.y + arm))
                cross.move(to: CGPoint(x: centre.x - arm, y: centre.y + arm))
                cross.addLine(to: CGPoint(x: centre.x + arm, y: centre.y - arm))
                gc.stroke(cross, with: .color(Palette.textTertiary), lineWidth: max(1.5, radius * 0.16))
                continue
            }
            drawLit(position, at: centre, radius: radius, opacity: opacity, in: &gc)
            if position.midi % 12 == root {
                // The root, ringed.
                gc.stroke(circle(centre, radius * 1.22), with: .color(NeckColours.lit.opacity(opacity)),
                          lineWidth: max(1.5, radius * 0.14))
            }
        }
    }

    private func drawLit(_ position: FretPosition, at centre: CGPoint, radius: CGFloat, opacity: Double,
                         in gc: inout GraphicsContext) {
        let dot = circle(centre, radius)
        var glow = gc
        glow.addFilter(.shadow(color: NeckColours.lit.opacity(0.6 * opacity), radius: radius * 0.5))
        glow.fill(dot, with: .color(NeckColours.lit.opacity(opacity)))
        if position.isTransposed {
            // Moved by octaves to fit the neck: a dashed rim, and an arrow the way it went.
            gc.stroke(circle(centre, radius * 1.15), with: .color(NeckColours.lit.opacity(opacity)),
                      style: StrokeStyle(lineWidth: max(1, radius * 0.1), dash: [radius * 0.25, radius * 0.18]))
            gc.draw(Text(position.octaveShift > 0 ? "↑" : "↓")
                .font(.system(size: radius * 0.75, weight: .bold))
                .foregroundStyle(NeckColours.lit.opacity(opacity)),
                    at: CGPoint(x: centre.x + radius * 1.1, y: centre.y - radius * 0.95))
        }
        gc.draw(Text(Tuning.noteName(position.midi))
            .font(.system(size: radius * 0.9, weight: .bold, design: .rounded))
            .foregroundStyle(NeckColours.litInk.opacity(opacity)), at: centre)
    }

    private func circle(_ centre: CGPoint, _ radius: CGFloat) -> Path {
        Path(ellipseIn: CGRect(x: centre.x - radius, y: centre.y - radius, width: radius * 2, height: radius * 2))
    }
}

// MARK: - The chord box

/// A chord box, as a chord book draws it: strings standing up with the lowest at the left (at the
/// right for a left-handed player), the nut at the top, five frets, a dot for each finger, a bar
/// for a barre, and ○ and × above the open and silent strings. Above it, the chord's name.
private struct ChordBox: View {
    let grip: Grip?
    let next: String?
    let tuning: Tuning
    let leftHanded: Bool
    let dimmed: Bool

    var body: some View {
        Canvas { gc, size in draw(in: &gc, size: size) }
            .opacity(dimmed && grip != nil ? 0.55 : 1)
            .animation(.easeOut(duration: 0.8), value: dimmed)
            .accessibilityHidden(true)
    }

    private static let rows = 5

    private func draw(in gc: inout GraphicsContext, size: CGSize) {
        let nameSize = max(12, size.height * 0.17)
        let name = grip?.chord?.name ?? (grip == nil ? "Play a chord" : "")
        gc.draw(Text(name).font(.system(size: grip == nil ? nameSize * 0.6 : nameSize, weight: .semibold, design: .rounded))
            .foregroundStyle(grip == nil ? Palette.textTertiary : Palette.accentHot),
                at: CGPoint(x: size.width / 2, y: nameSize * 0.6))
        let nextSize = max(10, size.height * 0.085)
        if let next {
            gc.draw(Text("next  \(next)").font(.system(size: nextSize, weight: .semibold, design: .rounded))
                .foregroundStyle(Palette.textSecondary),
                    at: CGPoint(x: size.width / 2, y: size.height - nextSize * 0.6))
        }
        guard let grip else { return }

        let strings = tuning.stringCount
        let marks = max(8, size.height * 0.08)
        let top = nameSize * 1.25 + marks * 1.4
        let bottom = size.height - (next == nil ? 2 : nextSize * 1.4)
        let sideLabel = max(14, size.width * 0.16)
        let left = sideLabel, right = size.width - sideLabel * 0.5
        guard bottom > top + 10, right > left + 10 else { return }
        let column = (right - left) / CGFloat(max(1, strings - 1))
        let row = (bottom - top) / CGFloat(Self.rows)
        let xOf = { (string: Int) in left + column * CGFloat(leftHanded ? strings - 1 - string : string) }
        let start = grip.highestFret <= Self.rows ? 1 : grip.lowestFret
        let ink = Palette.ink.opacity(0.6)
        let line = max(1, size.height * 0.008)

        // Grid: strings, frets, and the nut when it starts at the first fret.
        for string in 0..<strings {
            var path = Path()
            path.move(to: CGPoint(x: xOf(string), y: top))
            path.addLine(to: CGPoint(x: xOf(string), y: bottom))
            gc.stroke(path, with: .color(ink), lineWidth: line)
        }
        for fret in 0...Self.rows {
            var path = Path()
            let at = top + row * CGFloat(fret)
            path.move(to: CGPoint(x: left, y: at))
            path.addLine(to: CGPoint(x: right, y: at))
            gc.stroke(path, with: .color(fret == 0 && start == 1 ? Palette.textPrimary : ink),
                      lineWidth: fret == 0 && start == 1 ? line * 4 : line)
        }
        if start > 1 {
            gc.draw(Text("\(start)fr").font(.system(size: max(10, row * 0.5), weight: .semibold, design: .rounded))
                .foregroundStyle(Palette.textSecondary),
                    at: CGPoint(x: leftHanded ? right + sideLabel * 0.25 : left - sideLabel * 0.55, y: top + row * 0.5))
        }

        let radius = max(3, min(column, row) * 0.36)
        let centreY = { (fret: Int) in top + row * (CGFloat(fret - start) + 0.5) }
        if let barre = grip.barre, barre.fret - start < Self.rows {
            let a = xOf(barre.from), b = xOf(barre.to)
            let bar = Path(roundedRect: CGRect(x: min(a, b) - radius, y: centreY(barre.fret) - radius,
                                               width: abs(b - a) + radius * 2, height: radius * 2), cornerRadius: radius)
            gc.fill(bar, with: .color(Palette.accent))
        }
        for string in 0..<strings {
            let markY = top - marks * 0.8
            guard let fret = grip.frets[string] else {
                gc.draw(Text("×").font(.system(size: marks * 1.2, weight: .bold)).foregroundStyle(Palette.textTertiary),
                        at: CGPoint(x: xOf(string), y: markY))
                continue
            }
            if fret == 0 {
                gc.stroke(Path(ellipseIn: CGRect(x: xOf(string) - marks * 0.45, y: markY - marks * 0.45,
                                                 width: marks * 0.9, height: marks * 0.9)),
                          with: .color(Palette.textSecondary), lineWidth: max(1, marks * 0.14))
            } else if fret - start < Self.rows {
                let centre = CGPoint(x: xOf(string), y: centreY(fret))
                gc.fill(Path(ellipseIn: CGRect(x: centre.x - radius, y: centre.y - radius, width: radius * 2, height: radius * 2)),
                        with: .color(Palette.accent))
            }
        }
    }
}

// MARK: - Settings

/// The fretboard's settings as menu items: mode, tuning, frets shown, left-handed. Used in the
/// strip's own menu and the View menu.
struct FretboardMenuItems: View {
    @AppStorage(FretboardSettings.modeKey) private var mode = FretboardMode.off.rawValue
    @AppStorage(FretboardSettings.tuningKey) private var tuning = Tuning.standard.id
    @AppStorage(FretboardSettings.leftHandedKey) private var leftHanded = false
    @AppStorage(FretboardSettings.fretsKey) private var frets = FretboardSettings.defaultFrets

    var body: some View {
        Picker("Fretboard", selection: $mode) {
            ForEach(FretboardMode.allCases) { Text($0.title).tag($0.rawValue) }
        }
        .pickerStyle(.inline)
        Picker("Tuning", selection: $tuning) {
            Section("Guitar") {
                ForEach(Tuning.all.filter { !$0.isBass }) { Text($0.name).tag($0.id) }
            }
            Section("Bass") {
                ForEach(Tuning.all.filter(\.isBass)) { Text($0.name).tag($0.id) }
            }
        }
        Picker("Frets Shown", selection: $frets) {
            ForEach(NeckLayout.fretChoices, id: \.self) { Text("\($0) Frets").tag($0) }
        }
        Toggle("Left-Handed", isOn: $leftHanded)
    }
}

/// The menu at the corner of the strip.
private struct FretboardMenuButton: View {
    var body: some View {
        Menu {
            FretboardMenuItems()
        } label: {
            Image(systemName: "slider.horizontal.3")
                .font(.system(size: 12, weight: .semibold))
                .foregroundStyle(Palette.textSecondary)
                .frame(width: 24, height: 20)
                .contentShape(Rectangle())
        }
        .menuStyle(.button)
        .buttonStyle(.plain)
        .menuIndicator(.hidden)
        .fixedSize()
        .help("Fretboard: what it shows, the tuning, the frets shown, and left-handed")
        .accessibilityLabel("Fretboard settings")
    }
}

/// The "fretboard" caption beside the chord name in the pedal row: a menu that turns the
/// fretboard on as a solo line or as chords, or off.
struct FretboardSwitch: View {
    @AppStorage(FretboardSettings.modeKey) private var savedMode = FretboardMode.off.rawValue

    var body: some View {
        let mode = FretboardSettings.mode(savedMode)
        Menu {
            Picker("Fretboard", selection: $savedMode) {
                ForEach(FretboardMode.allCases) { Text($0.title).tag($0.rawValue) }
            }
            .pickerStyle(.inline)
        } label: {
            Text(mode == .off ? "Fretboard" : "Fretboard: \(mode.title)")
                .font(Typography.control)
                .fixedSize()
                .foregroundStyle(mode == .off ? Palette.textSecondary : Palette.accentHot)
                .selectFrame()
        }
        .menuStyle(.button)
        .buttonStyle(.plain)
        .menuIndicator(.hidden)
        .fixedSize()
        .focusEffectDisabled()
        .help(mode == .off ? "Show a guitar fretboard: the line you play, or your chords as grips" : "Fretboard: \(mode.title)")
        .accessibilityLabel("Fretboard")
        .accessibilityValue(mode.title)
    }
}
