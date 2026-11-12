import SwiftUI

/// The balance of the band and the keyboard parts, drawn like the Morph strip. Toward Keys the band
/// gives way; toward Band the keyboard parts give way while it plays. The centre leaves both as set.
/// Drag or scroll it, and double-click it for the centre.
struct BandBalanceStrip: View {
    let band: BandModel
    @State private var isHovering = false

    private static let scrollID = "band-balance"
    /// dB at each end, as `BandModel.setBalance` allows.
    private static let range: Float = 30

    var body: some View {
        let position = Double((band.balance + Self.range) / (2 * Self.range))
        VStack(spacing: 3) {
            HStack {
                Text("keys")
                Spacer()
                Text("band")
            }
            .font(Typography.caption)
            .tracking(Typography.captionTracking)
            .foregroundStyle(isHovering ? Palette.textSecondary : Palette.textTertiary)
            GeometryReader { proxy in
                SliderTrack(position: position)
                    .contentShape(Rectangle())
                    .gesture(
                        DragGesture(minimumDistance: 0)
                            .onChanged { gesture in
                                let fraction = Float(gesture.location.x / max(proxy.size.width, 1))
                                band.setBalance((min(max(fraction, 0), 1) * 2 - 1) * Self.range)
                            }
                    )
                    .simultaneousGesture(TapGesture(count: 2).onEnded { band.setBalance(0) })
            }
            .frame(height: 14)
        }
        .frame(height: BandCapsule.height)
        .blocksWindowDrag()
        .onHover(perform: hover)
        .help("Balance of the band and what you play (\(Self.describe(band.balance))). Toward Band your keyboard parts give way while it plays; toward Keys the band gives way. Your patches are not changed. Double-click for the centre.")
        .accessibilityElement(children: .ignore)
        .accessibilityLabel("Band balance")
        .accessibilityValue(Self.describe(band.balance))
    }

    static func describe(_ balance: Float) -> String {
        let value = Int(balance.rounded())
        return value == 0 ? "even" : value > 0 ? "band \(value) dB over the keys" : "keys \(-value) dB over the band"
    }

    private func hover(_ inside: Bool) {
        isHovering = inside
        let monitor = ScrollWheelMonitor.shared
        guard inside else {
            monitor.deactivate(Self.scrollID)
            return
        }
        monitor.activate(Self.scrollID) { [band] delta, precise in
            // Trackpads report many small deltas, wheels one per notch; a notch is 1 dB.
            let notches = precise ? Float(delta) / 12 : (delta.sign == .minus ? -1 : 1)
            band.setBalance(band.balance + notches)
        }
    }
}
