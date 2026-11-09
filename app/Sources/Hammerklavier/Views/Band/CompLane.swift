import SwiftUI
import PianoEngine

/// A comping lesson's chords falling onto the keys they are played on, two bars ahead.
///
/// It spans exactly the keyboard's width, so each note falls straight down onto its key and lands on
/// the line as it is due. Bar lines and beats move down with the music, and each new chord is named
/// where it begins. A note two chords share is joined across the gap: keep that finger down.
///
/// Below the line, what just went by keeps its result: green for right, amber for close, red for
/// wrong or missed, with keys you played that were not in the chord marked in red.
struct CompLane: View {
    let band: BandModel

    /// Room below the line for the chords just played.
    private static let pastHeight: CGFloat = 36

    @State private var keys = KeyCache()

    var body: some View {
        let lesson = band.lesson
        TimelineView(.animation(minimumInterval: 1.0 / 60.0, paused: !band.isPlaying)) { context in
            Canvas { gc, size in
                draw(in: &gc, size: size, now: lesson.beat(at: context.date))
            }
        }
        .background(RoundedRectangle(cornerRadius: 8, style: .continuous).fill(Palette.well.opacity(0.6)))
        .clipShape(RoundedRectangle(cornerRadius: 8, style: .continuous))
        .overlay {
            if !band.isPlaying {
                Text(lesson.yourTurn
                     ? "Press Play. Each chord falls onto the keys to play it on; play it as it lands."
                     : "Press Play. Each chord falls onto the keys it is played on, and the band's pianist plays it.")
                    .font(.system(size: 12))
                    .foregroundStyle(Palette.textTertiary)
                    .multilineTextAlignment(.center)
                    .padding(.horizontal, 20)
            }
        }
        .accessibilityElement()
        .accessibilityLabel("Comping lesson")
        .accessibilityValue(band.isPlaying ? Self.feedback(lesson.hits) ?? "" : "Stopped")
    }

    // MARK: Drawing

    private func draw(in gc: inout GraphicsContext, size: CGSize, now: Double) {
        let lesson = band.lesson
        let status = lesson.status
        let beatsPerBar = max(Int(status.beats_per_bar), 1)
        let nowY = size.height - Self.pastHeight
        let perBeat = nowY / CGFloat(beatsPerBar * 2)
        let layout = keys.layout(width: size.width)
        func y(_ beat: Double) -> CGFloat { nowY - CGFloat(beat - now) * perBeat }
        guard band.isPlaying, status.tempo > 0 else { return }

        drawGrid(in: &gc, size: size, now: now, beatsPerBar: beatsPerBar, barStart: status.bar_start, y: y)
        let hits = lesson.hits

        // Each new chord: a line where it begins, and its name.
        var current: String?
        for hit in hits where hit.fresh {
            let name = CompLessonModel.name(of: hit)
            if hit.chord_at <= now {
                current = name
                continue
            }
            let top = y(hit.chord_at)
            guard top > -10 else { continue }
            var line = Path()
            line.move(to: CGPoint(x: 0, y: top))
            line.addLine(to: CGPoint(x: size.width, y: top))
            gc.stroke(line, with: .color(Palette.accent.opacity(0.35)), style: StrokeStyle(lineWidth: 1, dash: [4, 4]))
            gc.draw(Text(name).font(.system(size: 13, weight: .semibold)).foregroundStyle(Palette.accent),
                    at: CGPoint(x: 10, y: top - 10), anchor: .leading)
        }

        // A note two chords share: joined, so the finger stays down.
        for (previous, hit) in zip(hits, hits.dropFirst()) where hit.at > now - 2 {
            let before = Set(CompLessonModel.notes(of: previous))
            for note in CompLessonModel.notes(of: hit) where before.contains(note) {
                guard let x = layout.centerX(of: note) else { continue }
                let from = y(previous.at + Double(previous.length)), to = y(hit.at)
                guard from > to + 1 else { continue }
                gc.fill(Path(CGRect(x: x - 1.5, y: to, width: 3, height: from - to)),
                        with: .color(Palette.accent.opacity(0.35)))
            }
        }

        // The chords.
        for hit in hits {
            let notes = CompLessonModel.notes(of: hit)
            let colour = Self.colour(of: hit)
            let sounding = hit.at <= now && now < hit.at + Double(hit.length)
            for note in notes {
                guard let rect = noteRect(note, at: hit.at, length: Double(hit.length), layout: layout, y: y, height: size.height) else { continue }
                let shape = RoundedRectangle(cornerRadius: 4, style: .continuous).path(in: rect)
                if sounding && hit.grade == Int32(HK_COMP_COMING.rawValue) {
                    gc.drawLayer { layer in
                        layer.addFilter(.shadow(color: colour.opacity(0.6), radius: 6))
                        layer.fill(shape, with: .color(colour.opacity(0.95)))
                    }
                } else {
                    gc.fill(shape, with: .color(colour.opacity(hit.at > now ? 0.8 : 0.9)))
                }
            }
            if hit.pushed && hit.at > now, let first = notes.first, let x = layout.centerX(of: first) {
                gc.draw(Text("push").font(.system(size: 9, weight: .semibold)).foregroundStyle(Palette.accentHot.opacity(0.8)),
                        at: CGPoint(x: x - layout.whiteWidth * 0.7, y: y(hit.at) - 6), anchor: .trailing)
            }
            // Keys you struck that are not in the chord.
            if hit.grade != Int32(HK_COMP_COMING.rawValue) {
                let chord = hit.chord_notes
                for key in CompLessonModel.played(of: hit) where !notes.contains(key) && chord >> UInt32(key % 12) & 1 == 0 {
                    guard let x = layout.centerX(of: key) else { continue }
                    let top = y(hit.at)
                    gc.fill(Path(ellipseIn: CGRect(x: x - 4, y: top - 8, width: 8, height: 8)), with: .color(Palette.clip))
                }
            }
        }

        // Now: the line the chords land on.
        var line = Path()
        line.move(to: CGPoint(x: 0, y: nowY))
        line.addLine(to: CGPoint(x: size.width, y: nowY))
        gc.stroke(line, with: .color(Palette.accent.opacity(0.5)), lineWidth: 1.5)
        // The chord now is named on the line, unless the next is about to land there.
        let changeIsClose = hits.contains { $0.fresh && $0.chord_at > now && y($0.chord_at) > nowY - 34 }
        if let current, !changeIsClose {
            gc.draw(Text(current).font(.system(size: 15, weight: .semibold)).foregroundStyle(Palette.accentHot),
                    at: CGPoint(x: 10, y: nowY - 14), anchor: .leading)
        }
        if let (text, colour) = Self.latest(hits, now: now) {
            gc.draw(Text(text).font(.system(size: 13, weight: .semibold)).foregroundStyle(colour),
                    at: CGPoint(x: size.width - 12, y: nowY - 14), anchor: .trailing)
        }
    }

    /// A note's bar: its bottom edge is when it is due, so it lands on the line as it sounds.
    private func noteRect(_ note: Int, at: Double, length: Double, layout: KeyLayout, y: (Double) -> CGFloat,
                          height: CGFloat) -> CGRect? {
        guard let x = layout.centerX(of: note) else { return nil }
        let bottom = min(y(at), height + 4)
        let top = max(y(at + max(length, 0.15)), -4)
        guard bottom > top + 1 else { return nil }
        let width = layout.whiteWidth * (KeyLayout.isBlack(note) ? 0.58 : 1) * 0.82
        return CGRect(x: x - width / 2, y: top, width: width, height: bottom - top)
    }

    /// Faint beats and stronger bars, moving down with the music.
    private func drawGrid(in gc: inout GraphicsContext, size: CGSize, now: Double, beatsPerBar: Int, barStart: Double,
                          y: (Double) -> CGFloat) {
        var beat = (now - 3).rounded(.down)
        while y(beat) > -2 {
            let top = y(beat)
            if top < size.height {
                let sinceBar = (beat - barStart).truncatingRemainder(dividingBy: Double(beatsPerBar))
                let isBar = abs(sinceBar) < 1e-6 || abs(abs(sinceBar) - Double(beatsPerBar)) < 1e-6
                var line = Path()
                line.move(to: CGPoint(x: 0, y: top))
                line.addLine(to: CGPoint(x: size.width, y: top))
                gc.stroke(line, with: .color(Palette.ink.opacity(isBar ? 0.09 : 0.03)), lineWidth: 1)
            }
            beat += 1
        }
    }

    // MARK: Results

    static func colour(of hit: hk_comp_hit) -> Color {
        switch hit.grade {
        case Int32(HK_COMP_RIGHT.rawValue), Int32(HK_COMP_RIGHT_NOTES.rawValue): Palette.led
        case Int32(HK_COMP_CLOSE.rawValue): Palette.warning
        case Int32(HK_COMP_WRONG.rawValue), Int32(HK_COMP_MISSED.rawValue): Palette.clip
        case Int32(HK_COMP_PASSED.rawValue): Palette.accent.opacity(0.55)
        default: Palette.accent
        }
    }

    /// What the last chord you played came to, for a moment after it.
    private static func latest(_ hits: [hk_comp_hit], now: Double) -> (String, Color)? {
        guard let hit = hits.last(where: { $0.grade != Int32(HK_COMP_COMING.rawValue) && $0.grade != Int32(HK_COMP_PASSED.rawValue) }),
              now - hit.at < 3, let text = describe(hit) else { return nil }
        return (text, colour(of: hit))
    }

    private static func feedback(_ hits: [hk_comp_hit]) -> String? {
        hits.last { $0.grade != Int32(HK_COMP_COMING.rawValue) && $0.grade != Int32(HK_COMP_PASSED.rawValue) }.flatMap(describe)
    }

    static func describe(_ hit: hk_comp_hit) -> String? {
        let what: String
        switch hit.grade {
        case Int32(HK_COMP_RIGHT.rawValue): what = "Right"
        case Int32(HK_COMP_RIGHT_NOTES.rawValue): what = "Right notes, another voicing"
        case Int32(HK_COMP_CLOSE.rawValue): what = "Close"
        case Int32(HK_COMP_WRONG.rawValue): what = "Wrong notes"
        case Int32(HK_COMP_MISSED.rawValue): return "Missed"
        default: return nil
        }
        let ms = Int(hit.timing_ms.rounded())
        if abs(hit.timing_ms) <= 70 { return what + " · on time" }
        return what + (ms > 0 ? " · \(ms) ms late" : " · \(-ms) ms early")
    }
}
