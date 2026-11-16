import Accordion
import AppKit
import Observation

/// Plays the piano from the computer keyboard (the familiar DAW "musical
/// typing" layout).
///
///     row   W E   T Y U   O P          black keys
///          A S D F G H J K L ;         white keys: C D E F G A B C D E
///     Z / X  octave down / up    C / V  velocity down / up    Space  sustain
///     M  glide Morph    , / .  nudge Morph toward Main / Coupled
///
/// With a button accordion chosen instead of the piano keys (`accordion`), the Mac's letter rows
/// are its treble buttons (see `AccordionLayout`): ten keys a row from 1, Q, A and, on a five-row
/// box, Z. Then `-` and `=` move the octave and `[` and `]` the velocity. Keys of rows the accordion
/// leaves free keep their usual work (on a three-row box and a melodeon, Z X C V and M , . as
/// above). On a melodeon the space bar is the bellows: held, they pull; let go, they push. A button
/// held while the bellows turn sounds its other note, as on the instrument.
///
/// Keys are matched by *virtual key code* (physical position) rather than by
/// character, so the layout stays playable on AZERTY/QWERTZ keyboards.
///
/// Events are taken through an `NSEvent` local monitor instead of SwiftUI
/// focus, because the piano should respond no matter which control has focus —
/// except when a text field is being edited or the preset library is open
/// (`isSuspended`), in which case events pass through.
@MainActor
@Observable
final class ComputerKeyboard {
    /// A move through the set, from the arrow keys.
    enum Move {
        case next, previous, nextSong, previousSong, leave
    }

    /// MIDI note of the "A" key (C of the current octave). 60 = middle C.
    private(set) var baseNote = 60
    /// Velocity used for computer-keyboard notes, 0...1.
    private(set) var velocity: Float = 0.7
    /// The accordion whose buttons the keys play, or nil for the piano keys.
    private(set) var accordion: AccordionLayout?
    /// Which way a melodeon's bellows are going: the space bar held, or the switch on screen.
    var bellows: Bellows { (bellowsHeld != bellowsLatched) ? .pull : .push }
    /// The bellows switch on screen: true pulls with the space bar up (and pushes with it held).
    private(set) var bellowsLatched = false
    /// The space bar, held as the bellows on a melodeon.
    private var bellowsHeld = false

    /// While true (the preset library is open and uses the keys for
    /// navigation and search) every key passes through untouched. Suspending
    /// releases anything still sounding from the keyboard.
    var isSuspended = false {
        didSet { if isSuspended, !oldValue { releaseAll() } }
    }

    /// Display name of the current base octave, e.g. "C4": with the accordion, its first button.
    var octaveName: String {
        if let first = accordion?.buttons.first { return AccordionLayout.fullName(of: first.push) }
        return "C\(baseNote / 12 - 1)"
    }

    @ObservationIgnored private var monitor: Any?
    @ObservationIgnored private var resignObserver: NSObjectProtocol?
    /// Note started by each held key code, so key-up releases the right note
    /// even if the octave was changed while the key was down.
    @ObservationIgnored private var sounding: [UInt16: Int] = [:]
    @ObservationIgnored private var sustainHeld = false

    @ObservationIgnored var onNoteOn: (Int, Float) -> Void = { _, _ in }
    @ObservationIgnored var onNoteOff: (Int) -> Void = { _ in }
    @ObservationIgnored var onSustain: (Bool) -> Void = { _ in }
    /// What the arrow keys and Esc ask for. Returns false to let the key through.
    @ObservationIgnored var onNavigate: (Move) -> Bool = { _ in false }
    /// The loop key: true with Shift, which stops the loop.
    @ObservationIgnored var onLoop: (Bool) -> Void = { _ in }
    @ObservationIgnored var onTapTempo: () -> Void = {}
    @ObservationIgnored var onFreeze: () -> Void = {}
    /// Glides Morph to its other end.
    @ObservationIgnored var onMorphGlide: () -> Void = {}
    /// Nudges Morph: negative toward Main, positive toward Coupled.
    @ObservationIgnored var onMorphNudge: (Float) -> Void = { _ in }

    /// ANSI virtual key code → semitone offset from `baseNote`.
    private static let noteKeys: [UInt16: Int] = [
        0x00: 0,  // A  C
        0x0D: 1,  // W  C#
        0x01: 2,  // S  D
        0x0E: 3,  // E  D#
        0x02: 4,  // D  E
        0x03: 5,  // F  F
        0x11: 6,  // T  F#
        0x05: 7,  // G  G
        0x10: 8,  // Y  G#
        0x04: 9,  // H  A
        0x20: 10, // U  A#
        0x26: 11, // J  B
        0x28: 12, // K  C
        0x1F: 13, // O  C#
        0x25: 14, // L  D
        0x23: 15, // P  D#
        0x29: 16, // ;  E
    ]
    private static let octaveDown: UInt16 = 0x06 // Z
    private static let octaveUp: UInt16 = 0x07   // X
    private static let velocityDown: UInt16 = 0x08 // C
    private static let velocityUp: UInt16 = 0x09   // V
    private static let space: UInt16 = 0x31
    private static let moves: [UInt16: Move] = [
        124: .next, 123: .previous, 125: .nextSong, 126: .previousSong, 53: .leave,
    ]
    private static let loopKey: UInt16 = 0x30 // Tab
    private static let tapKey: UInt16 = 0x2A  // backslash
    private static let freezeKey: UInt16 = 0x32  // backquote
    private static let morphGlide: UInt16 = 0x2E // M
    private static let morphTowardMain: UInt16 = 0x2B // ,
    private static let morphTowardCoupled: UInt16 = 0x2F // .
    /// With the accordion, whose buttons take the letter rows: octave on - and =, velocity on [ and ].
    private static let accordionOctaveDown: UInt16 = 0x1B // -
    private static let accordionOctaveUp: UInt16 = 0x18   // =
    private static let accordionVelocityDown: UInt16 = 0x21 // [
    private static let accordionVelocityUp: UInt16 = 0x1E   // ]
    /// Morph travel per key press; holding the key repeats it.
    private static let morphStep: Float = 0.02

    init() {
        if let choice = KeypadSettings.current { useAccordion(choice.system, rows: choice.rows) }
        bellowsLatched = DebugLaunchOptions.pullsBellows
    }

    /// Plays the piano keys again. Anything held from the keys is let go.
    func usePiano() {
        guard accordion != nil else { return }
        releaseAll()
        accordion = nil
    }

    /// Plays an accordion's buttons from the keys, at the octave last chosen for it. Anything held
    /// from the keys is let go when the layout changes.
    func useAccordion(_ system: AccordionSystem, rows: Int) {
        let layout = AccordionLayout(system: system, rows: rows, octave: accordionOctave)
        guard layout != accordion else { return }
        releaseAll()
        accordion = layout
    }

    /// Turns the bellows switch on screen: the other way from now.
    func toggleBellows() {
        bellowsLatched.toggle()
        bellowsTurned()
    }

    /// Octave of the accordion, kept while the piano is played.
    @ObservationIgnored private var accordionOctave = 0

    /// Installs the event monitor. Idempotent.
    func start() {
        guard monitor == nil else { return }
        monitor = NSEvent.addLocalMonitorForEvents(matching: [.keyDown, .keyUp]) { [weak self] event in
            // Local monitors are invoked on the main thread.
            let consumed = MainActor.assumeIsolated { self?.handle(event) ?? false }
            return consumed ? nil : event
        }
        // Key-ups are never delivered once the app loses focus, so release
        // everything on deactivation to avoid stuck notes.
        resignObserver = NotificationCenter.default.addObserver(
            forName: NSApplication.didResignActiveNotification, object: nil, queue: .main
        ) { [weak self] _ in
            MainActor.assumeIsolated { self?.releaseAll() }
        }
    }

    /// Releases every note and the sustain pedal started from the keyboard.
    func releaseAll() {
        for note in sounding.values { onNoteOff(note) }
        sounding.removeAll()
        if sustainHeld {
            sustainHeld = false
            onSustain(false)
        }
        bellowsHeld = false
    }

    /// Returns true if the event was consumed.
    private func handle(_ event: NSEvent) -> Bool {
        // Leave shortcuts (⌘Q, ⌃Tab, ...) to the system.
        let modifiers = event.modifierFlags.intersection([.command, .control, .option])
        guard modifiers.isEmpty, !isSuspended, !Self.isEditingText() else { return false }
        return handle(code: event.keyCode, isDown: event.type == .keyDown, isRepeat: event.isARepeat,
                      shift: event.modifierFlags.contains(.shift))
    }

    /// A key going down or up, by its virtual key code. Returns true if the key was used.
    func handle(code: UInt16, isDown: Bool, isRepeat: Bool = false, shift: Bool = false) -> Bool {
        if let move = Self.moves[code] {
            guard isDown, !isRepeat else { return false }
            return onNavigate(move)
        }

        if let accordion, let used = handleAccordion(accordion, code: code, isDown: isDown, isRepeat: isRepeat) {
            return used
        }

        if accordion == nil, let offset = Self.noteKeys[code] {
            if isDown {
                guard !isRepeat, sounding[code] == nil else { return true }
                let note = baseNote + offset
                guard (21...108).contains(note) else { return true }
                sounding[code] = note
                onNoteOn(note, velocity)
            } else if let note = sounding.removeValue(forKey: code) {
                onNoteOff(note)
            }
            return true
        }

        switch code {
        case Self.loopKey:
            if isDown, !isRepeat { onLoop(shift) }
            return true
        case Self.freezeKey:
            if isDown, !isRepeat { onFreeze() }
            return true
        case Self.tapKey:
            if isDown, !isRepeat { onTapTempo() }
            return true
        case Self.space:
            if isDown, !isRepeat, !sustainHeld {
                sustainHeld = true
                onSustain(true)
            } else if !isDown, sustainHeld {
                sustainHeld = false
                onSustain(false)
            }
            return true
        case Self.octaveDown, Self.octaveUp, Self.velocityDown, Self.velocityUp:
            if isDown { adjust(code) }
            return true
        case Self.morphGlide:
            if isDown, !isRepeat { onMorphGlide() }
            return true
        case Self.morphTowardMain, Self.morphTowardCoupled:
            if isDown { onMorphNudge(code == Self.morphTowardMain ? -Self.morphStep : Self.morphStep) }
            return true
        default:
            return false
        }
    }

    /// The accordion's buttons, its octave and velocity keys and, on a melodeon, the bellows. Returns
    /// nil for a key it leaves to the usual handling.
    private func handleAccordion(_ layout: AccordionLayout, code: UInt16, isDown: Bool, isRepeat: Bool) -> Bool? {
        if let button = layout.button(forKey: code) {
            if isDown {
                guard !isRepeat, sounding[code] == nil else { return true }
                let note = button.note(bellows)
                guard AccordionLayout.playableNotes.contains(note) else { return true }
                sounding[code] = note
                onNoteOn(note, velocity)
            } else if let note = sounding.removeValue(forKey: code) {
                onNoteOff(note)
            }
            return true
        }
        switch code {
        case Self.accordionOctaveDown, Self.accordionOctaveUp:
            if isDown, !isRepeat {
                let step = code == Self.accordionOctaveUp ? 1 : -1
                let next = AccordionLayout(system: layout.system, rows: layout.rows, octave: layout.octave + step)
                accordionOctave = next.octave
                accordion = next
            }
            return true
        case Self.accordionVelocityDown:
            if isDown { adjust(Self.velocityDown) }
            return true
        case Self.accordionVelocityUp:
            if isDown { adjust(Self.velocityUp) }
            return true
        case Self.space where !layout.system.isChromatic:
            if isDown, !isRepeat, !bellowsHeld {
                bellowsHeld = true
                bellowsTurned()
            } else if !isDown, bellowsHeld {
                bellowsHeld = false
                bellowsTurned()
            }
            return true
        case Self.octaveDown, Self.octaveUp:
            // The piano's octave keys move the accordion's octave too, where its buttons leave them free.
            if isDown, !isRepeat {
                return handleAccordion(layout, code: code == Self.octaveUp ? Self.accordionOctaveUp : Self.accordionOctaveDown,
                                       isDown: true, isRepeat: false)
            }
            return true
        default:
            return nil
        }
    }

    /// The bellows turned: each button still held sounds its note for the new direction.
    private func bellowsTurned() {
        guard let accordion, !accordion.system.isChromatic else { return }
        for (code, old) in sounding {
            guard let button = accordion.button(forKey: code) else { continue }
            let new = button.note(bellows)
            guard new != old else { continue }
            onNoteOff(old)
            if AccordionLayout.playableNotes.contains(new) {
                sounding[code] = new
                onNoteOn(new, velocity)
            } else {
                sounding[code] = nil
            }
        }
    }

    private func adjust(_ code: UInt16) {
        switch code {
        // Octave range keeps at least part of the 17-key span on the 88 keys (A0...C8).
        case Self.octaveDown: baseNote = max(baseNote - 12, 24)
        case Self.octaveUp: baseNote = min(baseNote + 12, 96)
        case Self.velocityDown: velocity = max(((velocity - 0.1) * 10).rounded() / 10, 0.1)
        case Self.velocityUp: velocity = min(((velocity + 0.1) * 10).rounded() / 10, 1.0)
        default: break
        }
    }

    /// True when a text field (its field editor) has keyboard focus.
    private static func isEditingText() -> Bool {
        guard let responder = NSApp.keyWindow?.firstResponder else { return false }
        if let textView = responder as? NSTextView { return textView.isEditable }
        return responder is NSTextField
    }
}
