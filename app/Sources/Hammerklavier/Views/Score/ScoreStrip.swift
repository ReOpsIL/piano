import CoreText
import Notation
import SwiftUI

/// The take opened, as a score above the keys: one long grand staff that moves along as it plays,
/// with the chords named above it. The clefs and key stay at the left as the music goes by.
///
/// Above it, the controls for practising a passage: a click in the score puts a caret on the
/// nearest beat, Start and End mark it (or the place playing has reached), the loop goes round
/// what is marked, and the speed slows the playing, and the score with it, to a half or a quarter.
///
/// Stopped, it can be scrolled with a trackpad or dragged. A file with no beat to write it on
/// says so instead.
///
/// For a reader with low vision it can be drawn up to three times as large, and in high contrast
/// (the Aa menu, or ⌘= and ⌘−). It grows taller to fit, taking room from the page above; where the
/// window is too short for the size chosen it draws as large as fits.
struct ScoreStrip: View {
    @Environment(EngineController.self) private var controller

    /// Points to a staff space, at normal size.
    static let normalSpace: CGFloat = 5.2
    static let controlsHeight: CGFloat = 24

    /// How far it is scrolled, in staff spaces, so it stays on the same bar when the size changes.
    @State private var offset: CGFloat = 0
    @State private var dragStart: CGFloat?
    /// Where a click put the caret, in units of the score.
    @State private var caret: Double?

    var body: some View {
        let score = controller.score
        Group {
            switch score.state {
            case .noTake:
                message("Open a MIDI file from the takes menu (…) to see it as a score, with its chords.")
            case .unreadable(let text):
                message(text)
            case .ready(let music, let layout):
                VStack(spacing: 0) {
                    controls(music)
                        .frame(height: Self.controlsHeight)
                    staff(music, layout)
                }
            }
        }
        .frame(maxWidth: .infinity)
        .frame(minHeight: Self.height(for: score.state, scale: 1),
               idealHeight: Self.height(for: score.state, scale: score.scale),
               maxHeight: Self.height(for: score.state, scale: score.scale))
        .background(RoundedRectangle(cornerRadius: 8, style: .continuous)
            .fill(score.isHighContrast ? Color.black : Palette.well.opacity(0.6)))
        .clipShape(RoundedRectangle(cornerRadius: 8, style: .continuous))
        .onChange(of: score.name) {
            offset = 0
            caret = nil
        }
    }

    /// The strip's height with the score drawn `scale` times its normal size.
    static func height(for state: ScoreModel.State, scale: Double) -> CGFloat {
        if case .ready(_, let layout) = state { return CGFloat(layout.height) * normalSpace * CGFloat(scale) + controlsHeight }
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

    // MARK: Controls

    private func controls(_ score: Score) -> some View {
        let practice = controller.practice
        let marked = hasSection
        return HStack(spacing: 10) {
            Text(controller.score.name ?? "")
                .font(.system(size: 11, weight: .semibold))
                .foregroundStyle(Palette.textSecondary)
                .lineLimit(1)
            Text("\(Int(score.tempos[0].bpm.rounded())) BPM · \(score.numerator)/\(score.denominator)")
                .font(Typography.caption)
                .foregroundStyle(Palette.textTertiary)
                .fixedSize()
            Spacer(minLength: 8)
            if marked || caret != nil {
                Text(marked ? sectionText(score) : "Mark the caret as the start or end")
                    .font(Typography.caption)
                    .foregroundStyle(Palette.textTertiary)
                    .lineLimit(1)
            }
            pill("START", symbol: "arrow.right.to.line", lit: marked && practice.loopStart > 0.01) { mark(start: true, score) }
                .help("Mark the start of the passage: where the caret is, or where playing has got to.")
            pill("END", symbol: "arrow.left.to.line", lit: marked && practice.loopEnd < controller.take.loadedLength - 0.01) {
                mark(start: false, score)
            }
            .help("Mark the end of the passage: where the caret is, or where playing has got to.")
            pill("LOOP", symbol: "repeat", lit: practice.loopOn) { practice.setLoop(!practice.loopOn) }
                .help(practice.loopOn ? "Stop going round the passage." : "Go round the marked passage, from its start.")
            if marked {
                Button { clearSection() } label: {
                    Image(systemName: "xmark")
                        .font(.system(size: 9, weight: .bold))
                        .foregroundStyle(Palette.textTertiary)
                        .frame(width: 16, height: 18)
                        .contentShape(Rectangle())
                }
                .help("Clear the marks: the whole take again.")
            }
            speedSwitch(practice)
            sizeMenu
        }
        .buttonStyle(.plain)
        .focusEffectDisabled()
        .padding(.horizontal, 10)
        .padding(.top, 4)
    }

    private func pill(_ title: String, symbol: String, lit: Bool, action: @escaping () -> Void) -> some View {
        Button(action: action) {
            HStack(spacing: 4) {
                Image(systemName: symbol).font(.system(size: 9, weight: .bold))
                Text(title).font(Typography.groupLabel).tracking(0.8).fixedSize()
            }
            .foregroundStyle(lit ? Palette.led : Palette.textSecondary)
            .padding(.horizontal, 8)
            .frame(height: 18)
            .background(Capsule().fill(lit ? Palette.led.opacity(0.12) : Color.white.opacity(0.04)))
            .overlay(Capsule().strokeBorder(lit ? Palette.led.opacity(0.4) : Palette.hairline, lineWidth: 1))
            .contentShape(Capsule())
        }
        .accessibilityLabel(title.capitalized)
        .accessibilityAddTraits(lit ? .isSelected : [])
    }

    private static let speeds: [(Float, String)] = [(0.25, "×0.25"), (0.5, "×0.5"), (1, "×1")]

    private func speedSwitch(_ practice: PracticeModel) -> some View {
        HStack(spacing: 0) {
            ForEach(Self.speeds, id: \.0) { speed, title in
                let selected = abs(practice.saved.speed - speed) < 0.001
                Button { practice.setSpeed(speed) } label: {
                    Text(title)
                        .font(Typography.caption)
                        .foregroundStyle(selected ? Palette.led : Palette.textSecondary)
                        .padding(.horizontal, 7)
                        .frame(height: 18)
                        .background(selected ? Palette.led.opacity(0.12) : .clear)
                        .contentShape(Rectangle())
                }
                .accessibilityLabel("Speed \(title)")
                .accessibilityAddTraits(selected ? .isSelected : [])
            }
        }
        .background(Capsule().fill(Color.white.opacity(0.04)))
        .overlay(Capsule().strokeBorder(Palette.hairline, lineWidth: 1))
        .clipShape(Capsule())
        .help("Playing speed. The notes keep their pitch, and the score slows with them.")
    }

    /// Large print: the size the score is drawn at, and high contrast.
    private var sizeMenu: some View {
        let score = controller.score
        let enlarged = score.scale > 1 || score.isHighContrast
        return Menu {
            ForEach(ScoreModel.scales, id: \.self) { scale in
                Toggle(ScoreModel.title(of: scale), isOn: Binding(get: { score.scale == scale },
                                                                  set: { _ in score.setScale(scale) }))
            }
            Divider()
            Toggle("High Contrast", isOn: Binding(get: { score.isHighContrast }, set: { _ in score.toggleHighContrast() }))
        } label: {
            Image(systemName: "textformat.size")
                .font(.system(size: 11, weight: .semibold))
                .foregroundStyle(enlarged ? Palette.led : Palette.textSecondary)
                .frame(width: 24, height: 18)
                .contentShape(Rectangle())
        }
        .menuStyle(.button)
        .buttonStyle(.plain)
        .menuIndicator(.hidden)
        .fixedSize()
        .help("Large print: draw the score larger, up to three times, or in high contrast (⌘= and ⌘−).")
        .accessibilityLabel("Score size")
        .accessibilityValue(ScoreModel.title(of: score.scale) + (score.isHighContrast ? ", high contrast" : ""))
    }

    /// True when the passage is less than the whole take.
    private var hasSection: Bool {
        let practice = controller.practice
        let length = controller.take.loadedLength
        return length > 0 && (practice.loopStart > 0.01 || practice.loopEnd < length - 0.01)
    }

    private func sectionText(_ score: Score) -> String {
        let practice = controller.practice
        // A hair past, so a mark on a bar line counts as that bar.
        func bar(_ seconds: Double) -> Int { Int(score.units(atSeconds: seconds) / Double(score.barUnits) + 1e-3) + 1 }
        let last = max(bar(max(practice.loopEnd - 0.01, 0)), bar(practice.loopStart))
        return "Bars \(bar(practice.loopStart))–\(last)"
    }

    /// Marks the caret, or where playing has got to, as the start or end, on the nearest beat.
    private func mark(start: Bool, _ score: Score) {
        let practice = controller.practice
        let length = controller.take.loadedLength
        let units: Double
        if controller.take.isPlaying || caret == nil {
            let seconds = controller.currentEngine?.playerStatus().position_seconds ?? controller.take.seconds
            units = score.units(atSeconds: seconds)
        } else {
            units = caret ?? 0
        }
        let beat = Double(score.beatUnits)
        let seconds = score.seconds(atUnits: (units / beat).rounded() * beat)
        if start {
            let end = practice.loopEnd > seconds ? practice.loopEnd : length
            practice.setSection(start: seconds, end: end, length: length)
        } else {
            let begin = practice.loopStart < seconds ? practice.loopStart : 0
            practice.setSection(start: begin, end: seconds, length: length)
        }
    }

    private func clearSection() {
        let practice = controller.practice
        practice.setLoop(false)
        practice.setSection(start: 0, end: controller.take.loadedLength, length: controller.take.loadedLength)
    }

    // MARK: The staff

    private func staff(_ score: Score, _ layout: ScoreLayout) -> some View {
        let playing = controller.take.isPlaying
        let model = controller.score
        return GeometryReader { geometry in
            // The size chosen, or as large as the height given fits, never below normal.
            let space = min(Self.normalSpace * CGFloat(model.scale),
                            max(Self.normalSpace, geometry.size.height / CGFloat(layout.height)))
            TimelineView(.animation(minimumInterval: 1.0 / 60.0, paused: !playing)) { _ in
                let seconds = controller.currentEngine?.playerStatus().position_seconds ?? controller.take.seconds
                let cursor = CGFloat(layout.x(atUnits: score.units(atSeconds: seconds))) * space
                let shown = playing ? max(0, cursor - geometry.size.width * 0.3) : offset * space
                Canvas { gc, size in
                    ScoreDrawing(layout: layout, space: space, highContrast: model.isHighContrast)
                        .draw(in: &gc, size: size, offset: shown, cursor: seconds > 0 || playing ? cursor : nil,
                              marks: marks(score, layout, space: space, playing: playing))
                }
                .onChange(of: playing) { _, isPlaying in
                    // Stopped: stay where it got to.
                    if !isPlaying { offset = shown / space }
                }
            }
            .contentShape(Rectangle())
            .gesture(DragGesture(minimumDistance: 2)
                .onChanged { value in
                    guard !playing else { return }
                    if dragStart == nil { dragStart = offset }
                    offset = clamp((dragStart ?? 0) - value.translation.width / space, layout, geometry.size.width / space)
                }
                .onEnded { _ in dragStart = nil })
            .blocksWindowDrag()
            .simultaneousGesture(SpatialTapGesture().onEnded { tap in
                // A click puts the caret on the nearest beat, for Start and End.
                guard !playing else { return }
                let units = layout.units(atX: Double(tap.location.x / space + offset))
                let beat = Double(score.beatUnits)
                caret = min((units / beat).rounded() * beat, Double(score.totalUnits))
            })
            .onHover { inside in
                // Scrolling over the score moves through it, while it is stopped.
                if inside {
                    ScrollWheelMonitor.shared.activate("score") { delta, precise in
                        guard !controller.take.isPlaying else { return }
                        offset = clamp(offset - delta * (precise ? 1 : 24) / space, layout, geometry.size.width / space)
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

    /// Keeps the scroll, in staff spaces, between the start and half a window short of the end.
    private func clamp(_ value: CGFloat, _ layout: ScoreLayout, _ width: CGFloat) -> CGFloat {
        min(max(value, 0), max(CGFloat(layout.width) - width * 0.5, 0))
    }

    /// The marks, the passage between them and the caret, as x in points of the score.
    private func marks(_ score: Score, _ layout: ScoreLayout, space: CGFloat, playing: Bool) -> ScoreMarks {
        let practice = controller.practice
        let x = { (seconds: Double) in CGFloat(layout.x(atUnits: score.units(atSeconds: seconds))) * space }
        var marks = ScoreMarks()
        if hasSection {
            marks.section = x(practice.loopStart)...max(x(practice.loopStart), x(practice.loopEnd))
            marks.looping = practice.loopOn
        }
        if !playing, let caret { marks.caret = CGFloat(layout.x(atUnits: caret)) * space }
        return marks
    }
}

/// What is marked on the score, in points.
struct ScoreMarks {
    var section: ClosedRange<CGFloat>?
    var looping = false
    var caret: CGFloat?
}

/// Draws a laid-out score into a canvas, scrolled by `offset` points.
@MainActor
private struct ScoreDrawing {
    let layout: ScoreLayout
    let space: CGFloat
    /// White on black, staff lines as dark as the notes, everything heavier.
    let highContrast: Bool

    /// How much larger than normal: the marks and names drawn in points grow with the music.
    private var zoom: CGFloat { space / ScoreStrip.normalSpace }
    /// The ground behind the music, which the clefs' panel is filled with.
    private var ground: Color { highContrast ? .black : Palette.well }

    func draw(in gc: inout GraphicsContext, size: CGSize, offset: CGFloat, cursor: CGFloat?, marks: ScoreMarks) {
        let ink = GraphicsContext.Shading.color(highContrast ? .white : Palette.textPrimary.opacity(0.92))
        let faint = highContrast ? ink : GraphicsContext.Shading.color(Palette.textSecondary.opacity(0.55))
        let header = CGFloat(layout.headerWidth) * space
        let zoom = zoom
        let visible = (offset - 20)...(offset + size.width + 20)
        let verticalShift = max(0, (size.height - CGFloat(layout.height) * space) / 2)

        gc.translateBy(x: 0, y: verticalShift)
        var music = gc
        music.translateBy(x: -offset, y: 0)

        let top = CGFloat(layout.staffTops[0]) * space - 10 * zoom
        let span = CGFloat(layout.staffTops[1] - layout.staffTops[0] + 4) * space + 20 * zoom
        // The passage: shaded, more strongly while it goes round, with a mark at each end.
        if let section = marks.section {
            music.fill(Path(CGRect(x: section.lowerBound, y: top, width: section.upperBound - section.lowerBound, height: span)),
                       with: .color(Palette.led.opacity(marks.looping ? 0.12 : 0.05)))
            for (x, isStart) in [(section.lowerBound, true), (section.upperBound, false)] {
                music.fill(Path(CGRect(x: x - zoom, y: top, width: 2 * zoom, height: span)), with: .color(Palette.led.opacity(0.8)))
                var flag = Path()
                flag.move(to: CGPoint(x: x, y: top))
                flag.addLine(to: CGPoint(x: x + (isStart ? 7 : -7) * zoom, y: top + 4 * zoom))
                flag.addLine(to: CGPoint(x: x, y: top + 8 * zoom))
                flag.closeSubpath()
                music.fill(flag, with: .color(Palette.led))
            }
        }
        if let caret = marks.caret {
            music.stroke(Path { path in
                path.move(to: CGPoint(x: caret, y: top))
                path.addLine(to: CGPoint(x: caret, y: top + span))
            }, with: .color(Palette.textSecondary.opacity(0.8)), style: StrokeStyle(lineWidth: zoom, dash: [3 * zoom, 3 * zoom]))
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
            fill(path, in: &music, with: ink)
        }
        for tie in layout.ties where visibleX(tie.x1, tie.x2, visible) {
            let bend = (tie.up ? -1.0 : 1.0) * min(0.4 + (tie.x2 - tie.x1) * 0.04, 1.2)
            let mid = (tie.x1 + tie.x2) / 2
            var path = Path()
            path.move(to: point(tie.x1, tie.y))
            path.addQuadCurve(to: point(tie.x2, tie.y), control: point(mid, tie.y + bend * 1.6))
            path.addQuadCurve(to: point(tie.x1, tie.y), control: point(mid, tie.y + bend * 1.25))
            path.closeSubpath()
            fill(path, in: &music, with: ink)
        }
        for glyph in layout.glyphs where visibleX(glyph.x, glyph.x + 3, visible) {
            fill(glyph, in: &music, with: ink)
        }
        for label in layout.labels where visibleX(label.x, label.x + 6, visible) {
            music.draw(Text(label.text).font(.system(size: 12 * zoom, weight: highContrast ? .bold : .semibold))
                .foregroundStyle(Palette.accentHot),
                       at: point(label.x, label.y), anchor: .leading)
        }
        if let cursor {
            music.fill(Path(CGRect(x: cursor - zoom, y: top, width: 2 * zoom, height: span)),
                       with: .color(Palette.accent.opacity(0.75)))
        }

        // The clefs and key stay at the left, over the music going by.
        if offset > 1 {
            // Solid behind the clefs, fading out over the music just past them.
            let fade: CGFloat = 14 * zoom
            gc.fill(Path(CGRect(x: 0, y: -verticalShift, width: header + fade, height: size.height)),
                    with: .linearGradient(Gradient(stops: [.init(color: ground, location: 0),
                                                           .init(color: ground, location: header / (header + fade)),
                                                           .init(color: ground.opacity(0), location: 1)]),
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
        let width = CGFloat(line.thickness) * space
        gc.stroke(path, with: shading, lineWidth: highContrast ? max(width * 1.6, 1.4) : max(width, 0.7))
    }

    /// Fills a shape; in high contrast its outline is drawn too, which makes it heavier.
    private func fill(_ path: Path, in gc: inout GraphicsContext, with shading: GraphicsContext.Shading) {
        gc.fill(path, with: shading)
        if highContrast { gc.stroke(path, with: shading, style: StrokeStyle(lineWidth: max(0.08 * space, 0.6), lineJoin: .round)) }
    }

    private func fill(_ glyph: ScoreLayout.PlacedGlyph, in gc: inout GraphicsContext, with shading: GraphicsContext.Shading) {
        guard let path = MusicFont.shared.path(for: glyph.code) else { return }
        // The font's em is four staff spaces, and its y grows upward.
        let transform = CGAffineTransform(translationX: CGFloat(glyph.x) * space, y: CGFloat(glyph.y) * space)
            .scaledBy(x: space, y: -space)
        fill(Path(path).applying(transform), in: &gc, with: shading)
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
