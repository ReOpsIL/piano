import DreamKit
import PianoEngine
import SwiftUI

/// How the Flow switch shows the music: as light round a circle, or as a running timeline.
enum FlowStyle: String, CaseIterable, Identifiable {
    case light, timeline

    var id: String { rawValue }

    var title: String {
        switch self {
        case .light: "Light"
        case .timeline: "Timeline"
        }
    }

    var symbol: String {
        switch self {
        case .light: "sparkles"
        case .timeline: "waveform.path"
        }
    }

    var help: String {
        switch self {
        case .light: "The sound and the notes as moving light round a circle"
        case .timeline: "The notes on a running timeline: they arrive from the right and pass through now"
        }
    }
}

/// The Flow timeline: the music running from right to left through a line that is now.
///
/// - Time runs across. What the dream will play arrives from the right, drawn as outlines while it
///   may still change and solid once it is certain; it lights up as it crosses the playhead, with a
///   burst and a ripple, and leaves a fading trail to the left.
/// - Pitch runs up, at true pitch: the scale's steps are faint lines, home brighter, so a maqam's
///   quarter tones sit between the piano's notes. The phrase is joined by a thin line, its melody's
///   contour; the pad's notes are soft bands, the drone a slow wave, the glints white stars.
/// - The chords run along the top with their names; the sound's level along the bottom, a mirrored
///   graph of the last seconds, with the drums' strokes pulsing on its line (deep strokes larger);
///   the playhead itself trembles with the waveform.
/// - In a piece with a length, a thin line across the top fills as it goes.
///
/// The dream only says what plays now and next, so what has played is kept here, in arrays trimmed
/// to what is on screen. Drawn in one Canvas, once a frame, while it is shown.
struct TimelineFlowView: View {
    @Environment(HorizonModel.self) private var model
    @State private var field = TimelineField()

    var body: some View {
        let dream = model.dream
        let colour = Tradition.of(dream.mood).colour
        TimelineView(.animation) { timeline in
            Canvas { gc, size in
                field.step(to: timeline.date, model: model)
                field.draw(in: &gc, size: size, colour: colour, model: model)
            }
        }
        .mask(LinearGradient(stops: [.init(color: .clear, location: 0), .init(color: .black, location: 0.05),
                                     .init(color: .black, location: 0.96), .init(color: .clear, location: 1)],
                             startPoint: .leading, endPoint: .trailing))
        .background(RoundedRectangle(cornerRadius: 14, style: .continuous).fill(Palette.well.opacity(0.55)))
        .overlay(RoundedRectangle(cornerRadius: 14, style: .continuous).strokeBorder(Palette.hairline, lineWidth: 1))
        .clipShape(RoundedRectangle(cornerRadius: 14, style: .continuous))
        .overlay {
            if !dream.isPlaying && !dream.isStarting {
                Text("Press Play: the notes arrive from the right and light up as they pass through now.")
                    .font(.system(size: 13))
                    .foregroundStyle(Palette.textTertiary)
                    .allowsHitTesting(false)
            }
        }
        .accessibilityElement()
        .accessibilityLabel("Flow timeline: the notes arriving and passing through now")
    }
}

/// The state of the timeline between frames: what has played, the level's history, and the sparks.
/// A reference type, changed from inside the Canvas, so frames cost no SwiftUI updates.
@MainActor
final class TimelineField {
    /// Seconds of the past on screen, left of the playhead, and of the future, right of it.
    static let past = 14.0
    static let ahead = 10.0

    private struct Spark {
        var t = 0.0          // seconds on the dream's clock: it drifts left with the music
        var y = 0.0          // fraction of the note area, 0 at the bottom
        var vt = 0.0         // its own drift, seconds per second
        var vy = 0.0         // fraction per second
        var life = 0.0
        var span = 1.0
        var size = 1.0
        var hue = 0          // 0 the tradition's colour, 1 cool, 2 white, 3 yours
    }

    private struct Ripple {
        var t = 0.0
        var value = 0.0      // cents
        var age = 0.0
        var span = 0.0       // 0: unused
        var hue = 0
        var onLane = false   // a drum stroke, on the level graph's line
    }

    /// What has begun, kept after the dream stops listing it, oldest first.
    private var played: [hk_dream_event] = []
    private var playedKeys = Set<Int64>()
    /// What will play, from the dream's latest list.
    private var upcoming: [hk_dream_event] = []

    private var sparks = [Spark](repeating: Spark(), count: 600)
    private var nextSpark = 0
    private var ripples = [Ripple](repeating: Ripple(), count: 32)
    private var nextRipple = 0

    /// The level, sampled thirty times a second of the music, newest last.
    private var levels: [(t: Double, level: Double)] = []
    private var scope = [Float](repeating: 0, count: 1024)
    private var scopeCount = 0
    private var level = 0.0

    private var last: Date?
    private var now = 0.0
    private var time = 0.0
    private var shown = 0.0              // 0 stopped .. 1 playing, eased
    private var breath = 0.0
    private var low = -100.0, high = 1500.0
    private var hasRange = false

    // MARK: Step

    /// Moves everything on to `date`: the clock, the notes begun since the last frame, the level.
    func step(to date: Date, model: HorizonModel) {
        let dt = min(max(date.timeIntervalSince(last ?? date), 0), 0.1)
        last = date
        time += dt
        let dream = model.dream

        // The level, from the output.
        scopeCount = model.readScope(into: &scope)
        var sum: Float = 0
        for i in 0..<scopeCount { sum += scope[i] * scope[i] }
        let rms = scopeCount > 0 ? Double((sum / Float(scopeCount)).squareRoot()) : 0
        let target = min(1, rms * 9)
        level += (target - level) * min(1, dt * (target > level ? 14 : 3))
        breath += ((dream.breathingIn == true ? 1 : 0) - breath) * min(1, dt * 0.8)

        if dream.isPlaying {
            // Follow the dream's clock smoothly: it is read sixty times a second and would jitter.
            let clock = dream.clock(at: date)
            if clock < now - 1 || abs(clock - now) > 0.5 || shown == 0 {
                if clock < now - 1 { reset() }
                now = clock
            } else {
                now += dt
                now += (clock - now) * min(1, dt * 4)
            }
            shown = min(1, shown + dt * 1.5)
            merge(dream.events, scale: TrueScale(dream: dream))
            if levels.last.map({ now - $0.t >= 1.0 / 30 }) ?? true {
                levels.append((now, level))
                if let first = levels.first, now - first.t > Self.past + 1 { levels.removeFirst(min(levels.count, 4)) }
            }
        } else {
            shown = max(0, shown - dt * 0.8)
            if shown == 0, !played.isEmpty { reset() }
        }

        for i in sparks.indices where sparks[i].life > 0 {
            sparks[i].life -= dt
            sparks[i].t += sparks[i].vt * dt
            sparks[i].y += sparks[i].vy * dt
            sparks[i].vy *= 1 - 0.9 * dt
            sparks[i].vt *= 1 - 0.6 * dt
        }
        for i in ripples.indices where ripples[i].span > 0 {
            ripples[i].age += dt
            if ripples[i].age >= ripples[i].span { ripples[i].span = 0 }
        }
    }

    private func reset() {
        played.removeAll(keepingCapacity: true)
        playedKeys.removeAll(keepingCapacity: true)
        upcoming.removeAll(keepingCapacity: true)
        levels.removeAll(keepingCapacity: true)
        hasRange = false
    }

    /// One number per event, so a note is kept once however many lists it appears in.
    private static func key(_ event: hk_dream_event) -> Int64 {
        Int64((event.at * 1000).rounded()) << 16 | Int64(event.midi & 0x7f) << 8 | Int64(event.voice & 0xf) << 4 | Int64(event.kind & 0xf)
    }

    /// Keeps what has begun; the rest is what will come. Each note is lit once, as it begins.
    private func merge(_ events: [hk_dream_event], scale: TrueScale) {
        upcoming.removeAll(keepingCapacity: true)
        for event in events {
            guard event.at <= now else { upcoming.append(event); continue }
            let key = Self.key(event)
            guard playedKeys.insert(key).inserted else { continue }
            played.append(event)
            if now - event.at < 0.4 { light(event, scale: scale) }
        }
        // Trim what has scrolled off the left.
        let gone = now - Self.past - 1
        if let firstKept = played.firstIndex(where: { $0.at + Double($0.length) > gone || $0.at > gone }), firstKept > 0 {
            for event in played[..<firstKept] { playedKeys.remove(Self.key(event)) }
            played.removeFirst(firstKept)
        }
        if played.count > 800 {
            for event in played.prefix(played.count - 800) { playedKeys.remove(Self.key(event)) }
            played.removeFirst(played.count - 800)
        }
    }

    /// A note begins: a ripple, and a burst of sparks thrown back along the trail.
    private func light(_ event: hk_dream_event, scale: TrueScale) {
        let kind = Int32(event.kind)
        guard kind != Int32(HK_DREAM_CHORD.rawValue), kind != Int32(HK_DREAM_DRONE.rawValue) else { return }
        if kind == Int32(HK_DREAM_STROKE.rawValue) {
            ripples[nextRipple] = Ripple(t: event.at, value: 0, age: 0, span: 0.6, hue: 0, onLane: true)
            nextRipple = (nextRipple + 1) % ripples.count
            return
        }
        var value = Self.value(midi: Int(event.midi), scale: scale)
        if kind == Int32(HK_DREAM_GLINT.rawValue) {
            while value < low { value += 1200 }
            while value > high { value -= 1200 }
        }
        let hue = event.yours ? 3 : kind == Int32(HK_DREAM_GLINT.rawValue) ? 2 : kind == Int32(HK_DREAM_PAD.rawValue) ? 1 : 0
        let count = kind == Int32(HK_DREAM_PHRASE.rawValue) ? 22 : kind == Int32(HK_DREAM_GLINT.rawValue) ? 14 : 6
        let y = fraction(value)
        for _ in 0..<count {
            let span = Double.random(in: 0.5...1.6)
            sparks[nextSpark] = Spark(t: event.at, y: y + Double.random(in: -0.01...0.01),
                                      vt: Double.random(in: -1.4...0.35), vy: Double.random(in: -0.35...0.35),
                                      life: span, span: span, size: Double.random(in: 0.5...1.4), hue: hue)
            nextSpark = (nextSpark + 1) % sparks.count
        }
        if kind != Int32(HK_DREAM_PAD.rawValue) {
            ripples[nextRipple] = Ripple(t: event.at, value: value, age: 0,
                                         span: kind == Int32(HK_DREAM_GLINT.rawValue) ? 0.7 : 1.2, hue: hue)
            nextRipple = (nextRipple + 1) % ripples.count
        }
    }

    /// Cents above the home below the lowest octave, at true pitch: each octave adds 1200.
    static func value(midi: Int, scale: TrueScale) -> Double {
        let octave = Int((Double(midi - scale.home) / 12).rounded(.down))
        return Double(octave) * 1200 + scale.cents(ofMIDI: midi)
    }

    /// A pitch as a fraction of the note area's height, 0 at the bottom.
    private func fraction(_ value: Double) -> Double { (value - low) / max(high - low, 1) }

    // MARK: Draw

    private struct Frame {
        let size: CGSize
        let playX: CGFloat
        let perSecond: CGFloat
        let noteTop: CGFloat
        let noteBottom: CGFloat
        let levelMid: CGFloat
        let levelHalf: CGFloat
        let chordY: CGFloat
        let now: Double

        func x(_ t: Double) -> CGFloat { playX + CGFloat(t - now) * perSecond }
    }

    func draw(in gc: inout GraphicsContext, size: CGSize, colour: Color, model: HorizonModel) {
        let dream = model.dream
        let scale = TrueScale(dream: dream)
        let cool = Color(red: 0.42, green: 0.74, blue: 1.0)
        let mine = Palette.led
        let span = Self.past + Self.ahead
        let axis: CGFloat = 16
        let levelBand = max(28, size.height * 0.15)
        let frame = Frame(size: size, playX: size.width * CGFloat(Self.past / span), perSecond: size.width / CGFloat(span),
                          noteTop: 40, noteBottom: size.height - axis - levelBand - 10,
                          levelMid: size.height - axis - levelBand / 2 - 2, levelHalf: levelBand / 2 - 2,
                          chordY: 16, now: now)
        updateRange(scale: scale, frame: frame)
        func y(_ value: Double) -> CGFloat {
            frame.noteBottom - CGFloat(fraction(value)) * (frame.noteBottom - frame.noteTop)
        }
        /// Pads, drones and glints are folded by octaves into what is on screen, so they do not stretch it.
        func folded(_ value: Double) -> Double {
            var v = value
            while v < low { v += 1200 }
            while v > high { v -= 1200 }
            return max(low, v)
        }

        // The future is a little lit, as if the light came from there; breathing in widens it.
        let veil = 0.05 + 0.05 * breath
        gc.fill(Path(CGRect(x: frame.playX, y: 0, width: size.width - frame.playX, height: size.height)),
                with: .linearGradient(Gradient(colors: [colour.opacity(veil * shown), cool.opacity(veil * 0.4 * shown), .clear]),
                                      startPoint: CGPoint(x: frame.playX, y: 0), endPoint: CGPoint(x: size.width, y: 0)))

        drawPitchGrid(in: &gc, frame: frame, scale: scale, y: y)
        drawTimeGrid(in: &gc, frame: frame, colour: colour)
        drawLevels(in: &gc, frame: frame, colour: colour, cool: cool)
        drawProgress(in: &gc, frame: frame, colour: colour, dream: dream)

        guard shown > 0 else {
            drawPlayhead(in: &gc, frame: frame, colour: colour, sounding: [])
            return
        }
        var lit = gc
        lit.opacity = shown
        lit.blendMode = .plusLighter

        let all = played + upcoming
        let left = now - Self.past - 0.5, right = now + Self.ahead + 0.5
        func visible(_ e: hk_dream_event) -> Bool { e.at < right && e.at + Double(max(e.length, 0.05)) > left }
        let barHeight = max(4, min(11, (frame.noteBottom - frame.noteTop) * 100 / CGFloat(max(high - low, 1)) * 0.75))

        // Chords along the top, and a faint line down where each coming one begins.
        for event in all where event.kind == Int32(HK_DREAM_CHORD.rawValue) && visible(event) {
            let x0 = frame.x(event.at), x1 = frame.x(event.at + Double(max(event.length, 0.5)))
            let isNow = event.at <= now && now < event.at + Double(event.length)
            let rect = CGRect(x: x0 + 1, y: frame.chordY - 9, width: max(x1 - x0 - 2, 2), height: 18)
            let shape = Capsule().path(in: rect)
            lit.fill(shape, with: .color(colour.opacity(isNow ? 0.22 : event.at > now ? 0.06 : 0.09)))
            lit.stroke(shape, with: .color(colour.opacity(isNow ? 0.6 : 0.22 * Double(max(event.certainty, 0.3)))),
                       style: StrokeStyle(lineWidth: 1, dash: event.certainty < 0.999 ? [3, 3] : []))
            if event.at > now {
                var line = Path()
                line.move(to: CGPoint(x: x0, y: frame.chordY + 10))
                line.addLine(to: CGPoint(x: x0, y: frame.noteBottom))
                lit.stroke(line, with: .color(colour.opacity(0.12)), style: StrokeStyle(lineWidth: 1, dash: [2, 5]))
            }
            let visibleLeft = max(rect.minX, 0), visibleRight = min(rect.maxX, size.width)
            if visibleRight - visibleLeft > 34 {
                let name = DreamNotes.name(root: Int(event.midi), notes: event.chord_notes)
                gc.draw(Text(name).font(.system(size: 11, weight: isNow ? .semibold : .regular))
                            .foregroundStyle(isNow ? Palette.accentHot.opacity(shown) : Palette.textSecondary.opacity(0.8 * shown)),
                        at: CGPoint(x: (max(visibleLeft, rect.minX + 6) + min(visibleRight, rect.maxX)) / 2, y: frame.chordY))
            }
        }

        // The drone: a slow wave at its pitch, swelling with the level.
        for event in all where event.kind == Int32(HK_DREAM_DRONE.rawValue) && visible(event) {
            let base = y(folded(Self.value(midi: Int(event.midi), scale: scale)))
            let x0 = max(frame.x(event.at), 0), x1 = min(frame.x(event.at + Double(event.length)), size.width)
            guard x1 > x0 + 2 else { continue }
            var wave = Path()
            var x = x0
            while x <= x1 {
                let phase = Double(x) * 0.035 + time * 1.3
                let point = CGPoint(x: x, y: base + CGFloat(sin(phase)) * (2 + 3 * level))
                if x == x0 { wave.move(to: point) } else { wave.addLine(to: point) }
                x += 4
            }
            let future = event.at > now
            lit.stroke(wave, with: .color(cool.opacity(future ? 0.14 : 0.32)), lineWidth: 1.4)
            lit.stroke(wave, with: .color(cool.opacity(future ? 0.03 : 0.07)), lineWidth: 7)
        }

        // Pads: soft bands, brightest while they sound.
        for event in all where event.kind == Int32(HK_DREAM_PAD.rawValue) && visible(event) {
            let mid = y(folded(Self.value(midi: Int(event.midi), scale: scale)))
            let x0 = frame.x(event.at), x1 = frame.x(event.at + Double(event.length))
            let rect = CGRect(x: x0, y: mid - barHeight * 0.9, width: max(x1 - x0, 2), height: barHeight * 1.8)
            let sounding = event.at <= now && now < event.at + Double(event.length)
            let opacity = (sounding ? 0.16 : event.at > now ? 0.05 : 0.08) * Double(max(event.certainty, 0.4))
            lit.fill(RoundedRectangle(cornerRadius: barHeight, style: .continuous).path(in: rect),
                     with: .linearGradient(Gradient(colors: [cool.opacity(opacity * 0.3), cool.opacity(opacity), cool.opacity(opacity * 0.3)]),
                                           startPoint: CGPoint(x: 0, y: rect.minY), endPoint: CGPoint(x: 0, y: rect.maxY)))
        }

        // The phrase's contour: a thin line through each note's start, solid where played.
        let phrase = all.filter { $0.kind == Int32(HK_DREAM_PHRASE.rawValue) && visible($0) }.sorted { $0.at < $1.at }
        var contourPast = Path(), contourAhead = Path()
        var previous: CGPoint?
        for event in phrase {
            let point = CGPoint(x: frame.x(event.at), y: y(Self.value(midi: Int(event.midi), scale: scale)))
            if let from = previous, point.x - from.x < frame.perSecond * 3 {
                let control = CGPoint(x: (from.x + point.x) / 2, y: from.y)
                var segment = Path()
                segment.move(to: from)
                segment.addQuadCurve(to: point, control: control)
                if event.at <= now { contourPast.addPath(segment) } else { contourAhead.addPath(segment) }
            }
            previous = point
        }
        lit.stroke(contourPast, with: .color(colour.opacity(0.28)), lineWidth: 1)
        lit.stroke(contourAhead, with: .color(colour.opacity(0.14)), style: StrokeStyle(lineWidth: 1, dash: [2, 4]))

        // The phrase's notes.
        var sounding: [(CGFloat, Color)] = []
        for event in phrase {
            let mid = y(Self.value(midi: Int(event.midi), scale: scale))
            let x0 = frame.x(event.at), x1 = frame.x(event.at + Double(max(event.length, 0.08)))
            let rect = CGRect(x: x0, y: mid - barHeight / 2, width: max(x1 - x0, 3), height: barHeight)
            let shape = RoundedRectangle(cornerRadius: barHeight / 2, style: .continuous).path(in: rect)
            let tint = event.yours ? mine : colour
            if event.at > now {
                // Coming: an outline, dashed while it may change.
                if event.certainty >= 0.999 {
                    lit.fill(shape, with: .color(tint.opacity(0.12)))
                    lit.stroke(shape, with: .color(tint.opacity(0.65)), lineWidth: 1)
                } else {
                    lit.stroke(shape, with: .color(tint.opacity(0.15 + 0.35 * Double(event.certainty))),
                               style: StrokeStyle(lineWidth: 1, dash: [3, 3]))
                }
            } else if now < event.at + Double(event.length) {
                // Sounding: lit, with a glow, the part still to ring brighter.
                let fade = 1 - (now - event.at) / Double(max(event.length, 0.1))
                let glow = rect.insetBy(dx: -6, dy: -6)
                lit.fill(RoundedRectangle(cornerRadius: barHeight, style: .continuous).path(in: glow),
                         with: .color(tint.opacity(0.10 + 0.15 * fade)))
                lit.fill(shape, with: .linearGradient(Gradient(colors: [tint.opacity(0.55), Color.white.opacity(0.85), tint.opacity(0.9)]),
                                                      startPoint: CGPoint(x: x0, y: 0), endPoint: CGPoint(x: max(x1, x0 + 3), y: 0)))
                sounding.append((mid, tint))
            } else {
                // Played: fading as it goes.
                let age = (now - event.at - Double(event.length)) / Self.past
                lit.fill(shape, with: .color(tint.opacity(max(0.08, 0.6 * (1 - age)))))
            }
        }

        // Glints: white stars that twinkle while they ring.
        for event in all where event.kind == Int32(HK_DREAM_GLINT.rawValue) && visible(event) {
            let centre = CGPoint(x: frame.x(event.at), y: y(folded(Self.value(midi: Int(event.midi), scale: scale))))
            let ringing = event.at <= now && now < event.at + Double(max(event.length, 0.6))
            let future = event.at > now
            let twinkle = ringing ? 1 + 0.35 * sin(time * 14 + Double(event.midi)) : 1
            let radius = (future ? 3.5 : ringing ? 6 : 3) * twinkle
            let opacity = future ? 0.35 * Double(event.certainty) : ringing ? 1 : 0.4 * (1 - (now - event.at) / Self.past)
            lit.fill(star(at: centre, radius: radius), with: .color(Color.white.opacity(max(0.05, opacity))))
            if ringing { sounding.append((centre.y, .white)) }
        }

        // The drums' strokes on the level's line: coming ones hollow, played ones fading.
        for event in all where event.kind == Int32(HK_DREAM_STROKE.rawValue) && visible(event) {
            let x = frame.x(event.at)
            let depth = CGFloat(max(0, min(1, Double(76 - Int(event.midi)) / 30)))
            let radius = 1.6 + 2.6 * depth
            let dot = Path(ellipseIn: CGRect(x: x - radius, y: frame.levelMid - radius, width: 2 * radius, height: 2 * radius))
            if event.at > now {
                lit.stroke(dot, with: .color(colour.opacity(0.4)), lineWidth: 1)
            } else {
                let age = (now - event.at) / Self.past
                let flash = max(0, 1 - (now - event.at) * 3)
                lit.fill(dot, with: .color((flash > 0 ? Color.white : colour).opacity(max(0.1, 0.8 * (1 - age) + 0.2 * flash))))
                var tick = Path()
                tick.move(to: CGPoint(x: x, y: frame.levelMid - frame.levelHalf * (0.3 + 0.5 * depth)))
                tick.addLine(to: CGPoint(x: x, y: frame.levelMid + frame.levelHalf * (0.3 + 0.5 * depth)))
                lit.stroke(tick, with: .color(colour.opacity(0.25 * (1 - age) + 0.4 * flash)), lineWidth: 1)
            }
        }

        // Ripples where notes began, carried left with the music.
        for ripple in ripples where ripple.span > 0 {
            let progress = ripple.age / ripple.span
            let radius = ripple.onLane ? 3 + CGFloat(progress) * 16 : 4 + CGFloat(progress) * 34
            let centre = CGPoint(x: frame.x(ripple.t), y: ripple.onLane ? frame.levelMid : y(folded(ripple.value)))
            let tint: Color = ripple.hue == 2 ? .white : ripple.hue == 3 ? mine : colour
            lit.stroke(Path(ellipseIn: CGRect(x: centre.x - radius, y: centre.y - radius, width: 2 * radius, height: 2 * radius)),
                       with: .color(tint.opacity(0.5 * (1 - progress))), lineWidth: 1.2)
        }

        // Sparks.
        let noteHeight = frame.noteBottom - frame.noteTop
        for spark in sparks where spark.life > 0 {
            let fade = min(1, spark.life / spark.span * 1.5)
            let point = CGPoint(x: frame.x(spark.t), y: frame.noteBottom - CGFloat(spark.y) * noteHeight)
            let tint: Color = spark.hue == 0 ? colour : spark.hue == 1 ? cool : spark.hue == 2 ? .white : mine
            let dot = 1.3 * spark.size
            lit.fill(Path(ellipseIn: CGRect(x: point.x - dot, y: point.y - dot, width: 2 * dot, height: 2 * dot)),
                     with: .color(tint.opacity(0.85 * fade)))
        }

        drawPlayhead(in: &gc, frame: frame, colour: colour, sounding: sounding)
    }

    /// Follows the notes on screen, eased, so the view neither jumps nor wastes its height.
    private func updateRange(scale: TrueScale, frame: Frame) {
        let left = now - Self.past, right = now + Self.ahead
        var lo = Double.infinity, hi = -Double.infinity
        // The phrase sets the range; the glints, folded into it, only when no phrase is on screen.
        for kind in [Int32(HK_DREAM_PHRASE.rawValue), Int32(HK_DREAM_GLINT.rawValue)] where !lo.isFinite {
            for event in played + upcoming where event.kind == kind && event.at < right && event.at + Double(event.length) > left {
                let v = Self.value(midi: Int(event.midi), scale: scale)
                lo = min(lo, v)
                hi = max(hi, v)
            }
        }
        guard lo.isFinite else {
            if !hasRange { low = 4700; high = 6500 }
            return
        }
        var targetLow = lo - 250, targetHigh = hi + 250
        if targetHigh - targetLow < 1800 {
            let middle = (targetLow + targetHigh) / 2
            targetLow = middle - 900
            targetHigh = middle + 900
        }
        if !hasRange {
            low = targetLow
            high = targetHigh
            hasRange = true
        } else {
            low += (targetLow - low) * 0.02
            high += (targetHigh - high) * 0.02
        }
    }

    /// The scale's steps as faint lines across, at true pitch; home brighter and named.
    private func drawPitchGrid(in gc: inout GraphicsContext, frame: Frame, scale: TrueScale, y: (Double) -> CGFloat) {
        guard !scale.degrees.isEmpty else { return }
        let first = Int((low / 1200).rounded(.down)), last = Int((high / 1200).rounded(.up))
        var lastLabel = CGFloat.infinity
        for octave in first...last {
            for degree in scale.degrees {
                let value = Double(octave) * 1200 + degree.cents
                let lineY = y(value)
                guard lineY >= frame.noteTop - 6, lineY <= frame.noteBottom + 6 else { continue }
                let isHome = degree.semitones == 0
                var line = Path()
                line.move(to: CGPoint(x: 0, y: lineY))
                line.addLine(to: CGPoint(x: frame.size.width, y: lineY))
                gc.stroke(line, with: .color(Palette.ink.opacity(isHome ? 0.11 : degree.dwell ? 0.06 : 0.035)),
                          style: StrokeStyle(lineWidth: 1, dash: degree.skipped ? [2, 6] : []))
                if isHome || abs(lineY - lastLabel) >= 13 {
                    lastLabel = lineY
                    gc.draw(Text(NoteName.tuned(home: scale.home, cents: degree.cents))
                                .font(.system(size: 9, weight: isHome ? .semibold : .regular))
                                .foregroundStyle(isHome ? Palette.textSecondary : Palette.textTertiary.opacity(0.8)),
                            at: CGPoint(x: frame.size.width * 0.06, y: lineY - 1), anchor: .bottomLeading)
                }
            }
        }
    }

    /// Lines every two seconds moving left, the clock under every tenth.
    private func drawTimeGrid(in gc: inout GraphicsContext, frame: Frame, colour: Color) {
        var t = ((now - Self.past) / 2).rounded(.down) * 2
        while t <= now + Self.ahead {
            let x = frame.x(t)
            let major = Int(t.rounded()) % 10 == 0
            var line = Path()
            line.move(to: CGPoint(x: x, y: frame.chordY + 12))
            line.addLine(to: CGPoint(x: x, y: frame.size.height - 16))
            gc.stroke(line, with: .color(Palette.ink.opacity(major ? 0.06 : 0.025)), lineWidth: 1)
            if major, t >= 0, abs(x - frame.playX) > 28 {
                let seconds = Int(t.rounded())
                gc.draw(Text(String(format: "%d:%02d", seconds / 60, seconds % 60)).font(.system(size: 9).monospacedDigit())
                            .foregroundStyle(Palette.textTertiary.opacity(t > now ? 0.6 : 0.9)),
                        at: CGPoint(x: x, y: frame.size.height - 8))
            }
            t += 2
        }
        if shown > 0 {
            let seconds = max(0, Int(now))
            gc.draw(Text(String(format: "%d:%02d", seconds / 60, seconds % 60)).font(.system(size: 10, weight: .semibold).monospacedDigit())
                        .foregroundStyle(colour.opacity(shown)),
                    at: CGPoint(x: frame.playX, y: frame.size.height - 8))
        }
    }

    /// The level of the last seconds as a mirrored graph flowing left from the playhead.
    private func drawLevels(in gc: inout GraphicsContext, frame: Frame, colour: Color, cool: Color) {
        var baseline = Path()
        baseline.move(to: CGPoint(x: 0, y: frame.levelMid))
        baseline.addLine(to: CGPoint(x: frame.size.width, y: frame.levelMid))
        gc.stroke(baseline, with: .color(Palette.ink.opacity(0.05)), style: StrokeStyle(lineWidth: 1, dash: [1, 3]))
        guard levels.count > 1, shown > 0 else { return }
        var top = Path(), area = Path()
        var points: [CGPoint] = []
        points.reserveCapacity(levels.count + 1)
        for sample in levels where sample.t >= now - Self.past - 0.5 {
            points.append(CGPoint(x: frame.x(sample.t), y: frame.levelMid - CGFloat(sample.level) * frame.levelHalf))
        }
        points.append(CGPoint(x: frame.playX, y: frame.levelMid - CGFloat(level) * frame.levelHalf))
        guard let first = points.first else { return }
        top.move(to: first)
        area.move(to: CGPoint(x: first.x, y: frame.levelMid))
        for point in points {
            top.addLine(to: point)
            area.addLine(to: point)
        }
        for point in points.reversed() {
            area.addLine(to: CGPoint(x: point.x, y: 2 * frame.levelMid - point.y))
        }
        area.closeSubpath()
        var lit = gc
        lit.opacity = shown
        lit.blendMode = .plusLighter
        lit.fill(area, with: .linearGradient(Gradient(colors: [cool.opacity(0.0), cool.opacity(0.10), colour.opacity(0.35)]),
                                             startPoint: CGPoint(x: 0, y: 0), endPoint: CGPoint(x: frame.playX, y: 0)))
        lit.stroke(top, with: .linearGradient(Gradient(colors: [colour.opacity(0.0), colour.opacity(0.8)]),
                                              startPoint: CGPoint(x: 0, y: 0), endPoint: CGPoint(x: frame.playX, y: 0)),
                   lineWidth: 1.2)
    }

    /// In a piece with a length, how much has played, as a line across the top.
    private func drawProgress(in gc: inout GraphicsContext, frame: Frame, colour: Color, dream: DreamModel) {
        guard let remaining = dream.remainingSeconds, dream.isPlaying else { return }
        let total = Double(dream.seconds + remaining)
        guard total > 0 else { return }
        let done = min(1, max(0, (now) / total))
        let width = frame.size.width * CGFloat(done)
        gc.fill(Path(CGRect(x: 0, y: 0, width: frame.size.width, height: 2)), with: .color(Palette.ink.opacity(0.05)))
        gc.fill(Path(CGRect(x: 0, y: 0, width: width, height: 2)),
                with: .linearGradient(Gradient(colors: [colour.opacity(0.2), colour]), startPoint: .zero, endPoint: CGPoint(x: width, y: 0)))
        gc.fill(Path(ellipseIn: CGRect(x: width - 3, y: -2, width: 6, height: 6)), with: .color(Color.white.opacity(0.9)))
    }

    /// Now: a glowing line that trembles with the sound, lit where notes are sounding.
    private func drawPlayhead(in gc: inout GraphicsContext, frame: Frame, colour: Color, sounding: [(CGFloat, Color)]) {
        let x = frame.playX
        let height = frame.size.height
        var lit = gc
        lit.blendMode = .plusLighter
        let halo = 26 + 30 * level
        lit.fill(Path(CGRect(x: x - halo, y: 0, width: 2 * halo, height: height - 16)),
                 with: .linearGradient(Gradient(colors: [.clear, colour.opacity(0.08 + 0.12 * level * max(shown, 0.3)), .clear]),
                                       startPoint: CGPoint(x: x - halo, y: 0), endPoint: CGPoint(x: x + halo, y: 0)))

        // The waveform along the line.
        var line = Path()
        let top = frame.chordY + 12, bottom = height - 18
        let steps = 120
        for i in 0...steps {
            let fraction = Double(i) / Double(steps)
            let sample = scopeCount > 0 ? Double(scope[min(scopeCount - 1, Int(fraction * Double(scopeCount - 1)))]) : 0
            let point = CGPoint(x: x + CGFloat(max(-1, min(1, sample * 4))) * 10 * CGFloat(shown), y: top + CGFloat(fraction) * (bottom - top))
            if i == 0 { line.move(to: point) } else { line.addLine(to: point) }
        }
        lit.stroke(line, with: .color(colour.opacity(0.25)), lineWidth: 4)
        lit.stroke(line, with: .color(Color.white.opacity(0.35 + 0.45 * shown)), lineWidth: 1)

        for (y, tint) in sounding {
            lit.fill(Path(ellipseIn: CGRect(x: x - 14, y: y - 14, width: 28, height: 28)),
                     with: .radialGradient(Gradient(colors: [tint.opacity(0.7), .clear]), center: CGPoint(x: x, y: y), startRadius: 0, endRadius: 14))
            lit.fill(Path(ellipseIn: CGRect(x: x - 2.5, y: y - 2.5, width: 5, height: 5)), with: .color(.white))
        }
    }

    /// A four-pointed star.
    private func star(at centre: CGPoint, radius: CGFloat) -> Path {
        var path = Path()
        let inner = radius * 0.28
        for i in 0..<8 {
            let angle = Double(i) * .pi / 4 - .pi / 2
            let r = i % 2 == 0 ? radius : inner
            let point = CGPoint(x: centre.x + r * CGFloat(cos(angle)), y: centre.y + r * CGFloat(sin(angle)))
            if i == 0 { path.move(to: point) } else { path.addLine(to: point) }
        }
        path.closeSubpath()
        return path
    }
}
