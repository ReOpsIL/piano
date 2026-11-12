import AppKit
import SwiftUI

/// Horizon's Dock icon, drawn at runtime so it shows even when the app runs as a plain executable:
/// a dusk squircle, a warm sun half sunk behind the horizon, and its light rippling on the water
/// below in rings, like the notes of a drone going out.
@MainActor
enum HorizonIcon {
    static func render() -> NSImage? {
        let renderer = ImageRenderer(content: IconView())
        renderer.scale = 2
        return renderer.nsImage
    }

    /// Writes the icon as a 1024-pixel PNG, for an app bundle.
    static func writePNG(to url: URL) -> Bool {
        let renderer = ImageRenderer(content: IconView())
        renderer.scale = 2
        guard let image = renderer.cgImage,
              let data = NSBitmapImageRep(cgImage: image).representation(using: .png, properties: [:]) else { return false }
        return (try? data.write(to: url)) != nil
    }

    private struct IconView: View {
        private let sun = Color(red: 1.0, green: 0.74, blue: 0.36)
        private let ember = Color(red: 0.93, green: 0.45, blue: 0.20)

        var body: some View {
            ZStack {
                RoundedRectangle(cornerRadius: 112, style: .continuous)
                    .fill(LinearGradient(colors: [Color(red: 0.11, green: 0.09, blue: 0.20),
                                                  Color(red: 0.30, green: 0.14, blue: 0.22),
                                                  Color(red: 0.05, green: 0.05, blue: 0.08)],
                                         startPoint: .top, endPoint: .bottom))
                    .overlay {
                        RoundedRectangle(cornerRadius: 112, style: .continuous)
                            .strokeBorder(Color.white.opacity(0.12), lineWidth: 4)
                    }
                    .padding(50)
                // The sun, half below the horizon.
                Circle()
                    .fill(RadialGradient(colors: [sun, ember], center: .center, startRadius: 10, endRadius: 110))
                    .frame(width: 210, height: 210)
                    .shadow(color: sun.opacity(0.8), radius: 30)
                    .offset(y: -10)
                    .mask(Rectangle().frame(width: 412, height: 200).offset(y: -95))
                // The horizon line.
                Capsule()
                    .fill(sun)
                    .frame(width: 330, height: 6)
                    .shadow(color: sun, radius: 12)
                    .offset(y: 4)
                // Its light on the water, in rings going out.
                ForEach(0..<4, id: \.self) { ring in
                    Capsule()
                        .fill(sun.opacity(0.75 - Double(ring) * 0.16))
                        .frame(width: 180 - CGFloat(ring) * 34, height: 7)
                        .offset(y: 44 + CGFloat(ring) * 32)
                }
            }
            .frame(width: 512, height: 512)
        }
    }
}
