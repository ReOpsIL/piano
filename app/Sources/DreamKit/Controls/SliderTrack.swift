import SwiftUI

/// The app's one slider look, first drawn for the macro faders: a thin recessed track with quarter
/// marks (the centre a little stronger), an amber fill from where the slider rests to where it
/// stands, and a narrow glowing grip. Every slider draws itself with this, so the Morph strip, the
/// band's balance and the macros read as one family.
///
/// It only draws. The control around it owns the gestures, and maps a drag at `x` to `x / width`,
/// as the track runs edge to edge.
package struct SliderTrack: View {
    /// Where it stands, 0 at the left .. 1 at the right.
    package let position: Double
    /// Where the fill starts: 0.5 for a balance or an offset from the saved patch, 0 for an amount.
    package var origin: Double = 0.5
    /// The track's height: 14 in a row of controls, taller on the stage.
    package var height: CGFloat = 14
    /// Off, it is drawn grey and has no fill, as a control that does nothing now.
    package var isActive = true
    /// The grip glows brighter while it is held.
    package var isDragging = false

    package init(position: Double, origin: Double = 0.5, height: CGFloat = 14, isActive: Bool = true,
                 isDragging: Bool = false) {
        self.position = position
        self.origin = origin
        self.height = height
        self.isActive = isActive
        self.isDragging = isDragging
    }

    package var body: some View {
        GeometryReader { geometry in
            let width = geometry.size.width
            let x = CGFloat(min(max(position, 0), 1)) * width
            let from = CGFloat(min(max(origin, 0), 1)) * width
            let radius = min(6, height / 2.5)
            ZStack(alignment: .leading) {
                RoundedRectangle(cornerRadius: radius, style: .continuous)
                    .fill(Palette.well)
                    .overlay(RoundedRectangle(cornerRadius: radius, style: .continuous).strokeBorder(Palette.rimLight, lineWidth: 1))
                ForEach([0.25, 0.5, 0.75], id: \.self) { mark in
                    Rectangle()
                        .fill(mark == 0.5 ? Palette.textTertiary : Palette.hairline)
                        .frame(width: 1, height: mark == 0.5 ? height * 0.6 : height * 0.35)
                        .offset(x: width * mark)
                }
                if isActive {
                    Rectangle()
                        .fill(LinearGradient(colors: [Palette.accentDeep.opacity(0.5), Palette.accent.opacity(0.45)],
                                             startPoint: x < from ? .trailing : .leading,
                                             endPoint: x < from ? .leading : .trailing))
                        .frame(width: abs(x - from))
                        .padding(.vertical, 1)
                        .offset(x: min(x, from))
                }
                Capsule()
                    .fill(isActive ? Palette.accentHot : Palette.textTertiary)
                    .frame(width: 5)
                    .padding(.vertical, height > 20 ? 4 : 2)
                    .glow(radius: 6, opacity: isActive ? (isDragging ? 0.9 : 0.5) : 0)
                    .offset(x: max(0, min(width - 5, x - 2.5)))
            }
        }
        .frame(height: height)
    }
}

/// A plain slider over a range, drawn as a `SliderTrack`: drag along it, double-click to reset.
/// For lists of settings such as the macro editor's amounts; the strips that do more (Morph glides,
/// the band's balance) draw the same track with gestures of their own.
package struct TrackSlider: View {
    @Binding package var value: Double
    package let range: ClosedRange<Double>
    /// Where the fill starts, and what a double-click returns to.
    package var resting: Double
    package var height: CGFloat = 12

    package init(value: Binding<Double>, range: ClosedRange<Double>, resting: Double, height: CGFloat = 12) {
        self._value = value
        self.range = range
        self.resting = resting
        self.height = height
    }

    @State private var isDragging = false

    package var body: some View {
        let span = range.upperBound - range.lowerBound
        GeometryReader { geometry in
            SliderTrack(position: (value - range.lowerBound) / span, origin: (resting - range.lowerBound) / span,
                        height: height, isDragging: isDragging)
                .contentShape(Rectangle())
                .gesture(
                    DragGesture(minimumDistance: 0)
                        .onChanged { drag in
                            isDragging = true
                            let fraction = min(max(Double(drag.location.x / max(geometry.size.width, 1)), 0), 1)
                            value = range.lowerBound + fraction * span
                        }
                        .onEnded { _ in isDragging = false }
                )
                .simultaneousGesture(TapGesture(count: 2).onEnded { value = resting })
        }
        .frame(height: height)
        .blocksWindowDrag()
    }
}
