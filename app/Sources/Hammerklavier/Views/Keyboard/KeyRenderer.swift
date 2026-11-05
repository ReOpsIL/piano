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
enum KeyRenderer {
    /// White key. `level` (0...1) is the engine's vibration level, drawn as
    /// amber light spreading down from the back of the key.
    static func drawWhite(_ rect: CGRect, pressed: Bool, level: Float, in context: inout GraphicsContext) {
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
            let glow = CGFloat(level)
            context.fill(shape, with: .linearGradient(
                Gradient(stops: [
                    .init(color: Palette.accent.opacity(0.85 * glow), location: 0),
                    .init(color: Palette.accent.opacity(0.35 * glow), location: 0.45),
                    .init(color: Palette.accent.opacity(0), location: 0.9),
                ]),
                startPoint: CGPoint(x: body.midX, y: body.minY),
                endPoint: CGPoint(x: body.midX, y: body.maxY)))
        }

        // Hairline separating neighbours.
        context.stroke(shape, with: .color(.black.opacity(0.28)), lineWidth: 0.6)
    }

    /// Black key: glossy ebony with a lighter front bevel and a specular streak.
    static func drawBlack(_ rect: CGRect, pressed: Bool, level: Float, in context: inout GraphicsContext) {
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

        // Specular streak along the left side of the face (the "gloss").
        let streak = CGRect(x: face.minX + face.width * 0.18, y: face.minY + 4,
                            width: max(1, face.width * 0.14), height: face.height - 10)
        context.fill(Path(roundedRect: streak, cornerSize: CGSize(width: 1, height: 1)),
                     with: .linearGradient(Gradient(colors: [.white.opacity(0.02), .white.opacity(0.16)]),
                                           startPoint: CGPoint(x: streak.midX, y: streak.minY),
                                           endPoint: CGPoint(x: streak.midX, y: streak.maxY)))
    }
}
