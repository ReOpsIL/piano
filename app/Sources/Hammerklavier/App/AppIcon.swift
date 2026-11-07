import SwiftUI

/// Draws the Dock icon at runtime, so the app has a proper icon even when run
/// as a plain executable without an asset catalog: a graphite squircle with
/// three stylised keys and an amber glow line.
@MainActor
enum AppIcon {
    static func render() -> NSImage? {
        let renderer = ImageRenderer(content: IconView())
        renderer.scale = 2
        return renderer.nsImage
    }

    /// Writes the icon as a 1024-pixel PNG, the largest size an `.icns` holds, for the app bundle.
    static func writePNG(to url: URL) -> Bool {
        let renderer = ImageRenderer(content: IconView())
        renderer.scale = 2
        guard let image = renderer.cgImage else { return false }
        let bitmap = NSBitmapImageRep(cgImage: image)
        guard let data = bitmap.representation(using: .png, properties: [:]) else { return false }
        do {
            try data.write(to: url)
            return true
        } catch {
            return false
        }
    }

    private struct IconView: View {
        var body: some View {
            ZStack {
                RoundedRectangle(cornerRadius: 112, style: .continuous)
                    .fill(LinearGradient(colors: [Color(white: 0.17), Color(white: 0.05)],
                                         startPoint: .top, endPoint: .bottom))
                    .overlay {
                        RoundedRectangle(cornerRadius: 112, style: .continuous)
                            .strokeBorder(Color.white.opacity(0.12), lineWidth: 4)
                    }
                    .padding(50)
                HStack(spacing: 10) {
                    ForEach(0..<4, id: \.self) { index in
                        RoundedRectangle(cornerRadius: 10, style: .continuous)
                            .fill(LinearGradient(colors: [Palette.ivoryTop, Palette.ivoryBottom],
                                                 startPoint: .top, endPoint: .bottom))
                            .overlay(alignment: .top) {
                                if index == 1 {
                                    LinearGradient(colors: [Palette.accent.opacity(0.85), .clear],
                                                   startPoint: .top, endPoint: .bottom)
                                        .clipShape(RoundedRectangle(cornerRadius: 10, style: .continuous))
                                }
                            }
                            .frame(width: 70, height: 230)
                    }
                }
                .offset(y: 50)
                Capsule()
                    .fill(Palette.accent)
                    .frame(width: 300, height: 8)
                    .shadow(color: Palette.accent, radius: 14)
                    .offset(y: -100)
            }
            .frame(width: 512, height: 512)
        }
    }
}
