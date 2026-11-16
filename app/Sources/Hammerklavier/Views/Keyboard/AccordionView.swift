import Accordion
import SwiftUI

/// The treble side of a button accordion, played instead of the piano keys.
///
/// Drawing: staggered rows of round buttons on a fingerboard, in one Canvas as the piano keys are.
/// Buttons are ivory for the naturals and black for the sharps, as on a chromatic box, and the C
/// buttons carry a ring, as the dimpled C buttons do. Each shows its note and, below it, the Mac key
/// that plays it. A sounding note lights its buttons amber, from the same key state the piano reads;
/// a note on two buttons (rows 4 and 5 repeat rows 1 and 2) lights both.
///
/// A melodeon's buttons show both their notes, the one the bellows play now large and the other
/// small. The bellows switch at the left turns them; the space bar held turns them too.
///
/// Mouse playing: press a button to play it, drag across buttons to play each in turn.
struct AccordionView: View {
    @Environment(EngineController.self) private var controller
    /// The button the mouse holds and the note it sounds.
    @State private var mouse: (button: AccordionButton, note: Int)?

    var body: some View {
        let keys = controller.computerKeyboard
        if let layout = keys.accordion {
            HStack(spacing: 14) {
                if !layout.system.isChromatic {
                    BellowsSwitch()
                }
                GeometryReader { proxy in
                    let board = AccordionBoard(layout: layout, size: proxy.size)
                    Canvas { context, _ in
                        draw(board, bellows: keys.bellows, in: &context)
                    }
                    .gesture(playGesture(board))
                    .blocksWindowDrag()
                }
            }
            .padding(.horizontal, 14)
            .padding(.vertical, 8)
            .background(
                // The fingerboard: a recess the buttons stand in, darker than the page on a light
                // theme so the ivory buttons stand out from it.
                RoundedRectangle(cornerRadius: 10, style: .continuous)
                    .fill(Palette.well)
                    .overlay(RoundedRectangle(cornerRadius: 10, style: .continuous)
                        .fill(Palette.ink.opacity(Palette.isDark ? 0 : 0.10)))
                    .overlay(RoundedRectangle(cornerRadius: 10, style: .continuous)
                        .strokeBorder(Palette.ink.opacity(0.12), lineWidth: 1))
                    .shadow(color: Palette.shadow(0.45), radius: 10, y: 5))
            .onChange(of: keys.bellows) { _, bellows in
                // A button held while the bellows turn sounds its other note.
                guard let held = mouse else { return }
                let note = held.button.note(bellows)
                guard note != held.note else { return }
                controller.noteOff(held.note)
                controller.noteOn(note, velocity: keys.velocity)
                mouse = (held.button, note)
            }
            .onChange(of: layout) { _, _ in release() }
            .accessibilityElement(children: .contain)
            .accessibilityLabel("Button accordion, \(layout.system.title)"
                                + (layout.system.isChromatic ? ", \(layout.rows) rows" : ""))
        }
    }

    // MARK: Drawing

    private func draw(_ board: AccordionBoard, bellows: Bellows, in context: inout GraphicsContext) {
        let levels = controller.keyboard.levels
        let held = controller.keyboard.held

        func state(_ note: Int) -> (pressed: Bool, level: Float) {
            let index = note - KeyLayout.firstNote
            guard levels.indices.contains(index), held.indices.contains(index) else { return (false, 0) }
            return (held[index] || note == mouse?.note, levels[index])
        }

        // Glows of sounding buttons, under the buttons.
        context.drawLayer { layer in
            layer.addFilter(.blur(radius: board.diameter * 0.12))
            for button in board.layout.buttons {
                let level = state(button.note(bellows)).level
                guard level > 0.01 else { continue }
                let rect = board.rect(of: button).insetBy(dx: -board.diameter * 0.12, dy: -board.diameter * 0.12)
                layer.fill(Path(ellipseIn: rect), with: .color(Palette.accentHot.opacity(Double(level) * 0.9)))
            }
        }

        for button in board.layout.buttons {
            let note = button.note(bellows)
            let s = state(note)
            AccordionButtonRenderer.draw(button, note: note, bellows: bellows, in: board.rect(of: button),
                                         pressed: s.pressed, level: s.level, context: &context)
        }
    }

    // MARK: Playing

    private func playGesture(_ board: AccordionBoard) -> some Gesture {
        DragGesture(minimumDistance: 0, coordinateSpace: .local)
            .onChanged { gesture in
                guard let button = board.button(at: gesture.location) else {
                    release()
                    return
                }
                guard button != mouse?.button else { return }
                release()
                let keys = controller.computerKeyboard
                let note = button.note(keys.bellows)
                guard AccordionLayout.playableNotes.contains(note) else { return }
                controller.noteOn(note, velocity: keys.velocity)
                mouse = (button, note)
            }
            .onEnded { _ in release() }
    }

    private func release() {
        if let held = mouse { controller.noteOff(held.note) }
        mouse = nil
    }
}

/// Where the buttons lie in a given size: rows half a button apart sideways and set as close as
/// round buttons pack (√3/2 of the spacing apart), the whole board as large as fits and centred.
struct AccordionBoard {
    let layout: AccordionLayout
    /// Distance between neighbouring buttons in a row.
    let spacing: CGFloat
    let diameter: CGFloat
    private let origin: CGPoint

    /// Rows lie this much of the spacing apart, as packed circles do.
    private static let rowPitch: CGFloat = 0.866

    init(layout: AccordionLayout, size: CGSize) {
        self.layout = layout
        let rowsHeight = Self.rowPitch * CGFloat(layout.rows - 1) + 1
        spacing = max(1, min(size.width / CGFloat(layout.width), size.height / rowsHeight))
        diameter = spacing * 0.9
        origin = CGPoint(x: (size.width - spacing * CGFloat(layout.width)) / 2,
                         y: (size.height - spacing * rowsHeight) / 2)
    }

    func center(of button: AccordionButton) -> CGPoint {
        CGPoint(x: origin.x + CGFloat(button.position) * spacing,
                y: origin.y + spacing / 2 + CGFloat(button.row) * spacing * Self.rowPitch)
    }

    func rect(of button: AccordionButton) -> CGRect {
        let c = center(of: button)
        return CGRect(x: c.x - diameter / 2, y: c.y - diameter / 2, width: diameter, height: diameter)
    }

    /// The button under a point, if the point is on one.
    func button(at point: CGPoint) -> AccordionButton? {
        layout.buttons.first { button in
            let c = center(of: button)
            return hypot(point.x - c.x, point.y - c.y) <= diameter / 2
        }
    }
}

/// Draws one button. Buttons are physical things, so their colours are fixed (ivory and black),
/// as the piano's keys are; only the board around them follows the theme.
enum AccordionButtonRenderer {
    private static let inkOnIvory = Color(red: 0.16, green: 0.14, blue: 0.13)
    private static let inkOnEbony = Palette.ivoryTop

    static func draw(_ button: AccordionButton, note: Int, bellows: Bellows, in rect: CGRect,
                     pressed: Bool, level: Float, context: inout GraphicsContext) {
        let d = rect.width
        // A melodeon's buttons are all alike; a chromatic box's sharps are black.
        let black = !button.isBisonoric && AccordionLayout.isAccidental(note)
        let ink = black ? inkOnEbony : inkOnIvory

        // Drop shadow, smaller when pressed: the button has gone down into the board.
        var shadowed = context
        shadowed.addFilter(.shadow(color: Palette.shadow(pressed ? 0.35 : 0.6), radius: pressed ? 1 : d * 0.05,
                                   x: 0, y: pressed ? 0.5 : d * 0.05))
        let face = pressed ? rect.insetBy(dx: d * 0.025, dy: d * 0.025) : rect
        let colors: [Color] = black
            ? (pressed ? [Palette.ebonyBottom, Palette.ebonyTop] : [Palette.ebonyTop, Palette.ebonyBottom])
            : (pressed ? [Palette.ivoryPressedTop, Palette.ivoryBottom] : [Palette.ivoryTop, Palette.ivoryBottom])
        shadowed.fill(Path(ellipseIn: face), with: .linearGradient(
            Gradient(colors: colors), startPoint: CGPoint(x: face.midX, y: face.minY),
            endPoint: CGPoint(x: face.midX, y: face.maxY)))

        // A rim, catching the light at the top.
        context.stroke(Path(ellipseIn: face.insetBy(dx: 0.5, dy: 0.5)), with: .linearGradient(
            Gradient(colors: [Color.white.opacity(black ? 0.22 : 0.7), Color.black.opacity(black ? 0.5 : 0.18)]),
            startPoint: CGPoint(x: face.midX, y: face.minY), endPoint: CGPoint(x: face.midX, y: face.maxY)),
            lineWidth: max(1, d * 0.025))

        // The C buttons are marked, as their dimpled tops are on an accordion.
        if ((note % 12) + 12) % 12 == 0 {
            context.stroke(Path(ellipseIn: face.insetBy(dx: d * 0.09, dy: d * 0.09)),
                           with: .color(ink.opacity(0.35)), lineWidth: max(1, d * 0.03))
        }

        // Sounding: amber light on the face, as on the piano's keys.
        if level > 0.01 || pressed {
            let strength = Double(max(level, pressed ? 0.35 : 0))
            context.fill(Path(ellipseIn: face), with: .radialGradient(
                Gradient(colors: [Palette.accentHot.opacity(0.75 * strength), Palette.accentHot.opacity(0.25 * strength)]),
                center: CGPoint(x: face.midX, y: face.midY), startRadius: 0, endRadius: d / 2))
            context.stroke(Path(ellipseIn: face.insetBy(dx: 1, dy: 1)),
                           with: .color(Palette.accentHot.opacity(0.4 + 0.6 * strength)), lineWidth: max(1.5, d * 0.05))
        }

        // The note, the other bellows' note on a melodeon, and the Mac key.
        let name = AccordionLayout.name(of: note)
        let isC = ((note % 12) + 12) % 12 == 0
        let label = isC ? AccordionLayout.fullName(of: note) : name
        let nameSize = d * (label.count > 2 ? 0.27 : 0.33)
        let other = bellows == .push ? button.pull : button.push
        let nameY = button.isBisonoric ? face.midY - d * 0.16 : (button.key == nil ? face.midY : face.midY - d * 0.1)
        context.draw(Text(label).font(.system(size: nameSize, weight: .bold, design: .rounded)).foregroundColor(ink),
                     at: CGPoint(x: face.midX, y: nameY))
        if button.isBisonoric {
            context.draw(Text(AccordionLayout.name(of: other))
                            .font(.system(size: d * 0.18, weight: .semibold, design: .rounded))
                            .foregroundColor(ink.opacity(0.55)),
                         at: CGPoint(x: face.midX, y: face.midY + d * 0.07))
        }
        if let key = button.key {
            let keySize = d * 0.17
            let capWidth = max(keySize * 1.5, keySize * 0.75 * CGFloat(key.label.count) + keySize * 0.6)
            let cap = CGRect(x: face.midX - capWidth / 2, y: face.midY + d * (button.isBisonoric ? 0.2 : 0.14),
                             width: capWidth, height: keySize * 1.35)
            context.fill(Path(roundedRect: cap, cornerSize: CGSize(width: keySize * 0.3, height: keySize * 0.3)),
                         with: .color(ink.opacity(0.1)))
            context.draw(Text(key.label).font(.system(size: keySize, weight: .semibold, design: .rounded))
                            .foregroundColor(ink.opacity(0.8)),
                         at: CGPoint(x: cap.midX, y: cap.midY))
        }
    }
}

/// The melodeon's bellows: push or pull, with the space bar to hold them the other way.
private struct BellowsSwitch: View {
    @Environment(EngineController.self) private var controller

    var body: some View {
        let keys = controller.computerKeyboard
        VStack(spacing: 6) {
            Text("bellows")
                .font(Typography.caption)
                .tracking(Typography.captionTracking)
                .foregroundStyle(Palette.textTertiary)
            SegmentedChoice(options: [.init(Bellows.push, "Push"), .init(Bellows.pull, "Pull")],
                            selection: Binding(get: { keys.bellows },
                                               set: { if $0 != keys.bellows { keys.toggleBellows() } }))
            Text("hold space to turn")
                .font(Typography.caption)
                .foregroundStyle(Palette.textTertiary)
        }
        .fixedSize()
        .help("The bellows: each button plays one note on the push and another on the pull. Hold the space bar to turn them.")
        .accessibilityElement(children: .combine)
        .accessibilityLabel("Bellows")
        .accessibilityValue(keys.bellows == .push ? "Push" : "Pull")
    }
}

// MARK: - Settings

/// The keypad's settings as menu items: piano or accordion, the system and the rows. Used in the
/// switch in the pedal row and the View menu.
struct KeypadMenuItems: View {
    @AppStorage(KeypadSettings.styleKey) private var style = KeypadSettings.Style.piano.rawValue
    @AppStorage(KeypadSettings.systemKey) private var system = AccordionSystem.cSystem.rawValue
    @AppStorage(KeypadSettings.rowsKey) private var rows = 3

    var body: some View {
        Picker("Play On", selection: $style) {
            ForEach(KeypadSettings.Style.allCases) { Text($0.title).tag($0.rawValue) }
        }
        .pickerStyle(.inline)
        Picker("Accordion System", selection: Binding(get: { system }, set: { system = $0; style = KeypadSettings.Style.accordion.rawValue })) {
            ForEach(AccordionSystem.allCases) { Text($0.title).tag($0.rawValue) }
        }
        Picker("Accordion Rows", selection: Binding(get: { rows }, set: { rows = $0; style = KeypadSettings.Style.accordion.rawValue })) {
            ForEach(AccordionLayout.chromaticRowChoices, id: \.self) { Text("\($0) Rows").tag($0) }
        }
        .disabled(AccordionSystem(rawValue: system)?.isChromatic == false)
    }
}

/// The keypad switch in the pedal row: what the keys play, the piano or an accordion.
struct KeypadSwitch: View {
    @Environment(EngineController.self) private var controller

    var body: some View {
        let layout = controller.computerKeyboard.accordion
        let title = layout.map { "Accordion: \($0.system.title)" + ($0.system.isChromatic ? ", \($0.rows) rows" : "") }
        Menu {
            KeypadMenuItems()
        } label: {
            Text(layout == nil ? "Piano keys" : title ?? "")
                .font(Typography.control)
                .fixedSize()
                .foregroundStyle(layout == nil ? Palette.textSecondary : Palette.accentHot)
                .selectFrame()
        }
        .menuStyle(.button)
        .buttonStyle(.plain)
        .menuIndicator(.hidden)
        .fixedSize()
        .focusEffectDisabled()
        .help("Play the piano keys, or the buttons of a chromatic (C-system or bayan) or diatonic accordion, from the Mac's keys")
        .accessibilityLabel("Keypad")
        .accessibilityValue(layout == nil ? "Piano keys" : title ?? "")
    }
}
