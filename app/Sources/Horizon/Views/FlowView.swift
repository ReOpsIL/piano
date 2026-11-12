import DreamKit
import PianoEngine
import SwiftUI

/// The Flow view: the sound and the music's movement as light.
///
/// - The sound itself, read from the engine's output, drawn round a circle as a slowly turning
///   ring, with the last few rings left behind as echoes widening outward: the waveform's flow.
/// - Each note thrown off as a spray of particles from its place on the circle (its true pitch,
///   home at the top, as on the scale circle), drifting outward and curling like smoke: the melody's
///   flow. The drone breathes a slow stream from its two notes; glints scatter white sparks.
/// - A core that swells with the level, and with the breath in a mood that breathes.
///
/// Everything is drawn in one Canvas, once a frame, from a particle pool of fixed size, so a long
/// session costs the same as a short one. It runs only while shown: the switch in the header turns
/// it off and the scale circle comes back.
struct FlowView: View {
    @Environment(HorizonModel.self) private var model
    @State private var flow = FlowField()

    var body: some View {
        let dream = model.dream
        let colour = Tradition.of(dream.mood).colour
        TimelineView(.animation) { timeline in
            Canvas { gc, size in
                flow.step(to: timeline.date, model: model)
                flow.draw(in: &gc, size: size, colour: colour, breathing: dream.breathingIn)
            }
        }
        .aspectRatio(1, contentMode: .fit)
        .accessibilityElement()
        .accessibilityLabel("Flow: the sound and the notes as moving light")
    }
}

/// The state of the Flow view between frames: a pool of particles, the echoes of the ring, and
/// what has been heard. A reference type, changed from inside the Canvas, so frames cost no
/// SwiftUI updates.
@MainActor
final class FlowField {
    private struct Particle {
        var angle = 0.0        // radians, 0 at the top
        var radius = 0.0       // fraction of the field's radius
        var speed = 0.0        // outward, per second
        var swirl = 0.0        // turning, radians per second
        var life = 0.0         // seconds left
        var span = 1.0         // seconds it lives
        var size = 1.0
        var hue = 0            // 0 tradition's colour, 1 cool, 2 white
    }

    private var particles = [Particle](repeating: Particle(), count: 900)
    private var next = 0
    private var last: Date?
    private var time = 0.0
    private var spin = 0.0
    private var level = 0.0
    private var scope = [Float](repeating: 0, count: 1024)
    private var rings: [[CGPoint]] = []  // in unit coordinates, newest last
    private var ringClock = 0.0
    private var heardUntil = -1.0         // the dream's clock up to which notes have been sprayed
    private var droneClock = 0.0

    private static let ringCount = 7

    /// Moves everything on to `date`, reading the sound and the notes begun since the last frame.
    func step(to date: Date, model: HorizonModel) {
        let dt = min(max(date.timeIntervalSince(last ?? date), 0), 0.1)
        last = date
        time += dt
        spin += dt * 0.08

        // The level, from the output.
        let read = model.readScope(into: &scope)
        var sum: Float = 0
        for i in 0..<read { sum += scope[i] * scope[i] }
        let rms = read > 0 ? Double((sum / Float(read)).squareRoot()) : 0
        let target = min(1, rms * 9)
        level += (target - level) * min(1, dt * (target > level ? 12 : 2.5))

        // A ring of the sound every few frames, the older ones carried outward.
        ringClock += dt
        if ringClock > 0.09, read > 0 {
            ringClock = 0
            rings.append(ring(samples: read))
            if rings.count > Self.ringCount { rings.removeFirst() }
        }

        // Notes begun since the last frame, sprayed from their place.
        let dream = model.dream
        if dream.isPlaying {
            let scale = TrueScale(dream: dream)
            let now = dream.clock(at: date)
            if heardUntil < 0 || now < heardUntil - 1 { heardUntil = now - 0.05 }
            for event in dream.events where event.at > heardUntil && event.at <= now {
                let angle = scale.cents(ofMIDI: Int(event.midi)) / 1200 * 2 * .pi
                switch Int32(event.kind) {
                case Int32(HK_DREAM_PHRASE.rawValue): spray(at: angle, count: 26, hue: 0, force: 1.0)
                case Int32(HK_DREAM_GLINT.rawValue): spray(at: angle, count: 18, hue: 2, force: 1.4)
                case Int32(HK_DREAM_PAD.rawValue): spray(at: angle, count: 8, hue: 1, force: 0.5)
                default: break
                }
            }
            heardUntil = now
            // The drone breathes a slow stream from home and its second note.
            droneClock += dt
            if droneClock > 0.12 {
                droneClock = 0
                let droneStep = Double(ScaleCircle.droneStep(dream)) / 12 * 2 * .pi
                spray(at: 0, count: 1, hue: 1, force: 0.35)
                spray(at: droneStep, count: 1, hue: 1, force: 0.35)
            }
        } else {
            heardUntil = -1
        }

        for i in particles.indices where particles[i].life > 0 {
            particles[i].life -= dt
            particles[i].radius += particles[i].speed * dt
            particles[i].speed *= (1 - 0.35 * dt)
            // A curl that changes with time and distance, so the streams bend like smoke.
            particles[i].angle += (particles[i].swirl + 0.25 * sin(time * 0.4 + particles[i].radius * 6)) * dt
        }
    }

    private func spray(at angle: Double, count: Int, hue: Int, force: Double) {
        for _ in 0..<count {
            let span = Double.random(in: 2.5...5.5) * (hue == 1 ? 1.6 : 1)
            particles[next] = Particle(angle: angle + Double.random(in: -0.06...0.06),
                                       radius: 0.72 + Double.random(in: -0.02...0.02),
                                       speed: force * Double.random(in: 0.05...0.22),
                                       swirl: Double.random(in: -0.35...0.35),
                                       life: span, span: span, size: Double.random(in: 0.6...1.6) * (hue == 2 ? 0.8 : 1), hue: hue)
            next = (next + 1) % particles.count
        }
    }

    /// The sound round a circle: each sample pushes the radius out or in.
    private func ring(samples: Int) -> [CGPoint] {
        let points = 160
        var ring: [CGPoint] = []
        ring.reserveCapacity(points)
        for i in 0..<points {
            let sample = Double(scope[min(samples - 1, i * samples / points)])
            let r = 0.5 + max(-0.18, min(0.18, sample * 1.6))
            let angle = Double(i) / Double(points) * 2 * .pi + spin
            ring.append(CGPoint(x: r * cos(angle), y: r * sin(angle)))
        }
        return ring
    }

    func draw(in gc: inout GraphicsContext, size: CGSize, colour: Color, breathing: Bool?) {
        let side = min(size.width, size.height)
        let centre = CGPoint(x: size.width / 2, y: size.height / 2)
        let field = side * 0.5
        let cool = Color(red: 0.42, green: 0.74, blue: 1.0)

        // A dark well with a glow that swells with the sound.
        let glow = 0.10 + 0.35 * level
        gc.fill(Path(ellipseIn: CGRect(x: centre.x - field, y: centre.y - field, width: 2 * field, height: 2 * field)),
                with: .radialGradient(Gradient(colors: [colour.opacity(glow), cool.opacity(glow * 0.25), .clear]),
                                      center: centre, startRadius: 0, endRadius: field))

        var lit = gc
        lit.blendMode = .plusLighter

        // The rings of the sound, the older ones larger and fainter.
        for (index, ring) in rings.enumerated() {
            let age = Double(rings.count - 1 - index)
            let scale = field * (1 + age * 0.09)
            var path = Path()
            for (i, p) in ring.enumerated() {
                let point = CGPoint(x: centre.x + p.x * scale, y: centre.y + p.y * scale)
                if i == 0 { path.move(to: point) } else { path.addLine(to: point) }
            }
            path.closeSubpath()
            let opacity = (0.55 - age * 0.075) * (0.4 + level)
            lit.stroke(path, with: .color((index % 2 == 0 ? colour : cool).opacity(max(0, opacity))),
                       lineWidth: age == 0 ? 1.6 : 1)
        }

        // The particles, each with a short tail along its path.
        for p in particles where p.life > 0 {
            let fade = min(1, p.life / p.span * 1.4) * min(1, (p.span - p.life) * 4)
            let r = field * p.radius
            let x = centre.x + r * sin(p.angle), y = centre.y - r * cos(p.angle)
            let back = field * max(0, p.radius - p.speed * 0.25)
            let tail = CGPoint(x: centre.x + back * sin(p.angle - p.swirl * 0.1), y: centre.y - back * cos(p.angle - p.swirl * 0.1))
            let tint: Color = p.hue == 0 ? colour : p.hue == 1 ? cool : .white
            var line = Path()
            line.move(to: tail)
            line.addLine(to: CGPoint(x: x, y: y))
            lit.stroke(line, with: .color(tint.opacity(0.35 * fade)), lineWidth: 1)
            let dot = 1.4 * p.size * (side / 420)
            lit.fill(Path(ellipseIn: CGRect(x: x - dot, y: y - dot, width: 2 * dot, height: 2 * dot)), with: .color(tint.opacity(0.9 * fade)))
        }

        // The core: it swells with the level, and with the breath.
        let breath = breathing == true ? 0.12 : breathing == false ? -0.05 : 0
        let core = field * (0.10 + 0.08 * level + breath * 0.5)
        lit.fill(Path(ellipseIn: CGRect(x: centre.x - core * 2.2, y: centre.y - core * 2.2, width: core * 4.4, height: core * 4.4)),
                 with: .radialGradient(Gradient(colors: [colour.opacity(0.35), .clear]), center: centre, startRadius: 0, endRadius: core * 2.2))
        lit.fill(Path(ellipseIn: CGRect(x: centre.x - core * 0.35, y: centre.y - core * 0.35, width: core * 0.7, height: core * 0.7)),
                 with: .color(.white.opacity(0.6 + 0.4 * level)))
    }
}
