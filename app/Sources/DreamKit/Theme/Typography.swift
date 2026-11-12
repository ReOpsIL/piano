import SwiftUI

/// Type scale for the instrument.
///
/// Numbers and readouts use SF Pro Rounded with monospaced digits so values do
/// not jitter horizontally while a knob is dragged; labels use SF Pro with
/// small caps and generous tracking, the way hardware panels are engraved.
package enum Typography {
    /// Card titles ("HAMMER", "STRINGS", ...): small caps, wide tracking.
    package static let groupLabel = Font.system(size: 11, weight: .semibold).smallCaps()
    /// Tracking applied to `groupLabel`.
    package static let groupTracking: CGFloat = 2.2

    /// Knob names under each control.
    package static let knobLabel = Font.system(size: 10.5, weight: .medium)
    /// Knob value readouts.
    package static let knobValue = Font.system(size: 10, weight: .semibold, design: .rounded).monospacedDigit()

    /// Small status readouts in the header (CPU, voices).
    package static let readout = Font.system(size: 11, weight: .medium, design: .rounded).monospacedDigit()
    /// Captions under readouts.
    package static let caption = Font.system(size: 10, weight: .semibold).smallCaps()
    /// Tracking for captions and popover headings: tighter than a card title's.
    package static let captionTracking: CGFloat = 1.2

    /// The text of a control: a button, a switch, a select box. Controls speak in sentence case;
    /// small caps are for headings and captions.
    package static let control = Font.system(size: 11, weight: .semibold, design: .rounded)

    /// The preset name in the header.
    package static let presetName = Font.system(size: 13, weight: .semibold, design: .rounded)

    /// The wordmark.
    package static let wordmark = Font.system(size: 15, weight: .light)
    /// Tracking for the wordmark.
    package static let wordmarkTracking: CGFloat = 6
}
