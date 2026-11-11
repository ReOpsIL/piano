import Foundation
import Observation

/// The settings that belong to the player's keyboard rather than to a sound: its touch (with the
/// three-step fit to the player) and whether its program changes pick songs or favourites.
///
/// They are kept in the app's defaults and never saved with a patch. The router applies them on
/// the MIDI thread; this model only tells it what to apply and listens to the keys while the
/// MIDI indicator's panel is open.
@MainActor
@Observable
final class MIDISettingsModel {
    /// The three steps of a fit, in the order they are played.
    enum Step: Int, CaseIterable, Sendable {
        case soft, medium, loud

        var instruction: String {
            switch self {
            case .soft: "Play softly, as quietly as you ever would"
            case .medium: "Play as you usually do"
            case .loud: "Play loudly, as for a strong accent"
            }
        }
    }

    /// Notes played in each step of a fit.
    static let notesPerStep = 6
    private static let defaultsKey = "keyboardTouch"
    private static let programChangesKey = "followsProgramChanges"
    private static let secondKeyboardKey = "secondKeyboard"

    /// A second keyboard: the part it plays and the MIDI channel it sends on.
    struct SecondKeyboard: Codable, Equatable, Sendable {
        /// The part it plays, or nil when there is none and every channel plays the keys.
        var part: KeyboardPart?
        /// MIDI channel 1...16. The first keyboard is usually on 1.
        var channel = 2
    }

    /// The touch in use.
    private(set) var touch: KeyboardTouch
    /// The step being played while fitting, or nil.
    private(set) var fitting: Step?
    /// Notes played so far in the current step.
    private(set) var stepCount = 0
    /// True when a program change picks a song of the open set, or a favourite with no set.
    /// Off, the keyboard's program changes are ignored.
    var followsProgramChanges: Bool {
        didSet {
            defaults.set(followsProgramChanges, forKey: Self.programChangesKey)
            router?.setFollowsProgramChanges(followsProgramChanges)
        }
    }
    /// The second keyboard, if there is one. Its part plays from it alone, across its whole range.
    var secondKeyboard: SecondKeyboard {
        didSet {
            guard secondKeyboard != oldValue else { return }
            if let data = try? JSONEncoder().encode(secondKeyboard) { defaults.set(data, forKey: Self.secondKeyboardKey) }
            if let engine { apply(to: engine) }
        }
    }
    /// The last key's velocity as the keyboard sent it and as the sounds heard it.
    private(set) var lastKey: (raw: Int, heard: Int)?

    @ObservationIgnored private weak var router: MIDIEventRouter?
    @ObservationIgnored private weak var engine: EngineHandle?
    @ObservationIgnored private var samples: [Step: [Int]] = [:]
    @ObservationIgnored private let defaults: UserDefaults

    init(defaults: UserDefaults = .standard) {
        self.defaults = defaults
        if let data = defaults.data(forKey: Self.defaultsKey),
           var saved = try? JSONDecoder().decode(KeyboardTouch.self, from: data) {
            saved.sanitize()
            touch = saved
        } else {
            touch = KeyboardTouch()
        }
        followsProgramChanges = defaults.object(forKey: Self.programChangesKey) as? Bool ?? true
        if let data = defaults.data(forKey: Self.secondKeyboardKey),
           let saved = try? JSONDecoder().decode(SecondKeyboard.self, from: data), (1...16).contains(saved.channel) {
            secondKeyboard = saved
        } else {
            secondKeyboard = SecondKeyboard()
        }
    }

    /// Tells a new engine which channel plays which part. Called whenever one is made.
    func apply(to engine: EngineHandle) {
        self.engine = engine
        for channel in 1...16 {
            let plays = channel == secondKeyboard.channel ? secondKeyboard.part : nil
            engine.setChannelPart(channel, plays)
        }
    }

    /// Connects the router, which applies the touch to every hardware note from now on.
    func attach(_ router: MIDIEventRouter) {
        self.router = router
        router.setTouch(touch)
        router.setFollowsProgramChanges(followsProgramChanges)
    }

    /// True once the player has fitted a touch, so Yours can be chosen.
    var hasFit: Bool { touch.hasFit }

    /// Chooses a response. Yours keeps the last fit's points.
    func choose(_ kind: KeyboardTouch.Kind) {
        var next = touch
        next.kind = kind
        apply(next)
    }

    /// Starts listening to the keys: the panel is open.
    func beginListening() {
        router?.watchVelocities { [weak self] raw, heard in
            Task { @MainActor in self?.heard(raw: raw, heard: heard) }
        }
    }

    /// Stops listening and abandons a fit that was not finished.
    func endListening() {
        router?.watchVelocities(nil)
        cancelFit()
    }

    /// Starts a fit at its first step.
    func startFit() {
        samples = [:]
        stepCount = 0
        fitting = .soft
    }

    func cancelFit() {
        fitting = nil
        samples = [:]
        stepCount = 0
    }

    private func heard(raw: Int, heard: Int) {
        lastKey = (raw, heard)
        guard let step = fitting else { return }
        samples[step, default: []].append(raw)
        stepCount = samples[step]?.count ?? 0
        guard stepCount >= Self.notesPerStep else { return }
        stepCount = 0
        if let next = Step(rawValue: step.rawValue + 1) {
            fitting = next
            return
        }
        fitting = nil
        if let fitted = KeyboardTouch.fitted(soft: samples[.soft] ?? [], medium: samples[.medium] ?? [],
                                              loud: samples[.loud] ?? []) {
            apply(fitted)
        }
        samples = [:]
    }

    private func apply(_ value: KeyboardTouch) {
        touch = value
        router?.setTouch(value)
        if let data = try? JSONEncoder().encode(value) { defaults.set(data, forKey: Self.defaultsKey) }
    }
}
