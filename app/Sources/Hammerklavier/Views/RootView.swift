import Accordion
import SwiftUI

/// The instrument window: header, parts, the page of controls, pedals and the
/// keyboard, stacked on a graphite gradient that runs under the title bar,
/// with the preset library presented over everything when open.
///
/// Every region but the page has a fixed height, and the page sits between
/// them with its tabs at the top, so nothing moves when the page changes: the
/// tabs, pedals and keys are where the hand left them.
struct RootView: View {
    @Environment(EngineController.self) private var controller
    @AppStorage(FretboardSettings.modeKey) private var fretboardMode = "off"
    @AppStorage(KeypadSettings.styleKey) private var keypadStyle = KeypadSettings.Style.piano.rawValue
    @AppStorage(KeypadSettings.systemKey) private var accordionSystem = "c"
    @AppStorage(KeypadSettings.rowsKey) private var accordionRows = 3

    var body: some View {
        VStack(spacing: 12) {
            HeaderView()
            PartStrip()
            // The page takes whatever height is left; the keyboard is served first.
            ParameterArea()
                .frame(maxHeight: .infinity, alignment: .top)
            // The take opened, as a score, when its switch is on. Drawn large, it is served after
            // the keyboard and before the page, whose cards scroll in what is left.
            if controller.score.isShown {
                ScoreStrip()
                    .layoutPriority(0.5)
            }
            // A guitar neck showing what is played, when the player turns it on. It grows with
            // the window, after the score.
            if FretboardSettings.mode(fretboardMode) != .off {
                FretboardView()
                    .frame(minHeight: 96, idealHeight: 140, maxHeight: 190)
                    .layoutPriority(0.4)
            }
            PedalRow()
            // The piano keys, or a button accordion when the player has chosen one. Five rows of
            // buttons get more height, so their labels stay as large as three rows'.
            if let accordion = controller.computerKeyboard.accordion {
                AccordionView()
                    .frame(minHeight: 132, maxHeight: accordion.rows > 3 ? 260 : 200)
                    .layoutPriority(1)
            } else {
                KeyboardView()
                    .frame(minHeight: 118, maxHeight: 188)
                    .layoutPriority(1)
            }
        }
        .padding(.horizontal, 22)
        .padding(.bottom, 18)
        .clickThrough()
        .background(background)
        // Stage View covers the window: what it hides must not be read or pressed by VoiceOver either.
        .accessibilityHidden(controller.isStageViewOpen)
        .overlay(alignment: .top) {
            if let problem = controller.problem {
                ProblemBanner(message: problem)
                    .padding(.top, 58)
            }
        }
        // The assistant's drawer, under Stage View, which hides it.
        .overlay { AssistantOverlay().accessibilityHidden(controller.isStageViewOpen) }
        .overlay { if controller.isStageViewOpen { StageView() } }
        .overlay { VoicingOverlay().accessibilityHidden(controller.isStageViewOpen) }
        .overlay { LibraryOverlay() }
        .ignoresSafeArea()
        .onChange(of: keypadStyle) { _, _ in applyKeypad() }
        .onChange(of: accordionSystem) { _, _ in applyKeypad() }
        .onChange(of: accordionRows) { _, _ in applyKeypad() }
    }

    /// Hands the keypad chosen in the settings to the Mac keys, which the views then follow.
    private func applyKeypad() {
        let keys = controller.computerKeyboard
        if let choice = KeypadSettings.accordion(style: keypadStyle, system: accordionSystem, rows: accordionRows) {
            keys.useAccordion(choice.system, rows: choice.rows)
        } else {
            keys.usePiano()
        }
    }

    private var background: some View {
        ZStack {
            LinearGradient(colors: [Palette.backgroundTop, Palette.backgroundBottom],
                           startPoint: .top, endPoint: .bottom)
            // A faint warm pool of light behind the parameter area.
            RadialGradient(colors: [Palette.accent.opacity(0.045), .clear],
                           center: UnitPoint(x: 0.5, y: 0.35), startRadius: 0, endRadius: 700)
        }
        .ignoresSafeArea()
    }
}

/// A small, unobtrusive warning pill for audio/MIDI setup problems.
private struct ProblemBanner: View {
    let message: String

    var body: some View {
        Label(message, systemImage: "exclamationmark.triangle.fill")
            .font(.system(size: 11, weight: .medium))
            .foregroundStyle(Palette.warning)
            .padding(.horizontal, 12)
            .padding(.vertical, 6)
            .background(Capsule().fill(Palette.surfaceBottom))
            .overlay(Capsule().strokeBorder(Palette.warning.opacity(0.4), lineWidth: 1))
    }
}
