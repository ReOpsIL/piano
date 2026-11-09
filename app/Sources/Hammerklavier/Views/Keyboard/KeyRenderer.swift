import SwiftUI

/// Draws individual keys into a `GraphicsContext`.
///
/// Keys are drawn with immediate-mode Canvas calls rather than 88 SwiftUI
/// views: the whole keyboard redraws whenever any key's glow changes (up to
/// 60 Hz while notes ring), and one Canvas pass is far cheaper than diffing
/// and compositing 88 view subtrees.
///
/// Depth cues: an unpressed key shows a front "lip" (the vertical front face
/// seen from slightly above); a pressed key drops, so its lip shrinks and the
/// key slip casts a shadow onto its back end.
/// How a key belongs to the band's chord: drawn as cool light on the front of the key, so it reads
/// apart from the amber glow of a sounding key.
enum KeyMark {
    /// `target` is a key of the next chord in a comping lesson: this key, not its pitch class.
    case none, scale, tone, root, target

    /// The mark for `note`, from the band's chord and scale (a bit per pitch class from C).
    static func of(_ note: Int, chord: UInt32, root: Int, scale: UInt32) -> KeyMark {
        let pitchClass = ((note % 12) + 12) % 12
        if pitchClass == root { return .root }
        if chord >> pitchClass & 1 == 1 { return .tone }
        if scale >> pitchClass & 1 == 1 { return .scale }
        return .none
    }
}

enum KeyRenderer {
    /// Light on the front half of a key in the band's chord, and a small dot on one in its scale.
    private static func drawMark(_ mark: KeyMark, on body: CGRect, frontInset: CGFloat, black: Bool,
                                 in context: inout GraphicsContext) {
        switch mark {
        case .none:
            return
        case .scale:
            let size = min(body.width * 0.32, 6)
            let dot = CGRect(x: body.midX - size / 2, y: body.maxY - frontInset - size - 6, width: size, height: size)
            context.fill(Path(ellipseIn: dot), with: .color(Palette.scaleTone.opacity(black ? 0.8 : 0.7)))
        case .tone, .root, .target:
            let color = mark == .root ? Palette.chordRoot : mark == .target ? Palette.led : Palette.chordTone
            let strength: Double = mark == .tone ? 0.72 : 0.9
            let lit = CGRect(x: body.minX, y: body.minY + body.height * 0.45, width: body.width,
                             height: body.height * 0.55 - frontInset)
            context.fill(Path(roundedRect: lit, cornerSize: CGSize(width: 2.5, height: 2.5), style: .continuous),
                         with: .linearGradient(
                            Gradient(colors: [color.opacity(0), color.opacity(strength)]),
                            startPoint: CGPoint(x: lit.midX, y: lit.minY),
                            endPoint: CGPoint(x: lit.midX, y: lit.maxY)))
            if mark == .root {
                let size = min(body.width * 0.4, 8)
                let dot = CGRect(x: body.midX - size / 2, y: body.maxY - frontInset - size - 5, width: size, height: size)
                context.fill(Path(ellipseIn: dot), with: .color(.white.opacity(0.9)))
            }
        }
    }

    /// White key. `level` (0...1) is the engine's vibration level, drawn as
    /// amber light spreading down from the back of the key.
    static func drawWhite(_ rect: CGRect, pressed: Bool, level: Float, mark: KeyMark = .none,
                          in context: inout GraphicsContext) {
        let body = rect.insetBy(dx: 0.6, dy: 0)
        let shape = Path(roundedRect: body, cornerSize: CGSize(width: 3.5, height: 3.5), style: .continuous)
        let lipHeight: CGFloat = pressed ? 2 : 6

        context.fill(shape, with: .linearGradient(
            Gradient(colors: pressed
                     ? [Palette.ivoryPressedTop, Palette.ivoryBottom.opacity(0.95)]
                     : [Palette.ivoryTop, Palette.ivoryBottom]),
            startPoint: CGPoint(x: body.midX, y: body.minY),
            endPoint: CGPoint(x: body.midX, y: body.maxY)))

        // Front lip.
        let lip = CGRect(x: body.minX, y: body.maxY - lipHeight, width: body.width, height: lipHeight)
        context.fill(Path(roundedRect: lip, cornerSize: CGSize(width: 3, height: 3), style: .continuous),
                     with: .linearGradient(Gradient(colors: [Palette.ivoryLip, Palette.ivoryLip.opacity(0.7)]),
                                           startPoint: CGPoint(x: lip.midX, y: lip.minY),
                                           endPoint: CGPoint(x: lip.midX, y: lip.maxY)))

        // Shadow from the key slip onto a depressed key.
        if pressed {
            let shadow = CGRect(x: body.minX, y: body.minY, width: body.width, height: 18)
            context.fill(Path(shadow), with: .linearGradient(
                Gradient(colors: [.black.opacity(0.35), .clear]),
                startPoint: CGPoint(x: shadow.midX, y: shadow.minY),
                endPoint: CGPoint(x: shadow.midX, y: shadow.maxY)))
        }

        if level > 0.005 {
            // The deep amber: the light one barely shows on ivory.
            let glow = CGFloat(level)
            context.fill(shape, with: .linearGradient(
                Gradient(stops: [
                    .init(color: Palette.accentDeep.opacity(0.95 * glow), location: 0),
                    .init(color: Palette.accentDeep.opacity(0.6 * glow), location: 0.5),
                    .init(color: Palette.accentDeep.opacity(0), location: 0.95),
                ]),
                startPoint: CGPoint(x: body.midX, y: body.minY),
                endPoint: CGPoint(x: body.midX, y: body.maxY)))
        }

        drawMark(mark, on: body, frontInset: lipHeight, black: false, in: &context)

        // Hairline separating neighbours.
        context.stroke(shape, with: .color(.black.opacity(0.28)), lineWidth: 0.6)
    }

    /// Black key: glossy ebony with a lighter front bevel and a specular streak.
    static func drawBlack(_ rect: CGRect, pressed: Bool, level: Float, mark: KeyMark = .none,
                          in context: inout GraphicsContext) {
        let shape = Path(roundedRect: rect, cornerSize: CGSize(width: 2.5, height: 2.5), style: .continuous)
        context.fill(shape, with: .linearGradient(
            Gradient(colors: [Palette.ebonyTop, Palette.ebonyBottom]),
            startPoint: CGPoint(x: rect.midX, y: rect.minY),
            endPoint: CGPoint(x: rect.midX, y: rect.maxY)))

        // Top face, shorter than the key so the front bevel shows below it.
        let bevel: CGFloat = pressed ? 3 : 9
        let face = CGRect(x: rect.minX + 1.6, y: rect.minY, width: rect.width - 3.2,
                          height: rect.height - bevel)
        let faceShape = Path(roundedRect: face, cornerSize: CGSize(width: 2, height: 2), style: .continuous)
        context.fill(faceShape, with: .linearGradient(
            Gradient(colors: [Color(white: pressed ? 0.06 : 0.09), Color(white: pressed ? 0.12 : 0.17)]),
            startPoint: CGPoint(x: face.midX, y: face.minY),
            endPoint: CGPoint(x: face.midX, y: face.maxY)))

        if level > 0.005 {
            let glow = CGFloat(level)
            context.fill(faceShape, with: .linearGradient(
                Gradient(stops: [
                    .init(color: Palette.accent.opacity(0.9 * glow), location: 0),
                    .init(color: Palette.accentDeep.opacity(0.4 * glow), location: 0.6),
                    .init(color: .clear, location: 1),
                ]),
                startPoint: CGPoint(x: face.midX, y: face.minY),
                endPoint: CGPoint(x: face.midX, y: face.maxY)))
        }

        drawMark(mark, on: face, frontInset: 0, black: true, in: &context)

        // Specular streak along the left side of the face (the "gloss").
        let streak = CGRect(x: face.minX + face.width * 0.18, y: face.minY + 4,
                            width: max(1, face.width * 0.14), height: face.height - 10)
        context.fill(Path(roundedRect: streak, cornerSize: CGSize(width: 1, height: 1)),
                     with: .linearGradient(Gradient(colors: [.white.opacity(0.02), .white.opacity(0.16)]),
                                           startPoint: CGPoint(x: streak.midX, y: streak.minY),
                                           endPoint: CGPoint(x: streak.midX, y: streak.maxY)))
    }
}
