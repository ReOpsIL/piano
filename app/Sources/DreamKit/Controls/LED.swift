import SwiftUI

/// A small round indicator lamp with a glow when lit. Lights up instantly and
/// fades out slowly, like a real LED with a persistence-of-vision tail.
package struct LED: View {
    package var isOn: Bool
    package var color: Color = Palette.led
    package var size: CGFloat = 7

    package init(isOn: Bool, color: Color = Palette.led, size: CGFloat = 7) {
        self.isOn = isOn
        self.color = color
        self.size = size
    }

    package var body: some View {
        Circle()
            .fill(isOn ? color : color.opacity(0.14))
            .overlay(Circle().strokeBorder(Palette.shadow(0.4), lineWidth: 0.5))
            .frame(width: size, height: size)
            .glow(color, radius: 5, opacity: isOn ? 1 : 0)
            .animation(isOn ? nil : .easeOut(duration: 0.25), value: isOn)
    }
}
