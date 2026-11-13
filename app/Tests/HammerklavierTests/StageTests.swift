import PianoEngine
import XCTest
@testable import Hammerklavier

@MainActor
final class SetListTests: XCTestCase {
    private func model() -> SetListModel {
        let folder = FileManager.default.temporaryDirectory.appendingPathComponent(UUID().uuidString)
        return SetListModel(store: PresetStore(directory: folder))
    }

    private func patch(_ name: String) -> PresetReference { PresetReference(kind: .factory, name: name) }

    private func twoSongs(_ sets: SetListModel) {
        sets.addSong(named: "One", first: patch("A"))
        sets.addPatch(patch("B"), to: sets.songs[0].id)
        sets.addSong(named: "Empty", first: nil)
        sets.addSong(named: "Two", first: patch("C"))
    }

    func testSteppingRunsThroughSongsAndSkipsEmptyOnes() {
        let sets = model()
        twoSongs(sets)
        var loaded: [String] = []
        sets.loadPatch = { loaded.append($0.name) }
        XCTAssertTrue(sets.advance(by: 1))
        XCTAssertTrue(sets.advance(by: 1))
        XCTAssertFalse(sets.advance(by: 1), "the end of the set goes nowhere")
        XCTAssertEqual(loaded, ["B", "C"])
        XCTAssertEqual(sets.song?.name, "Two")
        XCTAssertTrue(sets.advance(by: -1))
        XCTAssertEqual(sets.song?.name, "One")
    }

    func testJumpingSongsSkipsEmptyOnes() {
        let sets = model()
        twoSongs(sets)
        var loaded: [String] = []
        sets.loadPatch = { loaded.append($0.name) }
        XCTAssertTrue(sets.jumpSong(by: 1))
        XCTAssertEqual(loaded, ["C"])
        XCTAssertFalse(sets.jumpSong(by: 1))
    }

    func testAProgramChangePicksASongByItsPlaceInTheSet() {
        let sets = model()
        twoSongs(sets)
        var loaded: [String] = []
        sets.loadPatch = { loaded.append($0.name) }
        XCTAssertTrue(sets.selectSong(at: 2))
        XCTAssertEqual(sets.song?.name, "Two")
        XCTAssertFalse(sets.selectSong(at: 1), "a song with no patches is not a place to go")
        XCTAssertFalse(sets.selectSong(at: 9), "past the end does nothing")
        XCTAssertEqual(sets.song?.name, "Two")
        XCTAssertTrue(sets.selectSong(at: 0))
        XCTAssertEqual(loaded, ["C", "A"])
    }

    func testASongBringsBackItsBandOnArrivalOnly() {
        let sets = model()
        twoSongs(sets)
        let band = Data("swing in F".utf8)
        sets.setBand(band, summary: "Medium Swing · Blues · F · 132", for: sets.songs[2].id)
        var arrivals: [String] = []
        var bands: [Data] = []
        sets.onSongChange = { song in
            arrivals.append(song.name)
            if let band = song.band { bands.append(band) }
        }
        sets.advance(by: 1)  // A to B, within One
        XCTAssertEqual(arrivals, [], "a step within a song is not a new song")
        sets.advance(by: 1)  // on to Two
        XCTAssertEqual(arrivals, ["Two"])
        XCTAssertEqual(bands, [band])
        sets.selectSong(at: 0)
        XCTAssertEqual(arrivals, ["Two", "One"])
        XCTAssertEqual(bands.count, 1, "a song with no band leaves the band alone")

        sets.setBand(nil, summary: "ignored", for: sets.songs[2].id)
        XCTAssertNil(sets.songs[2].band)
        XCTAssertNil(sets.songs[2].bandSummary)
    }

    func testASongsBandIsSavedAndOlderSetsStillLoad() throws {
        let folder = FileManager.default.temporaryDirectory.appendingPathComponent(UUID().uuidString)
        let first = SetListModel(store: PresetStore(directory: folder))
        twoSongs(first)
        first.setBand(Data([7]), summary: "Bossa", for: first.songs[0].id)
        let second = SetListModel(store: PresetStore(directory: folder))
        XCTAssertEqual(second.songs[0].band, Data([7]))
        XCTAssertEqual(second.songs[0].bandSummary, "Bossa")

        let old = Data(#"{"id":"6F9619FF-8B86-D011-B42D-00C04FC964FF","name":"Old","patches":[]}"#.utf8)
        let song = try JSONDecoder().decode(SetSong.self, from: old)
        XCTAssertNil(song.band)
    }

    func testNextPatchLooksAhead() {
        let sets = model()
        twoSongs(sets)
        XCTAssertEqual(sets.nextPatch?.name, "B")
        sets.advance(by: 1)
        XCTAssertEqual(sets.nextPatch?.name, "C")
    }

    func testSetsSurviveARestart() {
        let folder = FileManager.default.temporaryDirectory.appendingPathComponent(UUID().uuidString)
        let first = SetListModel(store: PresetStore(directory: folder))
        twoSongs(first)
        let second = SetListModel(store: PresetStore(directory: folder))
        XCTAssertEqual(second.songs.map(\.name), ["One", "Empty", "Two"])
        XCTAssertEqual(second.current?.name, "My Set")
    }

    func testDeletingTheCurrentSongLeavesAValidPosition() {
        let sets = model()
        twoSongs(sets)
        sets.jumpSong(by: 1)
        sets.deleteSong(sets.songs[2].id)
        XCTAssertNotNil(sets.song)
    }
}

final class MacroTests: XCTestCase {
    /// Every default slider connects to live knobs on its own page, where its lines can be drawn.
    func testEveryDefaultMacroNamesALiveKnobOnItsPage() {
        let descriptors = Dictionary(uniqueKeysWithValues: ParameterDescriptor.loadAll().map { ($0.id, $0) })
        for instrument in Instrument.allCases {
            let banks = MacroLibrary.defaultBanks(for: instrument)
            for page in MacroLibrary.pages(for: instrument) {
                let macros = banks[page]
                XCTAssertEqual(macros.count, MacroLibrary.count, "\(instrument) \(page)")
                for macro in macros {
                    XCTAssertFalse(macro.targets.isEmpty, "\(instrument) \(page) \(macro.name) moves nothing")
                    for target in macro.targets {
                        guard let descriptor = descriptors[target.id] else {
                            XCTFail("\(macro.name) names \(target.id)")
                            continue
                        }
                        XCTAssertFalse(descriptor.requiresRebuild, "\(target.id) would rebuild a model while playing")
                        XCTAssertEqual(descriptor.kind, .knob, "\(target.id) is not a knob")
                        XCTAssertTrue(instrument.isIncluded(in: descriptor.instruments), "\(target.id) is not on \(instrument)")
                        XCTAssertEqual(ParameterPage.of(group: descriptor.group), page,
                                       "\(macro.name) on \(page) moves \(target.id), on another page")
                    }
                }
            }
        }
    }

    /// The pages with sliders: Sound and Effects & Room always, Body or Mod & Voices when the
    /// instrument has that page.
    func testMacroPages() {
        XCTAssertEqual(MacroLibrary.pages(for: .acoustic), [.sound, .body, .effects])
        XCTAssertEqual(MacroLibrary.pages(for: .synth), [.sound, .motion, .effects])
        XCTAssertEqual(MacroLibrary.pages(for: .organ), [.sound, .effects])
    }

    /// A page with no saved sliders reads as four empty ones, and a saved set survives a round trip.
    func testBanksFillInAndSetsRoundTrip() throws {
        let empty = MacroBanks(pages: [:])
        XCTAssertEqual(empty[.sound].map(\.name), ["Macro 1", "Macro 2", "Macro 3", "Macro 4"])
        var banks = MacroLibrary.defaultBanks(for: .electric)
        var bank = banks[.sound]
        bank[3] = MacroDefinition(name: "Bark", targets: [MacroTarget(id: "ep_drive", amount: -0.4)])
        banks[.sound] = bank
        let state = MacroSetState(sets: [MacroSet(name: "Gig", instrument: Instrument.electric.rawValue, banks: banks,
                                                  positions: ["Sound": [0.5, 0.7, 0.5, 0.2]])],
                                  working: [Instrument.electric.rawValue: banks],
                                  active: [Instrument.electric.rawValue: "Gig"])
        let decoded = try JSONDecoder().decode(MacroSetState.self, from: JSONEncoder().encode(state))
        XCTAssertEqual(decoded.sets, state.sets)
        XCTAssertEqual(decoded.working, state.working)
        XCTAssertEqual(decoded.active, state.active)
        XCTAssertEqual(decoded.sets.first?.banks[.sound][3].targets.first?.amount, -0.4)
    }
}

final class StepControlTests: XCTestCase {
    private func noteOn(_ note: UInt8) -> UMPParser.Message { .init(bytes: (0x90, note, 100), count: 3) }
    private func noteOff(_ note: UInt8) -> UMPParser.Message { .init(bytes: (0x80, note, 0), count: 3) }
    private func pedal(_ value: UInt8) -> UMPParser.Message { .init(bytes: (0xB0, 64, value), count: 3) }

    private final class Counter: @unchecked Sendable {
        private let lock = NSLock()
        private var value = 0
        func add() { lock.lock(); value += 1; lock.unlock() }
        var count: Int { lock.lock(); defer { lock.unlock() }; return value }
    }

    func testAStepNoteFiresOnPressOnly() {
        let router = MIDIEventRouter()
        let steps = Counter()
        router.onStep = { steps.add() }
        router.setStepControl(StepControl(note: 21))
        router.deliver(noteOn(21))
        router.deliver(noteOff(21))
        router.deliver(noteOn(60))
        XCTAssertEqual(steps.count, 1)
    }

    func testTwoQuickPedalTapsStepAndSlowPedallingDoesNot() {
        let router = MIDIEventRouter()
        let steps = Counter()
        router.onStep = { steps.add() }
        router.setStepControl(StepControl(doubleTapPedal: true))
        router.deliver(pedal(127))
        router.deliver(pedal(0))
        router.deliver(pedal(127))
        XCTAssertEqual(steps.count, 1)
        router.deliver(pedal(0))
        Thread.sleep(forTimeInterval: 0.35)
        router.deliver(pedal(127))
        XCTAssertEqual(steps.count, 1)
    }

    func testThePedalDoesNothingUnlessAskedTo() {
        let router = MIDIEventRouter()
        let steps = Counter()
        router.onStep = { steps.add() }
        router.deliver(pedal(127))
        router.deliver(pedal(0))
        router.deliver(pedal(127))
        XCTAssertEqual(steps.count, 0)
    }

    func testLearningTakesTheNextNote() {
        let router = MIDIEventRouter()
        let learned = expectation(description: "learned")
        router.learnStepControl { control in
            XCTAssertEqual(control.note, 40)
            learned.fulfill()
        }
        router.deliver(noteOn(40))
        wait(for: [learned], timeout: 1)
    }
}

final class PreviewPhraseTests: XCTestCase {
    func testEachKindOfSoundGetsItsPhrase() {
        XCTAssertEqual(PreviewPhrase.notes(for: nil), PreviewPhrase.rising)
        XCTAssertEqual(PreviewPhrase.notes(category: "Grand Pianos", tags: ["warm"]), PreviewPhrase.rising)
        XCTAssertEqual(PreviewPhrase.notes(category: "Poly Synths", tags: ["pad"]), PreviewPhrase.heldChord)
        XCTAssertEqual(PreviewPhrase.notes(category: "Particles", tags: []), PreviewPhrase.heldChord)
        XCTAssertEqual(PreviewPhrase.notes(category: "Bass & Leads", tags: ["bass"]), PreviewPhrase.bassLine)
        XCTAssertEqual(PreviewPhrase.notes(category: "Bass & Leads", tags: ["lead"]), PreviewPhrase.leadLine)
    }

    func testPhrasesAreShortAndInRange() {
        for phrase in [PreviewPhrase.rising, PreviewPhrase.heldChord, PreviewPhrase.bassLine, PreviewPhrase.leadLine] {
            let end = phrase.map { $0.start + $0.length }.max() ?? 0
            XCTAssertLessThanOrEqual(end, 2500)
            XCTAssertTrue(phrase.allSatisfy { (21...108).contains($0.note) && $0.velocity > 0 && $0.length > 0 })
        }
    }
}

@MainActor
final class ScrollStepsTests: XCTestCase {
    func testAWheelMovesOneStepPerNotch() {
        let steps = ScrollSteps()
        XCTAssertEqual(steps.take(-3, precise: false), 1)
        XCTAssertEqual(steps.take(5, precise: false), -1)
    }

    func testATrackpadBuildsUpToAStep() {
        let steps = ScrollSteps()
        XCTAssertEqual(steps.take(-20, precise: true), 0)
        XCTAssertEqual(steps.take(-20, precise: true), 1)
        XCTAssertEqual(steps.take(-44, precise: true), 2)
        XCTAssertEqual(steps.take(30, precise: true), -1)
    }

    func testResetForgetsPartTravel() {
        let steps = ScrollSteps()
        _ = steps.take(-20, precise: true)
        steps.reset()
        XCTAssertEqual(steps.take(-20, precise: true), 0)
    }
}

final class SoundRandomizerTests: XCTestCase {
    /// Repeatable rolls, so a failure can be reproduced.
    private struct Generator: RandomNumberGenerator {
        var state: UInt64
        mutating func next() -> UInt64 {
            state = state &* 6_364_136_223_846_793_005 &+ 1_442_695_040_888_963_407
            return state ^ (state >> 33)
        }
    }

    private let descriptors = ParameterDescriptor.loadAll()
    private var defaults: [Float] { descriptors.map(\.defaultValue) }

    private func roll(_ instrument: Instrument, shared: Bool = true, seed: UInt64 = 1) -> [Int: Float] {
        var generator = Generator(state: seed)
        return SoundRandomizer.roll(descriptors, base: defaults, instrument: instrument, includesShared: shared,
                                    using: &generator)
    }

    func testEveryListedControlExists() {
        let ids = Set(descriptors.map(\.id))
        XCTAssertEqual(Set(SoundRandomizer.knobs.keys).subtracting(ids), [])
        XCTAssertEqual(Set(SoundRandomizer.choices.keys).subtracting(ids), [])
    }

    func testARollMovesManyControlsOfThatInstrument() {
        for instrument in Instrument.allCases {
            let moved = roll(instrument).filter { $0.value != defaults[$0.key] }
            XCTAssertGreaterThan(moved.count, 8, "\(instrument)")
            XCTAssertTrue(moved.keys.allSatisfy { descriptors[$0].isVisible(for: instrument) })
        }
    }

    func testValuesStayInRangeAndNearTheirKnobPosition() {
        for instrument in Instrument.allCases {
            for seed in 1...50 {
                for (position, value) in roll(instrument, seed: UInt64(seed)) {
                    let descriptor = descriptors[position]
                    XCTAssertTrue((descriptor.minValue...descriptor.maxValue).contains(value))
                    guard let reach = SoundRandomizer.knobs[descriptor.id] else { continue }
                    let travel = abs(descriptor.normalized(value) - descriptor.normalized(defaults[position]))
                    XCTAssertLessThanOrEqual(travel, reach.share + 0.001, descriptor.id)
                }
            }
        }
    }

    func testLevelTuningAndPlayingToolsNeverMove() {
        let protected: Set<String> = [
            "volume", "instrument", "tuning_a4", "temperament", "tempo", "polyphony", "synth_unison",
            "synth_osc2_semitones", "arp_on", "chord_follow", "modal_type", "ep_type", "organ_type",
            "rotary_speed", "synth_filter_type", "particle_source",
        ]
        for instrument in Instrument.allCases {
            XCTAssertTrue(roll(instrument).keys.allSatisfy { !protected.contains(descriptors[$0].id) })
        }
    }

    func testARollMovesTheGuitarsOwnControls() {
        let moved = roll(.guitar).filter { $0.value != defaults[$0.key] }.map { descriptors[$0.key].id }
        XCTAssertGreaterThan(moved.filter { $0.hasPrefix("guitar_") }.count, 5)
        XCTAssertFalse(moved.contains("guitar_mic"))  // a piezo is a different instrument, not a variation
    }

    func testAnotherPartLeavesTheSharedRoomAlone() {
        XCTAssertTrue(roll(.acoustic, shared: false).keys.allSatisfy { !descriptors[$0].isShared })
    }
}

final class DemoTests: XCTestCase {
    func testEveryDemoHasItsRecording() {
        for demo in Demo.all {
            let folder = URL(fileURLWithPath: #filePath).deletingLastPathComponent().deletingLastPathComponent().deletingLastPathComponent()
            let file = folder.appendingPathComponent("Sources/Hammerklavier/Resources/Demos/\(demo.file).m4a")
            XCTAssertTrue(FileManager.default.fileExists(atPath: file.path), demo.file)
        }
    }

    func testTitlesAreUnique() {
        XCTAssertEqual(Set(Demo.all.map(\.title)).count, Demo.all.count)
    }
}

final class BandChartTextTests: XCTestCase {
    func testAFileBecomesOneChartPerBlock() {
        let parsed = BandChartText.parse("""
        First Tune
        Dm7 G7 | Cmaj7

        Second Tune
        Am | F
        C | G


        A title with no chords is left out
        """)
        XCTAssertEqual(parsed.map(\.name), ["First Tune", "Second Tune"])
        XCTAssertEqual(parsed[0].chart, "Dm7 G7 | Cmaj7")
        XCTAssertEqual(parsed[1].chart, "Am | F | C | G")
    }

    func testBarLinesAtTheEndsOfALineAddNoBars() {
        // Written as on paper, every line closed with a bar line. An empty bar inside a line is
        // meant, and stays.
        let parsed = BandChartText.parse("""
        Tune
        | Am | F |
        | C | | G |
        """)
        XCTAssertEqual(parsed.map(\.chart), ["Am | F | C | | G"])
    }
}

@MainActor
final class BandModelTests: XCTestCase {
    func testEveryChartNamesAStyleThatExists() {
        let band = BandModel()
        XCTAssertGreaterThan(band.styles.count, 30)
        XCTAssertGreaterThan(band.builtInCharts.count, 70)
        for chart in band.builtInCharts {
            XCTAssertTrue(band.styles.contains { $0.name == chart.style }, chart.name)
        }
    }

    /// While the band plays, the chord name and the fretboard read its chord as notes, root lowest,
    /// with the chart's next chord named, going round to the top at the end.
    func testThePlayingChordAndTheNextOneReachTheFretboard() async throws {
        let engine = try XCTUnwrap(EngineHandle(sampleRate: 48_000, maxBlockFrames: 256))
        let folder = FileManager.default.temporaryDirectory.appendingPathComponent(UUID().uuidString)
        try FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
        defer { try? FileManager.default.removeItem(at: folder) }
        let band = BandModel()
        band.attach(engine, directory: folder, presetIndex: { _ in nil })
        band.setCustomChart("C | F G7")
        band.setCountIn(0)
        band.setTempo(160)
        XCTAssertEqual(band.playingChord, [], "stopped, the band plays no chord")
        XCTAssertNil(band.nextChordName)

        band.togglePlay()
        for _ in 0..<3000 where band.isStarting { try await Task.sleep(for: .milliseconds(10)) }
        XCTAssertFalse(band.isStarting)

        var left = [Float](repeating: 0, count: 256), right = left
        var seen: [String] = []
        for _ in 0..<(48_000 * 4 / 256) {
            hk_engine_render(engine.pointer, &left, &right, 256)
            band.update(from: engine)
            let reading = "\(band.playingChord)>\(band.nextChordName ?? "-")"
            if !band.playingChord.isEmpty, seen.last != reading { seen.append(reading) }
        }
        band.stop()
        XCTAssertEqual(Array(seen.prefix(4)), ["[48, 52, 55]>F", "[53, 57, 60]>G7", "[55, 59, 62, 65]>C", "[48, 52, 55]>F"])
    }

    func testAKeyCycleAndAChartsOwnStyle() {
        XCTAssertEqual(BandKeyCycle.fourths.step, 5)
        XCTAssertEqual(BandKeyCycle.semitones.step, 1)
        XCTAssertEqual(BandKeyCycle.off.step, 0)
    }
}

