import SwiftUI

/// A small round indicator lamp with a glow when lit. Lights up instantly and
/// fades out slowly, like a real LED with a persistence-of-vision tail.
struct LED: View {
    var isOn: Bool
    var color: Color = Palette.led
    var size: CGFloat = 7

    var body: some View {
        Circle()
            .fill(isOn ? color : color.opacity(0.14))
            .overlay(Circle().strokeBorder(Color.black.opacity(0.4), lineWidth: 0.5))
            .frame(width: size, height: size)
            .glow(color, radius: 5, opacity: isOn ? 1 : 0)
            .animation(isOn ? nil : .easeOut(duration: 0.25), value: isOn)
    }
}
