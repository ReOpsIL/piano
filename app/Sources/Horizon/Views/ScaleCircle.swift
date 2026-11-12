import DreamKit
import SwiftUI

/// Where the notes of what plays sit on a circle: home at the top and each step at its true pitch,
/// so a maqam's quarter tones and a gamelan's steps fall between the faint ticks of the piano's
/// twelve notes. Shared by the Listen circle and the Scale screen.
struct TrueScale {
    let home: Int
    let degrees: [DreamModel.Degree]
    /// Pitch class to cents above home, for every note it plays, coming down too.
    let centsOf: [Int: Double]

    @MainActor init(dream: DreamModel) {
        home = dream.home >= 0 ? dream.home : dream.key
        degrees = dream.degrees
        var map: [Int: Double] = [:]
        for degree in degrees {
            map[(home + degree.semitones) % 12] = degree.cents
            if degree.downCents != degree.cents {
                let shift = Int(((degree.downCents - degree.cents) / 100).rounded())
                map[((home + degree.semitones + shift) % 12 + 12) % 12] = degree.downCents
            }
        }
        centsOf = map
    }

    /// Cents above home of a sounding note.
    func cents(ofMIDI midi: Int) -> Double {
        let pitchClass = ((midi % 12) + 12) % 12
        return centsOf[pitchClass] ?? Double(((pitchClass - home) % 12 + 12) % 12) * 100
    }

    /// The point on a circle at `cents` above home, home at the top, going clockwise.
    static func point(cents: Double, centre: CGPoint, radius: CGFloat) -> CGPoint {
        let angle = cents / 1200 * 2 * .pi - .pi / 2
        return CGPoint(x: centre.x + radius * cos(angle), y: centre.y + radius * sin(angle))
    }
}

/// The scale on a circle, home at the top: the notes of the mode as dots at their true pitch, the
/// drone ringed, the chord the pad holds filled, and the phrase's note lit as it sounds.
///
/// A circle rather than a keyboard because the music goes round it: a drone, a mode, and phrases that
/// leave home and come back.
struct ScaleCircle: View {
    let dream: DreamModel

    static let noteNames = NoteName.names

    var body: some View {
        let scale = TrueScale(dream: dream)
        let phrase = dream.nowPlaying.phrase
        Canvas { gc, size in
            draw(in: &gc, size: size, scale: scale, phrase: phrase)
        }
        .aspectRatio(1, contentMode: .fit)
        .overlay { centre(scale) }
        .accessibilityElement()
        .accessibilityLabel(spoken(scale))
    }

    // MARK: Centre

    private func centre(_ scale: TrueScale) -> some View {
        VStack(spacing: 6) {
            if let note = dream.nowPlaying.phrase.last {
                Text(NoteName.tuned(home: scale.home, cents: scale.cents(ofMIDI: note)))
                    .font(.system(size: 36, weight: .regular, design: .serif))
                    .foregroundStyle(Palette.textPrimary)
            } else {
                Text(dream.isPlaying ? "·" : "")
                    .font(.system(size: 36, weight: .regular, design: .serif))
                    .foregroundStyle(Palette.textTertiary)
            }
            Text(caption)
                .font(Typography.readout)
                .foregroundStyle(Palette.textSecondary)
        }
        .allowsHitTesting(false)
    }

    private var caption: String {
        if let breathing = dream.breathingIn { return breathing ? "Breathe in" : "Breathe out" }
        guard dream.isPlaying else { return dream.isStarting ? "Starting…" : "Press Play" }
        guard dream.chordRoot >= 0 else { return "" }
        if dream.mood?.still == true { return "over the drone" }
        return "over " + DreamNotes.name(root: dream.chordRoot, notes: dream.chordNotes)
    }

    // MARK: Drawing

    private func draw(in gc: inout GraphicsContext, size: CGSize, scale: TrueScale, phrase: [Int]) {
        let side = min(size.width, size.height)
        let centre = CGPoint(x: size.width / 2, y: size.height / 2)
        let radius = side * 0.36
        let labelRadius = side * 0.455
        func circle(_ p: CGPoint, _ r: CGFloat) -> Path {
            Path(ellipseIn: CGRect(x: p.x - r, y: p.y - r, width: 2 * r, height: 2 * r))
        }
        func at(_ cents: Double, _ r: CGFloat) -> CGPoint { TrueScale.point(cents: cents, centre: centre, radius: r) }

        gc.stroke(circle(centre, radius), with: .color(Palette.ink.opacity(0.09)), lineWidth: 1)
        gc.fill(circle(centre, radius * 0.55), with: .color(Palette.accent.opacity(dream.isPlaying ? 0.05 : 0.02)))
        gc.stroke(circle(centre, radius * 0.55), with: .color(Palette.accent.opacity(0.15)), lineWidth: 1)

        // The piano's twelve notes, faint.
        for step in 0..<12 {
            var tick = Path()
            tick.move(to: at(Double(step) * 100, radius - 6))
            tick.addLine(to: at(Double(step) * 100, radius + 6))
            gc.stroke(tick, with: .color(Palette.ink.opacity(0.16)), lineWidth: 1)
        }
        guard dream.isPlaying || dream.scaleNotes != 0 || !scale.degrees.isEmpty else { return }

        let droneCents = dream.mood?.still == true ? Double(Self.droneStep(dream)) * 100 : 700
        let litCents = Set(phrase.map { Int(scale.cents(ofMIDI: $0).rounded()) })

        // The drone: lines from the centre to home and its drone note, and rings round them.
        if dream.isPlaying {
            for cents in [0, droneCents] {
                var line = Path()
                line.move(to: centre)
                line.addLine(to: at(cents, radius))
                gc.stroke(line, with: .color(Palette.accent.opacity(0.3)), lineWidth: 1)
                gc.stroke(circle(at(cents, radius), side * 0.045), with: .color(Palette.accent.opacity(0.55)), lineWidth: 1.5)
            }
        }

        for degree in scale.degrees where !(degree.skipped && dream.mood?.still == true) {
            let pitchClass = (scale.home + degree.semitones) % 12
            let inChord = dream.chordNotes & (1 << UInt32(pitchClass)) != 0
            let isLit = litCents.contains(Int(degree.cents.rounded()))
            let isDrone = degree.cents == 0 || abs(degree.cents - droneCents) < 1
            let p = at(degree.cents, radius)
            if isLit {
                gc.fill(circle(p, side * 0.06), with: .color(Palette.accentHot.opacity(0.18)))
                gc.fill(circle(p, side * 0.026), with: .color(Palette.accentHot))
            } else if isDrone {
                gc.fill(circle(p, side * 0.022), with: .color(Palette.accent))
            } else {
                gc.fill(circle(p, side * (inChord ? 0.019 : 0.014)),
                        with: .color(inChord ? Palette.accent.opacity(0.75) : Palette.textTertiary))
            }
            // Its descending form, a hollow dot where it falls to.
            if degree.downCents != degree.cents {
                let q = at(degree.downCents, radius)
                let lit = litCents.contains(Int(degree.downCents.rounded()))
                gc.stroke(circle(q, side * 0.016), with: .color(lit ? Palette.accentHot : Palette.textTertiary), lineWidth: 1.5)
            }
            let bright = isLit || degree.cents == 0
            gc.draw(Text(NoteName.tuned(home: scale.home, cents: degree.cents))
                        .font(.system(size: max(11, side * 0.032), weight: bright ? .semibold : .regular))
                        .foregroundStyle(bright ? Palette.accentHot : Palette.textSecondary),
                    at: at(degree.cents, labelRadius))
        }
    }

    /// The drone's second note above home, in semitones: the mood's fifth or fourth.
    static func droneStep(_ dream: DreamModel) -> Int {
        guard dream.chordRoot >= 0 else { return 7 }
        for step in 1..<12 where dream.chordNotes & (1 << UInt32((dream.chordRoot + step) % 12)) != 0 { return step }
        return 7
    }

    private func spoken(_ scale: TrueScale) -> String {
        guard !scale.degrees.isEmpty else { return "Scale circle, nothing playing" }
        let notes = scale.degrees.filter { !$0.skipped }.map { NoteName.tuned(home: scale.home, cents: $0.cents) }
        let now = dream.nowPlaying.phrase.last.map { ", playing " + NoteName.tuned(home: scale.home, cents: scale.cents(ofMIDI: $0)) } ?? ""
        return "Scale from \(NoteName.of(scale.home)): " + notes.joined(separator: " ") + now
    }
}
