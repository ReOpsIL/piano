import DreamKit
import SwiftUI

/// The scale on a circle, home at the top: the notes of the mode as dots, the drone (home and its
/// fifth) ringed, the chord the pad holds filled, and the phrase's note lit as it sounds.
///
/// A circle rather than a keyboard because the music goes round it: a drone, a mode, and phrases that
/// leave home and come back. When world scales arrive (docs/world-dream-app.md, phase 2) each degree
/// sits at its true pitch in cents, between the faint ticks of the piano's twelve notes.
struct ScaleCircle: View {
    let dream: DreamModel

    static let noteNames = ["C", "D♭", "D", "E♭", "E", "F", "F♯", "G", "A♭", "A", "B♭", "B"]

    var body: some View {
        let home = dream.home >= 0 ? dream.home : dream.key
        let scale = dream.scaleNotes
        let chord = dream.chordNotes
        let phrase = Set(dream.nowPlaying.phrase.map { (($0 % 12) + 12) % 12 })
        Canvas { gc, size in
            draw(in: &gc, size: size, home: home, scale: scale, chord: chord, phrase: phrase)
        }
        .aspectRatio(1, contentMode: .fit)
        .overlay { centre }
        .accessibilityElement()
        .accessibilityLabel(spoken(home: home, scale: scale))
    }

    // MARK: Centre

    private var centre: some View {
        VStack(spacing: 6) {
            if let note = dream.nowPlaying.phrase.last {
                Text(Self.noteNames[((note % 12) + 12) % 12])
                    .font(.system(size: 40, weight: .regular, design: .serif))
                    .foregroundStyle(Palette.textPrimary)
            } else {
                Text(dream.isPlaying ? "·" : "")
                    .font(.system(size: 40, weight: .regular, design: .serif))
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
        return "over " + DreamNotes.name(root: dream.chordRoot, notes: dream.chordNotes)
    }

    // MARK: Drawing

    private func draw(in gc: inout GraphicsContext, size: CGSize, home: Int, scale: UInt32, chord: UInt32, phrase: Set<Int>) {
        let side = min(size.width, size.height)
        let centre = CGPoint(x: size.width / 2, y: size.height / 2)
        let radius = side * 0.36
        let labelRadius = side * 0.455
        func point(_ pitchClass: Int, _ r: CGFloat) -> CGPoint {
            let step = ((pitchClass - home) % 12 + 12) % 12
            let angle = Double(step) * .pi / 6 - .pi / 2
            return CGPoint(x: centre.x + r * cos(angle), y: centre.y + r * sin(angle))
        }
        func circle(_ p: CGPoint, _ r: CGFloat) -> Path {
            Path(ellipseIn: CGRect(x: p.x - r, y: p.y - r, width: 2 * r, height: 2 * r))
        }

        gc.stroke(circle(centre, radius), with: .color(Palette.ink.opacity(0.09)), lineWidth: 1)
        gc.fill(circle(centre, radius * 0.55), with: .color(Palette.accent.opacity(dream.isPlaying ? 0.05 : 0.02)))
        gc.stroke(circle(centre, radius * 0.55), with: .color(Palette.accent.opacity(0.15)), lineWidth: 1)

        // The piano's twelve notes, faint.
        for pitchClass in 0..<12 {
            var tick = Path()
            tick.move(to: point(pitchClass, radius - 6))
            tick.addLine(to: point(pitchClass, radius + 6))
            gc.stroke(tick, with: .color(Palette.ink.opacity(0.16)), lineWidth: 1)
        }

        guard scale != 0 else { return }
        let inScale = (0..<12).filter { scale & (1 << UInt32($0)) != 0 }
        let fifth = (home + 7) % 12

        // The drone: lines from the centre to home and its fifth, and rings round them.
        for pitchClass in [home, fifth] where dream.isPlaying {
            var line = Path()
            line.move(to: centre)
            line.addLine(to: point(pitchClass, radius))
            gc.stroke(line, with: .color(Palette.accent.opacity(0.3)), lineWidth: 1)
            gc.stroke(circle(point(pitchClass, radius), side * 0.045), with: .color(Palette.accent.opacity(0.55)), lineWidth: 1.5)
        }

        for pitchClass in inScale {
            let p = point(pitchClass, radius)
            let inChord = chord & (1 << UInt32(pitchClass)) != 0
            if phrase.contains(pitchClass) {
                gc.fill(circle(p, side * 0.06), with: .color(Palette.accentHot.opacity(0.18)))
                gc.fill(circle(p, side * 0.026), with: .color(Palette.accentHot))
            } else if pitchClass == home || pitchClass == fifth {
                gc.fill(circle(p, side * 0.022), with: .color(Palette.accent))
            } else {
                gc.fill(circle(p, side * (inChord ? 0.019 : 0.014)),
                        with: .color(inChord ? Palette.accent.opacity(0.75) : Palette.textTertiary))
            }
            let lit = phrase.contains(pitchClass) || pitchClass == home
            gc.draw(Text(Self.noteNames[pitchClass])
                        .font(.system(size: max(11, side * 0.034), weight: lit ? .semibold : .regular))
                        .foregroundStyle(lit ? Palette.accentHot : Palette.textSecondary),
                    at: point(pitchClass, labelRadius))
        }
    }

    private func spoken(home: Int, scale: UInt32) -> String {
        guard scale != 0 else { return "Scale circle, nothing playing" }
        let notes = (0..<12).map { (home + $0) % 12 }.filter { scale & (1 << UInt32($0)) != 0 }.map { Self.noteNames[$0] }
        let now = dream.nowPlaying.phrase.last.map { ", playing " + Self.noteNames[(($0 % 12) + 12) % 12] } ?? ""
        return "Scale from \(Self.noteNames[home]): " + notes.joined(separator: " ") + now
    }
}
