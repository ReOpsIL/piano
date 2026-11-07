import Foundation
import PianoEngine

/// Hearing a sound without playing it, and rolling new settings for it.
extension EngineController {
    /// How many rolls the back button remembers.
    private static let rollMemory = 20

    // MARK: Preview

    /// False while a phrase would end up in a recording or a loop, or play across the band.
    var canPreview: Bool {
        guard takeRecorder == nil, !take.isPlaying, !band.isPlaying else { return false }
        return ![HK_LOOP_ARMED, HK_LOOP_RECORDING, HK_LOOP_OVERDUBBING].contains(loop.state)
    }

    /// Plays a few notes of a library sound.
    func previewSound(_ item: LibraryItem?) {
        preview.play(PreviewPhrase.notes(for: item))
    }

    /// Waits until the sound being loaded can be heard, so a phrase does not play the old one.
    func soundReady() async {
        await partQueueDrained()
        try? await Task.sleep(for: .milliseconds(60))
        let clock = ContinuousClock()
        let limit = clock.now + .seconds(3)
        while !Task.isCancelled, clock.now < limit, currentEngine?.status().rebuilding == true {
            try? await Task.sleep(for: .milliseconds(25))
        }
    }

    /// Tells the preview when a key is played on a MIDI keyboard, while a phrase is under way.
    func watchPlayedNotes(_ preview: SoundPreview?) {
        router.watchNotes(preview.map(Self.noteWatcher))
    }

    /// Built off the main actor, because it runs on the MIDI thread.
    private nonisolated static func noteWatcher(_ preview: SoundPreview) -> @Sendable (Int) -> Void {
        { [weak preview] note in
            Task { @MainActor in preview?.stop(keeping: note) }
        }
    }

    /// A patch with Arp Hold plays on after its keys go up, which a phrase must not leave behind.
    func endHeldArpeggios() {
        guard let engine = currentEngine,
              let hold = parameters.first(where: { $0.descriptor.id == "arp_hold" })?.descriptor.index else { return }
        if KeyboardPart.allCases.contains(where: { engine.parameter(hold, part: $0) > 0.5 }) {
            engine.allNotesOff()
        }
    }

    // MARK: Roll

    /// True while there is a roll to go back from.
    var canUndoRoll: Bool { !rollHistory.isEmpty }

    /// Gives the selected part new settings, starting from its saved patch.
    func rollSound() {
        let descriptors = parameters.map(\.descriptor)
        let current = parameters.map(\.value)
        rollHistory.append(current)
        if rollHistory.count > Self.rollMemory { rollHistory.removeFirst() }

        var generator = SystemRandomNumberGenerator()
        let rolled = SoundRandomizer.roll(descriptors, base: baseline ?? current, instrument: instrument,
                                          includesShared: selectedPart == .main, using: &generator)
        for (position, value) in rolled {
            setValue(value, for: parameters[position])
        }
        previewSound(library.item(for: loadedPreset))
    }

    /// Goes back to the settings from before the last roll.
    func undoRoll() {
        guard let previous = rollHistory.popLast() else { return }
        for (parameter, value) in zip(parameters, previous) {
            setValue(value, for: parameter)
        }
        previewSound(library.item(for: loadedPreset))
    }
}
