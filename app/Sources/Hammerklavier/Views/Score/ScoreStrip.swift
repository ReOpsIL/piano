import CoreText
import Notation
import SwiftUI

/// The take opened, as a score above the keys: one long grand staff that moves along as it plays,
/// with the chords named above it. The clefs and key stay at the left as the music goes by.
///
/// Stopped, it can be scrolled with a trackpad or dragged. A file with no beat to write it on
/// says so instead. At its right are the controls for practising a section of the take.
struct ScoreStrip: View {
    @Environment(EngineController.self) private var controller

    /// Points to a staff space.
    static let space: CGFloat = 5.2

    @State private var offset: CGFloat = 0
    @State private var dragStart: CGFloat?

    var body: some View {
        let score = controller.score
        HStack(spacing: 0) {
            Group {
                switch score.state {
                case .noTake:
                    message("Open a MIDI file from the takes menu (…) to see it as a score, with its chords.")
                case .unreadable(let text):
                    message(text)
                case .ready(let music, let layout):
                    staff(music, layout)
                }
            }
            .frame(maxWidth: .infinity)
            // Practising a passage of the take, whether or not it can be written out.
            if controller.take.loadedLength > 0 {
                Rectangle().fill(Palette.hairline).frame(width: 1).padding(.vertical, 8)
                SectionControls()
                    .padding(.horizontal, 12)
            }
        }
        .frame(maxWidth: .infinity)
        .frame(height: max(Self.height(for: score.state), controller.take.loadedLength > 0 ? 60 : 0))
        .background(RoundedRectangle(cornerRadius: 8, style: .continuous).fill(Palette.well.opacity(0.6)))
        .clipShape(RoundedRectangle(cornerRadius: 8, style: .continuous))
        .onChange(of: score.name) { offset = 0 }
    }

    static func height(for state: ScoreModel.State) -> CGFloat {
        if case .ready(_, let layout) = state { return min(CGFloat(layout.height) * space, 170) }
        return 44
    }

    private func message(_ text: String) -> some View {
        Label(text, systemImage: "music.note.list")
            .font(.system(size: 12))
            .foregroundStyle(Palette.textTertiary)
            .lineLimit(2)
            .padding(.horizontal, 16)
            .frame(maxWidth: .infinity, maxHeight: .infinity)
    }

    private func staff(_ score: Score, _ layout: ScoreLayout) -> some View {
        let playing = controller.take.isPlaying
        return GeometryReader { geometry in
            TimelineView(.animation(minimumInterval: 1.0 / 60.0, paused: !playing)) { _ in
                let seconds = controller.currentEngine?.playerStatus().position_seconds ?? controller.take.seconds
                let cursor = CGFloat(layout.x(atUnits: score.units(atSeconds: seconds))) * Self.space
                let shown = playing ? max(0, cursor - geometry.size.width * 0.3) : offset
                Canvas { gc, size in
                    ScoreDrawing(layout: layout, space: Self.space).draw(in: &gc, size: size, offset: shown,
                                                                         cursor: seconds > 0 || playing ? cursor : nil,
                                                                         section: section(score, layout))
                }
                .onChange(of: playing) { _, isPlaying in
                    // Stopped: stay where it got to.
                    if !isPlaying { offset = shown }
                }
            }
            .contentShape(Rectangle())
            .gesture(DragGesture(minimumDistance: 2)
                .onChanged { value in
                    guard !playing else { return }
                    if dragStart == nil { dragStart = offset }
                    offset = clamp((dragStart ?? 0) - value.translation.width, layout, geometry.size.width)
                }
                .onEnded { _ in dragStart = nil })
            .onHover { inside in
                // Scrolling over the score moves through it, while it is stopped.
                if inside {
                    ScrollWheelMonitor.shared.activate("score") { delta, precise in
                        guard !controller.take.isPlaying else { return }
                        offset = clamp(offset - delta * (precise ? 1 : 24), layout, geometry.size.width)
                    }
                } else {
                    ScrollWheelMonitor.shared.deactivate("score")
                }
            }
        }
        .accessibilityElement()
        .accessibilityLabel("Score")
        .accessibilityValue(score.chords.prefix(8).map(\.name).joined(separator: ", "))
    }

    private func clamp(_ value: CGFloat, _ layout: ScoreLayout, _ width: CGFloat) -> CGFloat {
        min(max(value, 0), max(CGFloat(layout.width) * Self.space - width * 0.5, 0))
    }

    /// The practice section, as x in points of the score, when one is marked or looping.
    private func section(_ score: Score, _ layout: ScoreLayout) -> ScoreDrawing.Section? {
        let practice = controller.practice
        guard practice.loopOn || practice.hasSection, practice.loopEnd > practice.loopStart else { return nil }
        let a = CGFloat(layout.x(atUnits: score.units(atSeconds: practice.loopStart))) * Self.space
        let b = CGFloat(layout.x(atUnits: score.units(atSeconds: practice.loopEnd))) * Self.space
        return ScoreDrawing.Section(range: a...max(a, b), isLooping: practice.loopOn)
    }
}

/// Draws a laid-out score into a canvas, scrolled by `offset` points.
@MainActor
private struct ScoreDrawing {
    let layout: ScoreLayout
    let space: CGFloat

    /// The practice section: its markers always, shaded while it loops.
    struct Section {
        let range: ClosedRange<CGFloat>
        let isLooping: Bool
    }

    func draw(in gc: inout GraphicsContext, size: CGSize, offset: CGFloat, cursor: CGFloat?, section: Section?) {
        let ink = GraphicsContext.Shading.color(Palette.textPrimary.opacity(0.92))
        let faint = GraphicsContext.Shading.color(Palette.textSecondary.opacity(0.55))
        let header = CGFloat(layout.headerWidth) * space
        let visible = (offset - 20)...(offset + size.width + 20)
        let verticalShift = max(0, (size.height - CGFloat(layout.height) * space) / 2)

        gc.translateBy(x: 0, y: verticalShift)
        var music = gc
        music.translateBy(x: -offset, y: 0)

        if let section {
            let loop = section.range
            let rect = CGRect(x: loop.lowerBound, y: CGFloat(layout.staffTops[0]) * space - 8,
                              width: loop.upperBound - loop.lowerBound,
                              height: CGFloat(layout.staffTops[1] - layout.staffTops[0] + 4) * space + 16)
            if section.isLooping { music.fill(Path(rect), with: .color(Palette.led.opacity(0.08))) }
            // A marker at each end, its flag pointing into the section.
            let color = section.isLooping ? Palette.led : Palette.textTertiary
            for (x, inward) in [(loop.lowerBound, CGFloat(1)), (loop.upperBound, CGFloat(-1))] {
                music.fill(Path(CGRect(x: x - 0.75, y: rect.minY, width: 1.5, height: rect.height)),
                           with: .color(color.opacity(0.8)))
                var flag = Path()
                flag.move(to: CGPoint(x: x, y: rect.minY))
                flag.addLine(to: CGPoint(x: x + 7 * inward, y: rect.minY + 4))
                flag.addLine(to: CGPoint(x: x, y: rect.minY + 8))
                flag.closeSubpath()
                music.fill(flag, with: .color(color))
            }
        }
        for line in layout.lines {
            let x1 = CGFloat(line.x1) * space, x2 = CGFloat(line.x2) * space
            guard max(x1, x2) >= visible.lowerBound, min(x1, x2) <= visible.upperBound else { continue }
            let isStaffLine = line.y1 == line.y2 && x2 - x1 > 200
            stroke(line, in: &music, with: isStaffLine ? faint : ink)
        }
        for beam in layout.beams where visibleX(beam.x1, beam.x2, visible) {
            var path = Path()
            path.move(to: point(beam.x1, beam.y1))
            path.addLine(to: point(beam.x2, beam.y2))
            path.addLine(to: point(beam.x2, beam.y2 + beam.thickness))
            path.addLine(to: point(beam.x1, beam.y1 + beam.thickness))
            path.closeSubpath()
            music.fill(path, with: ink)
        }
        for tie in layout.ties where visibleX(tie.x1, tie.x2, visible) {
            let bend = (tie.up ? -1.0 : 1.0) * min(0.4 + (tie.x2 - tie.x1) * 0.04, 1.2)
            let mid = (tie.x1 + tie.x2) / 2
            var path = Path()
            path.move(to: point(tie.x1, tie.y))
            path.addQuadCurve(to: point(tie.x2, tie.y), control: point(mid, tie.y + bend * 1.6))
            path.addQuadCurve(to: point(tie.x1, tie.y), control: point(mid, tie.y + bend * 1.25))
            path.closeSubpath()
            music.fill(path, with: ink)
        }
        for glyph in layout.glyphs where visibleX(glyph.x, glyph.x + 3, visible) {
            fill(glyph, in: &music, with: ink)
        }
        for label in layout.labels where visibleX(label.x, label.x + 6, visible) {
            music.draw(Text(label.text).font(.system(size: 12, weight: .semibold)).foregroundStyle(Palette.accentHot),
                       at: point(label.x, label.y), anchor: .leading)
        }
        if let cursor {
            music.fill(Path(CGRect(x: cursor - 1, y: CGFloat(layout.staffTops[0]) * space - 10, width: 2,
                                   height: CGFloat(layout.staffTops[1] - layout.staffTops[0] + 4) * space + 20)),
                       with: .color(Palette.accent.opacity(0.75)))
        }

        // The clefs and key stay at the left, over the music going by.
        if offset > 1 {
            // Solid behind the clefs, fading out over the music just past them.
            let fade: CGFloat = 14
            gc.fill(Path(CGRect(x: 0, y: -verticalShift, width: header + fade, height: size.height)),
                    with: .linearGradient(Gradient(stops: [.init(color: Palette.well, location: 0),
                                                           .init(color: Palette.well, location: header / (header + fade)),
                                                           .init(color: Palette.well.opacity(0), location: 1)]),
                                          startPoint: .zero, endPoint: CGPoint(x: header + fade, y: 0)))
            for line in layout.lines where line.y1 == line.y2 && line.x2 - line.x1 > 40 {
                var short = line
                short.x1 = 0
                short.x2 = layout.headerWidth
                stroke(short, in: &gc, with: faint)
            }
        }
        for line in layout.headerLines { stroke(line, in: &gc, with: ink) }
        for glyph in layout.header { fill(glyph, in: &gc, with: ink) }
    }

    private func visibleX(_ a: Double, _ b: Double, _ range: ClosedRange<CGFloat>) -> Bool {
        CGFloat(max(a, b)) * space >= range.lowerBound && CGFloat(min(a, b)) * space <= range.upperBound
    }

    private func point(_ x: Double, _ y: Double) -> CGPoint { CGPoint(x: CGFloat(x) * space, y: CGFloat(y) * space) }

    private func stroke(_ line: ScoreLayout.Line, in gc: inout GraphicsContext, with shading: GraphicsContext.Shading) {
        var path = Path()
        path.move(to: point(line.x1, line.y1))
        path.addLine(to: point(line.x2, line.y2))
        gc.stroke(path, with: shading, lineWidth: max(CGFloat(line.thickness) * space, 0.7))
    }

    private func fill(_ glyph: ScoreLayout.PlacedGlyph, in gc: inout GraphicsContext, with shading: GraphicsContext.Shading) {
        guard let path = MusicFont.shared.path(for: glyph.code) else { return }
        // The font's em is four staff spaces, and its y grows upward.
        let transform = CGAffineTransform(translationX: CGFloat(glyph.x) * space, y: CGFloat(glyph.y) * space)
            .scaledBy(x: space, y: -space)
        gc.fill(Path(path).applying(transform), with: shading)
    }
}

/// Bravura, the SMuFL music font (SIL Open Font License), from the app's resources, as glyph
/// outlines one staff space to a unit.
@MainActor
final class MusicFont {
    static let shared = MusicFont()

    private let font: CTFont?
    private var paths: [UInt32: CGPath] = [:]

    private init() {
        // Found by hand, as the demos are: `Bundle.module` only looks where the app was built.
        let bundleName = "Hammerklavier_Hammerklavier.bundle"
        let roots = [Bundle.main.resourceURL, Bundle.main.bundleURL, Bundle.main.executableURL?.deletingLastPathComponent()]
        let url = roots.compactMap { $0 }
            .map { $0.appendingPathComponent(bundleName).appendingPathComponent("Fonts/Bravura.otf") }
            .first { FileManager.default.fileExists(atPath: $0.path) }
        guard let url,
              let descriptors = CTFontManagerCreateFontDescriptorsFromURL(url as CFURL) as? [CTFontDescriptor],
              let descriptor = descriptors.first else {
            font = nil
            return
        }
        // An em of four units: one unit a staff space.
        font = CTFontCreateWithFontDescriptor(descriptor, 4, nil)
    }

    func path(for code: UInt32) -> CGPath? {
        if let cached = paths[code] { return cached }
        guard let font, let scalar = Unicode.Scalar(code) else { return nil }
        var characters = Array(String(Character(scalar)).utf16)
        var glyphs = [CGGlyph](repeating: 0, count: characters.count)
        guard CTFontGetGlyphsForCharacters(font, &characters, &glyphs, characters.count),
              let path = CTFontCreatePathForGlyph(font, glyphs[0], nil) else { return nil }
        paths[code] = path
        return path
    }
}
