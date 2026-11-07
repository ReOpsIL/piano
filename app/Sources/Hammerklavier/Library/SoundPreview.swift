import Foundation
import Observation

/// One note of a preview phrase. Times are milliseconds from the start of the phrase.
struct PreviewNote: Equatable, Sendable {
    let start: Int
    let note: Int
    let velocity: Float
    let length: Int
}

/// The few notes a sound is shown with, chosen so each kind of sound is heard at its best: a slow
/// pad needs a long chord, a bass a low line, and a mono lead one note at a time.
enum PreviewPhrase {
    /// Sounds that take time to speak or that move by themselves: a held chord shows them.
    private static let heldTags: Set<String> = [
        "pad", "swell", "sweep", "drone", "ambient", "texture", "evolving", "particles", "hold", "arp",
    ]
    private static let heldCategories: Set<String> = ["Particles", "Arps & Motion"]
    private static let linesCategory = "Bass & Leads"
    private static let basses = "Basses"

    static func notes(for item: LibraryItem?) -> [PreviewNote] {
        guard let item else { return rising }
        return notes(category: item.category, tags: item.tags)
    }

    static func notes(category: String, tags: [String]) -> [PreviewNote] {
        if category == "Drums" { return groove }
        if category == basses { return bassLine }
        if category == linesCategory {
            return tags.contains("bass") ? bassLine : leadLine
        }
        if heldCategories.contains(category) || !heldTags.isDisjoint(with: tags) {
            return heldChord
        }
        return rising
    }

    /// A low root with a chord rising over it. The low note also sounds a split's lower part.
    static let rising: [PreviewNote] = [
        PreviewNote(start: 0, note: 48, velocity: 0.62, length: 1300),
        PreviewNote(start: 0, note: 60, velocity: 0.6, length: 1300),
        PreviewNote(start: 170, note: 64, velocity: 0.62, length: 1130),
        PreviewNote(start: 340, note: 67, velocity: 0.64, length: 960),
        PreviewNote(start: 510, note: 72, velocity: 0.7, length: 790),
    ]

    static let heldChord: [PreviewNote] = [48, 60, 64, 67].map {
        PreviewNote(start: 0, note: $0, velocity: 0.62, length: 2200)
    }

    /// A bar of plain time on kick, snare and hi-hat.
    static let groove: [PreviewNote] = stride(from: 0, to: 8, by: 1).flatMap { step -> [PreviewNote] in
        var hits = [PreviewNote(start: step * 170, note: 42, velocity: step % 2 == 0 ? 0.55 : 0.4, length: 80)]
        if step % 4 == 0 { hits.append(PreviewNote(start: step * 170, note: 36, velocity: 0.75, length: 80)) }
        if step % 4 == 2 { hits.append(PreviewNote(start: step * 170, note: 38, velocity: 0.72, length: 80)) }
        return hits
    }

    static let bassLine: [PreviewNote] = [
        PreviewNote(start: 0, note: 36, velocity: 0.7, length: 200),
        PreviewNote(start: 240, note: 43, velocity: 0.62, length: 200),
        PreviewNote(start: 480, note: 48, velocity: 0.66, length: 200),
        PreviewNote(start: 720, note: 36, velocity: 0.72, length: 500),
    ]

    static let leadLine: [PreviewNote] = [
        PreviewNote(start: 0, note: 60, velocity: 0.62, length: 160),
        PreviewNote(start: 180, note: 64, velocity: 0.64, length: 160),
        PreviewNote(start: 360, note: 67, velocity: 0.66, length: 160),
        PreviewNote(start: 540, note: 72, velocity: 0.72, length: 650),
    ]
}

/// Plays a short phrase when a sound is chosen, so it can be heard without touching a key.
///
/// It goes through the engine like any playing, so it reaches every part of a layered patch. It
/// waits for the sound to finish building, gives way the moment you play, and stays quiet while
/// recording or looping, so it can never end up in a take. Set lists step silently.
@MainActor
@Observable
final class SoundPreview {
    private static let enabledKey = "playsPreviewNotes"

    /// Off for a gig, where a sound must not speak until you play it.
    var isEnabled: Bool {
        didSet { UserDefaults.standard.set(isEnabled, forKey: Self.enabledKey) }
    }

    @ObservationIgnored private weak var controller: EngineController?
    @ObservationIgnored private var task: Task<Void, Never>?
    @ObservationIgnored private var sounding: Set<Int> = []

    init() {
        isEnabled = UserDefaults.standard.object(forKey: Self.enabledKey) as? Bool ?? true
    }

    func attach(_ controller: EngineController) {
        self.controller = controller
    }

    /// Plays `notes` once the current sound is ready, replacing any phrase still playing.
    func play(_ notes: [PreviewNote]) {
        stop()
        guard isEnabled, let controller, controller.canPreview else { return }
        controller.watchPlayedNotes(self)
        task = Task { @MainActor [weak self] in
            await controller.soundReady()
            await self?.run(notes)
        }
    }

    /// Ends the phrase now. `note` stays down because the player has just pressed it.
    func stop(keeping note: Int? = nil) {
        task?.cancel()
        task = nil
        releaseAll(keeping: note)
    }

    private func run(_ notes: [PreviewNote]) async {
        struct Step {
            let time: Int
            let note: Int
            let velocity: Float?
        }
        let steps = notes.flatMap {
            [Step(time: $0.start, note: $0.note, velocity: $0.velocity),
             Step(time: $0.start + $0.length, note: $0.note, velocity: nil)]
        }.sorted { $0.time < $1.time }

        let clock = ContinuousClock()
        let start = clock.now
        for step in steps {
            try? await clock.sleep(until: start + .milliseconds(step.time))
            guard !Task.isCancelled, let controller else { return }
            if let velocity = step.velocity {
                sounding.insert(step.note)
                controller.currentEngine?.noteOn(step.note, velocity: velocity)
            } else {
                sounding.remove(step.note)
                controller.currentEngine?.noteOff(step.note)
            }
        }
        task = nil
        controller?.watchPlayedNotes(nil)
        controller?.endHeldArpeggios()
    }

    private func releaseAll(keeping note: Int?) {
        controller?.watchPlayedNotes(nil)
        for held in sounding where held != note {
            controller?.currentEngine?.noteOff(held)
        }
        sounding = []
    }
}
