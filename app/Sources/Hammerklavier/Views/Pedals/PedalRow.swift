import SwiftUI

/// The three pedals, left to right as on a grand, with the computer-keyboard
/// hint on the right.
struct PedalRow: View {
    var body: some View {
        HStack(spacing: 10) {
            ForEach(Pedal.allCases) { pedal in
                PedalControl(pedal: pedal)
                    .frame(width: 190)
            }
            Spacer(minLength: 16)
            KeyboardHint()
        }
    }
}
