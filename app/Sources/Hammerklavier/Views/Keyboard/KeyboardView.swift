import SwiftUI

/// The full-width 88-key keyboard.
///
/// Drawing: a felt key slip on top (where sounding keys cast an amber glow,
/// and the computer-keyboard range is marked), then white keys, then black
/// keys with a soft drop shadow — all in one Canvas.
///
/// Mouse playing: press plays the key under the pointer with a velocity taken
/// from *where* on the key you click (towards the front edge = louder, as
/// striking a real key nearer its end gives more leverage); dragging across
/// keys plays a glissando; releasing stops the note.
struct KeyboardView: View {
    @Environment(EngineController.self) private var controller

    /// Height of the felt key slip above the keys.
    private static let slipHeight: CGFloat = 12

    var body: some View {
        GeometryReader { proxy in
            let keysRect = CGRect(x: 0, y: Self.slipHeight, width: proxy.size.width,
                                  height: proxy.size.height - Self.slipHeight)
            let layout = KeyLayout(in: keysRect)
            Canvas { context, size in
                draw(layout: layout, size: size, in: &context)
            }
            .gesture(playGesture(layout: layout))
            .blocksWindowDrag()
        }
        .clipShape(UnevenRoundedRectangle(bottomLeadingRadius: 6, bottomTrailingRadius: 6, style: .continuous))
        .shadow(color: Palette.shadow(0.6), radius: 12, y: 6)
        .accessibilityLabel("Piano keyboard")
    }

    // MARK: Drawing

    private func draw(layout: KeyLayout, size: CGSize, in context: inout GraphicsContext) {
        let levels = controller.keyboard.levels
        let held = controller.keyboard.held
        let mouseNote = controller.mouseNote
        let band = controller.band
        // The chord and the scale each have their own switch, so either can show alone. A dream
        // shows its own, with the same switches.
        let dream = controller.dream
        let dreaming = dream.isPlaying && dream.chordNotes != 0
        let playing = dreaming || (band.isPlaying && band.chordNotes != 0)
        // With the band stopped, a chord clicked on in the chart shows as it would in playing.
        let shown = !band.isPlaying && !dream.isPlaying ? band.shownChord.map { band.chartChords[$0] } : nil
        var chord = playing && band.chordOnKeys ? (dreaming ? dream.chordNotes : band.chordNotes) : 0
        var root = playing && band.chordOnKeys ? (dreaming ? dream.chordRoot : band.chordRoot) : -1
        var scale = playing && band.scaleOnKeys ? (dreaming ? dream.scaleNotes : band.scaleNotes) : 0
        if let shown {
            chord = shown.chordNotes
            root = shown.root
            scale = band.scaleOnKeys ? shown.scaleNotes : 0
        }
        let showsMarks = chord != 0 || scale != 0
        let range = band.markRange.notes
        // A comping lesson shows the very keys of the next chord instead, and nothing else.
        let target: Set<Int> = band.isPlaying && band.lesson.isOn ? Set(band.lesson.target)
            : band.lesson.isOn ? Set(shown?.voicing ?? []) : []
        func mark(_ note: Int) -> KeyMark {
            if !target.isEmpty { return target.contains(note) ? .target : .none }
            return showsMarks && range.contains(note) ? KeyMark.of(note, chord: chord, root: root, scale: scale) : .none
        }

        func state(_ note: Int) -> (pressed: Bool, level: Float) {
            let index = note - KeyLayout.firstNote
            guard levels.indices.contains(index), held.indices.contains(index) else { return (false, 0) }
            return (held[index] || note == mouseNote, levels[index])
        }

        drawKeySlip(layout: layout, width: size.width, levels: levels, in: &context)

        for key in layout.whiteKeys {
            let s = state(key.note)
            KeyRenderer.drawWhite(key.rect, pressed: s.pressed, level: s.level, mark: mark(key.note), in: &context)
        }

        context.drawLayer { layer in
            layer.addFilter(.shadow(color: .black.opacity(0.55), radius: 2.5, x: 1, y: 2))
            for key in layout.blackKeys {
                let s = state(key.note)
                KeyRenderer.drawBlack(key.rect, pressed: s.pressed, level: s.level, mark: mark(key.note), in: &layer)
            }
        }
    }

    /// The felt strip behind the keys: deep red felt, amber glows above
    /// sounding keys, and a thin marker under the computer-keyboard range.
    private func drawKeySlip(layout: KeyLayout, width: CGFloat, levels: [Float], in context: inout GraphicsContext) {
        let slip = CGRect(x: 0, y: 0, width: width, height: Self.slipHeight)
        context.fill(Path(slip), with: .linearGradient(
            Gradient(colors: [Palette.felt.opacity(0.7), Palette.felt]),
            startPoint: .zero, endPoint: CGPoint(x: 0, y: slip.maxY)))

        // Computer keyboard range marker.
        let base = controller.computerKeyboard.baseNote
        if let start = layout.centerX(of: max(base, KeyLayout.firstNote)),
           let end = layout.centerX(of: min(base + 16, KeyLayout.lastNote)) {
            let marker = CGRect(x: start - layout.whiteWidth * 0.4, y: slip.maxY - 3,
                                width: end - start + layout.whiteWidth * 0.8, height: 1.5)
            context.fill(Path(roundedRect: marker, cornerSize: CGSize(width: 1, height: 1)),
                         with: .color(Palette.accent.opacity(0.35)))
        }

        // Glows of sounding keys.
        context.drawLayer { layer in
            layer.addFilter(.blur(radius: 4))
            for (index, level) in levels.enumerated() where level > 0.01 {
                guard let x = layout.centerX(of: KeyLayout.firstNote + index) else { continue }
                let radius = layout.whiteWidth * (0.5 + CGFloat(level) * 0.6)
                let blob = CGRect(x: x - radius, y: slip.midY - 3, width: radius * 2, height: 6)
                layer.fill(Path(ellipseIn: blob), with: .color(Palette.accentHot.opacity(Double(level))))
            }
        }

        // Hairline where the slip meets the keys.
        context.fill(Path(CGRect(x: 0, y: slip.maxY - 0.5, width: width, height: 0.5)),
                     with: .color(.black.opacity(0.8)))
    }

    // MARK: Playing

    private func playGesture(layout: KeyLayout) -> some Gesture {
        DragGesture(minimumDistance: 0, coordinateSpace: .local)
            .onChanged { gesture in
                guard let hit = layout.hit(gesture.location) else {
                    if let note = controller.mouseNote { controller.noteOff(note) }
                    return
                }
                guard hit.note != controller.mouseNote else { return }
                if let note = controller.mouseNote { controller.noteOff(note) }
                controller.noteOn(hit.note, velocity: Self.velocity(forDepth: hit.depth))
            }
            .onEnded { _ in
                if let note = controller.mouseNote { controller.noteOff(note) }
            }
    }

    /// Maps the click depth along the key (0 = back, 1 = front edge) to a
    /// velocity. Slightly convex so the useful mid range gets more travel.
    static func velocity(forDepth depth: CGFloat) -> Float {
        let d = Float(depth.clamped(to: 0...1))
        return 0.12 + 0.88 * powf(d, 0.8)
    }
}
