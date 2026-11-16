import SwiftUI

/// The performance row under the parameter cards: pedals, Morph, the chord
/// being played and the computer-keyboard hint. The acoustic piano gets its
/// three pedals, left to right as on a grand. The other instruments have only
/// a sustain pedal, so they show only that. The organ has no damper pedal worth
/// showing, so its row is the rotary speaker's Slow/Fast switch instead, the
/// control an organist reaches for constantly while playing. Morph needs a
/// second part, so it shows only while Coupled is on.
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
                        ForEach(pedals) { pedal in
                            PedalControl(pedal: pedal)
                                .frame(width: 150)
                        }
                    }
                }
            }
            .transition(.opacity.combined(with: .move(edge: .leading)))
            if showsMorph {
                MorphStrip()
                    .frame(minWidth: 180, maxWidth: 320)
                    .transition(.opacity)
            }
            Spacer(minLength: 12)
            KeypadSwitch()
            FretboardSwitch()
            ChordDisplay()
            KeyboardHint()
        }
        .frame(height: 34)
        .animation(.spring(response: 0.4, dampingFraction: 0.88), value: showsRotary)
        .animation(.easeInOut(duration: 0.25), value: showsMorph)
    }

    /// Una corda and sostenuto belong to the piano model; everything else has a sustain pedal only.
    private var pedals: [Pedal] { controller.instrument == .acoustic ? Pedal.allCases : [.sustain] }

    private var showsMorph: Bool { controller.model(of: .coupled).layout.enabled }
}
