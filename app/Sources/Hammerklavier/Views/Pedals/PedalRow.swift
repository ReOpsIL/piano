import SwiftUI

/// The performance row under the parameter cards, with the computer-keyboard
/// hint on the right. Pianos (acoustic and electric) get their three pedals,
/// left to right as on a grand; the organ has no damper pedals worth showing,
/// so its row is the rotary speaker's Slow/Fast switch instead — the control
/// an organist reaches for constantly while playing.
struct PedalRow: View {
    @Environment(EngineController.self) private var controller

    var body: some View {
        let showsRotary = controller.instrument == .organ && controller.rotarySpeed != nil
        HStack(spacing: 10) {
            Group {
                if showsRotary, let rotary = controller.rotarySpeed {
                    RotarySpeedControl(parameter: rotary)
                        .frame(width: 470)
                } else {
                    HStack(spacing: 10) {
                        ForEach(Pedal.allCases) { pedal in
                            PedalControl(pedal: pedal)
                                .frame(width: 150)
                        }
                    }
                }
            }
            .transition(.opacity.combined(with: .move(edge: .leading)))
            MorphStrip()
                .frame(minWidth: 180, maxWidth: 320)
            Spacer(minLength: 12)
            KeyboardHint()
        }
        .animation(.spring(response: 0.4, dampingFraction: 0.88), value: showsRotary)
    }
}
