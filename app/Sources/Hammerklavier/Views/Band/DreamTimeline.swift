import SwiftUI
import PianoEngine

/// The dream's notes falling onto the keys they will sound on, so you can see what is coming and
/// play along with it.
///
/// It spans exactly the keyboard's width, so a note falls straight down onto its key. The line at
/// the bottom is now; a note reaches it as it starts to sound, and slides under it as it rings.
/// Faint lines move down every two seconds, and the marks at the side count the seconds ahead.
/// Chords cross the whole width with their names, so a change can be seen coming.
///
/// Notes the dream has decided are drawn solid. Later loop rounds, which may still change or rest,
/// are drawn as outlines. The pad's notes are tall faint columns, and the sparkles small rings.
/// A phrase you played, coming back through Echo Me, is green.
struct DreamTimeline: View {
    let dream: DreamModel

    /// Seconds of the future on screen.
    static let ahead: Double = 16
    private static let nowInset: CGFloat = 8

    @State private var keys = KeyCache()

    var body: some View {
        // Thirty frames a second: the notes move about twenty points a second, so more would cost the
        // main thread without looking any smoother.
        TimelineView(.animation(minimumInterval: 1.0 / 30.0, paused: !dream.isPlaying)) { context in
            Canvas { gc, size in
                draw(in: &gc, size: size, now: dream.clock(at: context.date))
            }
        }
        // The marks counting seconds ahead never move, so they are drawn once, not every frame.
        .background {
            Canvas { gc, size in
                let nowY = size.height - Self.nowInset
                for seconds in stride(from: 4, to: Int(Self.ahead), by: 4) {
                    let y = nowY - CGFloat(seconds) * nowY / Self.ahead
                    gc.draw(Text("\(seconds) s").font(.system(size: 9)).foregroundStyle(Palette.textTertiary.opacity(0.7)),
                            at: CGPoint(x: size.width - 8, y: y), anchor: .trailing)
                }
            }
        }
        .background(RoundedRectangle(cornerRadius: 8, style: .continuous).fill(Palette.well.opacity(0.6)))
        .clipShape(RoundedRectangle(cornerRadius: 8, style: .continuous))
        .overlay {
            if !dream.isPlaying {
                Text("Press Play: the notes fall onto the keys they will sound on, so you can play along.")
                    .font(.system(size: 12))
                    .foregroundStyle(Palette.textTertiary)
            }
        }
        .accessibilityElement()
        .accessibilityLabel("Dream timeline")
        .accessibilityValue(dream.isPlaying ? chordText : "Stopped")
    }

    private var chordText: String {
        dream.chordRoot >= 0 ? Self.chordName(root: dream.chordRoot, notes: dream.chordNotes) : ""
    }

    // MARK: Drawing

    private func draw(in gc: inout GraphicsContext, size: CGSize, now: Double) {
        let nowY = size.height - Self.nowInset
        let perSecond = nowY / Self.ahead
        let layout = keys.layout(width: size.width)
        func y(_ seconds: Double) -> CGFloat { nowY - CGFloat(seconds - now) * perSecond }

        drawGrid(in: &gc, size: size, nowY: nowY, perSecond: perSecond, now: now)
        guard dream.isPlaying else { return }
        let events = dream.events

        // Chords first, under everything: a line where each begins, with its name. The chord now is
        // named at the bottom, unless the next one is about to land there.
        let changeIsClose = events.contains { $0.kind == Int32(HK_DREAM_CHORD.rawValue) && $0.at > now && y($0.at) > nowY - 34 }
        for event in events where event.kind == Int32(HK_DREAM_CHORD.rawValue) {
            let top = y(event.at)
            let isNow = event.at <= now
            guard isNow || top > -20 else { continue }
            let name = Self.chordName(root: Int(event.midi), notes: event.chord_notes)
            if !isNow {
                var line = Path()
                line.move(to: CGPoint(x: 0, y: top))
                line.addLine(to: CGPoint(x: size.width, y: top))
                gc.stroke(line, with: .color(Palette.accent.opacity(0.35)), style: StrokeStyle(lineWidth: 1, dash: [4, 4]))
                let seconds = Int((event.at - now).rounded(.up))
                gc.draw(Text("\(name)  in \(seconds) s").font(.system(size: 11, weight: .semibold)).foregroundStyle(Palette.accent),
                        at: CGPoint(x: 10, y: top - 9), anchor: .leading)
            } else if !changeIsClose {
                gc.draw(Text(name).font(.system(size: 15, weight: .semibold)).foregroundStyle(Palette.accentHot),
                        at: CGPoint(x: 10, y: nowY - 14), anchor: .leading)
            }
        }

        // Pads and drones: faint columns while the chord lasts.
        for event in events where event.kind == Int32(HK_DREAM_PAD.rawValue) || event.kind == Int32(HK_DREAM_DRONE.rawValue) {
            guard let rect = noteRect(event, layout: layout, y: y, nowY: nowY, perSecond: perSecond, widthScale: 0.9) else { continue }
            let drone = event.kind == Int32(HK_DREAM_DRONE.rawValue)
            let shape = RoundedRectangle(cornerRadius: 3, style: .continuous).path(in: rect)
            gc.fill(shape, with: .color(Palette.ink.opacity(drone ? 0.04 : 0.07)))
            gc.stroke(shape, with: .color(Palette.ink.opacity(drone ? 0.08 : 0.14)), lineWidth: 1)
        }

        // Sparkles: a small ring, with a faint tail while they ring.
        for event in events where event.kind == Int32(HK_DREAM_GLINT.rawValue) {
            guard let x = layout.centerX(of: Int(event.midi)) else { continue }
            let start = y(event.at)
            guard start > -10, start - CGFloat(event.length) * perSecond < nowY else { continue }
            let tail = CGRect(x: x - 1, y: max(start - CGFloat(event.length) * perSecond, 0), width: 2,
                              height: max(min(start, nowY) - max(start - CGFloat(event.length) * perSecond, 0), 0))
            gc.fill(Path(tail), with: .color(Palette.ink.opacity(0.12 * Double(event.certainty))))
            if start <= nowY {
                let ring = Path(ellipseIn: CGRect(x: x - 5, y: start - 5, width: 10, height: 10))
                gc.stroke(ring, with: .color(Palette.ink.opacity(0.7 * Double(event.certainty))), lineWidth: 1.5)
            }
        }

        // The phrases: the notes to play along with.
        for event in events where event.kind == Int32(HK_DREAM_PHRASE.rawValue) {
            guard let rect = noteRect(event, layout: layout, y: y, nowY: nowY, perSecond: perSecond, widthScale: 0.82) else { continue }
            let shape = RoundedRectangle(cornerRadius: 4, style: .continuous).path(in: rect)
            let sounding = event.at <= now
            // Your own phrase, coming back, is green.
            let colour = event.yours ? Palette.led : Palette.accent
            if event.certainty >= 1 {
                if sounding {
                    gc.drawLayer { layer in
                        layer.addFilter(.shadow(color: colour.opacity(0.6), radius: 6))
                        layer.fill(shape, with: .color(colour.opacity(0.95)))
                    }
                } else {
                    gc.fill(shape, with: .color(colour.opacity(0.75)))
                }
            } else {
                gc.stroke(shape, with: .color(colour.opacity(0.25 + 0.4 * Double(event.certainty))),
                          style: StrokeStyle(lineWidth: 1.2, dash: event.certainty < 0.5 ? [3, 3] : []))
            }
        }

        // Now: the line the notes land on, lit where something is sounding.
        var line = Path()
        line.move(to: CGPoint(x: 0, y: nowY))
        line.addLine(to: CGPoint(x: size.width, y: nowY))
        gc.stroke(line, with: .color(Palette.accent.opacity(0.5)), lineWidth: 1.5)
        for event in events where event.kind == Int32(HK_DREAM_PHRASE.rawValue) && event.at <= now
            && now < event.at + Double(event.length) {
            guard let x = layout.centerX(of: Int(event.midi)) else { continue }
            let fade = 1 - (now - event.at) / Double(max(event.length, 0.1))
            gc.fill(Path(ellipseIn: CGRect(x: x - 7, y: nowY - 3, width: 14, height: 6)),
                    with: .color(Palette.accentHot.opacity(0.8 * fade)))
        }
    }

    /// A note's bar: its bottom edge is when it starts, so it lands on the line as it sounds, and the
    /// part already played has slid under the line.
    private func noteRect(_ event: hk_dream_event, layout: KeyLayout, y: (Double) -> CGFloat, nowY: CGFloat,
                          perSecond: CGFloat, widthScale: CGFloat) -> CGRect? {
        let note = Int(event.midi)
        guard let x = layout.centerX(of: note) else { return nil }
        let start = y(event.at)
        let end = start - CGFloat(event.length) * perSecond
        let bottom = min(start, nowY)
        let top = max(end, -4)
        guard bottom > top + 1 else { return nil }
        let width = layout.whiteWidth * (KeyLayout.isBlack(note) ? 0.58 : 1) * widthScale
        return CGRect(x: x - width / 2, y: top, width: width, height: bottom - top)
    }

    /// Faint lines every two seconds, moving down with time.
    private func drawGrid(in gc: inout GraphicsContext, size: CGSize, nowY: CGFloat, perSecond: CGFloat, now: Double) {
        var t = (now / 2).rounded(.down) * 2 + 2
        while t < now + Self.ahead {
            let y = nowY - CGFloat(t - now) * perSecond
            var line = Path()
            line.move(to: CGPoint(x: 0, y: y))
            line.addLine(to: CGPoint(x: size.width, y: y))
            gc.stroke(line, with: .color(Palette.ink.opacity(t.truncatingRemainder(dividingBy: 10) == 0 ? 0.06 : 0.03)), lineWidth: 1)
            t += 2
        }
    }

    /// "A", "F♯m": the root and whether the third is major or minor.
    static func chordName(root: Int, notes: UInt32) -> String {
        let names = ["C", "C♯", "D", "E♭", "E", "F", "F♯", "G", "A♭", "A", "B♭", "B"]
        let minor = notes & (1 << UInt32((root + 3) % 12)) != 0 && notes & (1 << UInt32((root + 4) % 12)) == 0
        return names[((root % 12) + 12) % 12] + (minor ? "m" : "")
    }
}

/// The keyboard's layout at one width, kept between frames. The lanes that fall onto the keys share it.
final class KeyCache {
    private var width: CGFloat = -1
    private var cached = KeyLayout(in: .zero)

    func layout(width: CGFloat) -> KeyLayout {
        if width != self.width {
            self.width = width
            cached = KeyLayout(in: CGRect(x: 0, y: 0, width: width, height: 1))
        }
        return cached
    }
}
