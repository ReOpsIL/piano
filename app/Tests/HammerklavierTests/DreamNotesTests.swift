import PianoEngine
import XCTest
@testable import Hammerklavier

/// A dream's events read as notes for the chord name and the fretboard.
final class DreamNotesTests: XCTestCase {
    private func event(_ kind: hk_dream_event_kind, at: Double, length: Float, midi: Int32,
                       certainty: Float = 1, chord: UInt32 = 0) -> hk_dream_event {
        var event = hk_dream_event()
        event.kind = Int32(kind.rawValue)
        event.at = at
        event.length = length
        event.midi = midi
        event.certainty = certainty
        event.chord_notes = chord
        return event
    }

    /// E♭ major: E♭, G, B♭.
    private let eFlat: UInt32 = (1 << 3) | (1 << 7) | (1 << 10)
    /// A♭ major: A♭, C, E♭.
    private let aFlat: UInt32 = (1 << 8) | (1 << 0) | (1 << 3)

    func testAChordIsSpelledFromItsRootUp() {
        XCTAssertEqual(DreamNotes.pitches(root: 3, notes: eFlat), [51, 55, 58])
        XCTAssertEqual(DreamNotes.pitches(root: 8, notes: aFlat), [56, 60, 63])
        XCTAssertEqual(DreamNotes.pitches(root: -1, notes: eFlat), [])
        XCTAssertEqual(DreamNotes.pitches(root: 3, notes: 0), [])
        XCTAssertEqual(DreamNotes.name(root: 8, notes: aFlat), "A♭")
    }

    func testThePhraseIsTheLatestOnsetAndOnlyCertainNotesComeNext() {
        let events = [
            event(HK_DREAM_PHRASE, at: 8, length: 6, midi: 67),       // still ringing, but older
            event(HK_DREAM_PHRASE, at: 9.5, length: 3, midi: 70),     // the latest onset, two notes
            event(HK_DREAM_PHRASE, at: 9.52, length: 3, midi: 63),
            event(HK_DREAM_PHRASE, at: 5, length: 2, midi: 60),       // over
            event(HK_DREAM_PHRASE, at: 12, length: 2, midi: 72),
            event(HK_DREAM_PHRASE, at: 12.02, length: 2, midi: 75),   // the same onset: its top note
            event(HK_DREAM_PHRASE, at: 13, length: 2, midi: 74, certainty: 0.4),
            event(HK_DREAM_PHRASE, at: 14, length: 2, midi: 70),
            event(HK_DREAM_GLINT, at: 11, length: 1, midi: 96),
            event(HK_DREAM_CHORD, at: 0, length: 16, midi: 3, chord: eFlat),
            event(HK_DREAM_CHORD, at: 16, length: 16, midi: 8, chord: aFlat),
        ]
        let notes = DreamNotes.read(events: events, now: 10, chordRoot: 3, chordNotes: eFlat, upcomingCount: 5)
        XCTAssertEqual(notes.phrase, [63, 70])
        XCTAssertEqual(notes.phraseNext, [75, 70])
        XCTAssertEqual(notes.chord, [51, 55, 58])
        XCTAssertEqual(notes.nextChord, "A♭")

        let rest = DreamNotes.read(events: events, now: 15, chordRoot: 3, chordNotes: eFlat, upcomingCount: 5)
        XCTAssertEqual(rest.phrase, [70])
        let silent = DreamNotes.read(events: events, now: 16.5, chordRoot: 8, chordNotes: aFlat, upcomingCount: 5)
        XCTAssertEqual(silent.phrase, [])
        XCTAssertNil(silent.nextChord)
    }

    @MainActor
    func testTheChordDisplayNamesTheDreamUntilAKeyIsHeld() {
        let display = ChordDisplayModel()
        let none = [Bool](repeating: false, count: 88)
        display.update(held: none, sustain: false, playing: [51, 55, 58, 62], now: Date())
        XCTAssertEqual(display.chord?.name, "E♭maj7")
        // Fewer notes from the dream is a new chord, not fingers lifting.
        display.update(held: none, sustain: false, playing: [51, 55, 58], now: Date())
        XCTAssertEqual(display.chord?.name, "E♭")
        var held = none
        for note in [57, 60, 64] { held[note - HammerklavierKeys.first] = true }
        display.update(held: held, sustain: false, playing: [51, 55, 58], now: Date())
        XCTAssertEqual(display.chord?.name, "Am")
    }
}
