import DreamKit
import PianoEngine
import XCTest
@testable import Horizon

/// Every control of Horizon, driven through the calls its views make (`HorizonModel` and
/// `DreamModel`), on a real engine whose output is rendered here. A control that should change
/// the sound is heard to: the same piece is rendered with and without it, and the two must differ,
/// while two renders with the same choices must be identical (so a difference is the control's).
@MainActor
final class HorizonControlsTests: XCTestCase {
    private static let sampleRate = 48_000.0
    private static let block: Int32 = 512

    /// A model on its own engine, played by rendering blocks and polling as the app does.
    @MainActor private final class Rig {
        let model: HorizonModel
        let engine: EngineHandle
        private var left = [Float](repeating: 0, count: Int(HorizonControlsTests.block))
        private var right = [Float](repeating: 0, count: Int(HorizonControlsTests.block))

        @MainActor init() {
            model = HorizonModel()
            engine = EngineHandle(sampleRate: HorizonControlsTests.sampleRate, maxBlockFrames: HorizonControlsTests.block)!
            model.use(engine)
        }

        /// Renders `seconds`, polling every few blocks; returns both ears.
        @MainActor func render(_ seconds: Double) -> (left: [Float], right: [Float]) {
            var outLeft: [Float] = [], outRight: [Float] = []
            let blocks = Int(seconds * HorizonControlsTests.sampleRate) / Int(HorizonControlsTests.block)
            outLeft.reserveCapacity(blocks * Int(HorizonControlsTests.block))
            outRight.reserveCapacity(blocks * Int(HorizonControlsTests.block))
            for index in 0..<blocks {
                hk_engine_render(engine.pointer, &left, &right, HorizonControlsTests.block)
                outLeft.append(contentsOf: left)
                outRight.append(contentsOf: right)
                if index % 3 == 0 { model.poll() }
            }
            model.poll()
            return (outLeft, outRight)
        }

        /// Presses Play and waits for the parts to be built, as the app's Play does.
        @MainActor func play() async {
            model.dream.togglePlay()
            for _ in 0..<2000 where model.dream.isStarting { try? await Task.sleep(for: .milliseconds(10)) }
            await settle()
        }

        /// Waits for any model the parts are rebuilding (a new tuning, a new sound).
        @MainActor func settle() async {
            for _ in 0..<2000 where engine.status().rebuilding { try? await Task.sleep(for: .milliseconds(10)) }
        }
    }

    /// The same piece every time: a mood, a fixed seed and plain settings, before any control moves.
    private func rig(mood name: String) -> Rig {
        let rig = Rig()
        let dream = rig.model.dream
        if let mood = dream.moods.first(where: { $0.name == name }), mood.index != dream.saved.mood { dream.choose(mood: mood.index) }
        dream.restoreSettings({
            var saved = dream.saved
            saved.key = 0
            saved.density = 0.6
            saved.minutes = 0
            saved.seed = 7
            saved.tuning = .concert
            saved.beat = .off
            saved.scale = 0
            return saved
        }())
        rig.model.poll()
        return rig
    }

    /// Renders `seconds` of a mood's piece after `change`, the sound only (ears summed), skipping the first second.
    private func sound(mood: String, seconds: Double = 10, change: (Rig) -> Void = { _ in }) async -> [Float] {
        let rig = rig(mood: mood)
        change(rig)
        rig.model.poll()
        await rig.play()
        let out = rig.render(seconds)
        rig.model.dream.stop()
        _ = rig.render(0.1)
        let skip = Int(Self.sampleRate)
        return zip(out.left, out.right).dropFirst(skip).map { $0 + $1 }
    }

    private func rms(_ x: [Float]) -> Double {
        guard !x.isEmpty else { return 0 }
        return (x.reduce(0.0) { $0 + Double($1) * Double($1) } / Double(x.count)).squareRoot()
    }

    /// How loud the difference between two renders is, in dB under the first; -inf when identical.
    private func differenceDB(_ a: [Float], _ b: [Float]) -> Double {
        let count = min(a.count, b.count)
        let diff = (0..<count).map { a[$0] - b[$0] }
        let level = rms(Array(a.prefix(count)))
        let d = rms(diff)
        return d == 0 ? -.infinity : 20 * log10(d / max(level, 1e-12))
    }

    // MARK: - The method itself

    func testTheSameChoicesRenderTheSameSound() async {
        let a = await sound(mood: "Yaman")
        let b = await sound(mood: "Yaman")
        XCTAssertGreaterThan(rms(a), 1e-4, "a dream is heard")
        XCTAssertEqual(differenceDB(a, b), -.infinity, "two renders of the same piece must be identical")
    }

    // MARK: - Play, fade, stop

    func testPlayFadesOutAndStops() async {
        let rig = rig(mood: "Drift")
        XCTAssertFalse(rig.model.dream.isPlaying)
        await rig.play()
        let playing = rig.render(4)
        XCTAssertTrue(rig.model.dream.isPlaying)
        XCTAssertGreaterThan(rms(playing.left), 1e-4)
        rig.model.dream.togglePlay()  // Fade
        _ = rig.render(1)
        XCTAssertTrue(rig.model.dream.isEnding)
        _ = rig.render(Double(DreamModel.fadeSeconds) + 1)
        XCTAssertFalse(rig.model.dream.isPlaying, "it stops at the end of the fade")
    }

    func testPressingAgainWhileFadingStopsAtOnce() async {
        let rig = rig(mood: "Drift")
        await rig.play()
        _ = rig.render(3)
        rig.model.dream.togglePlay()
        _ = rig.render(0.5)
        rig.model.dream.togglePlay()
        _ = rig.render(0.5)
        XCTAssertFalse(rig.model.dream.isPlaying)
    }

    // MARK: - Sessions

    func testASessionSetsItsMoodsLengthAndDensity() {
        let rig = rig(mood: "Drift")
        for session in Session.allCases {
            rig.model.choose(session)
            XCTAssertEqual(rig.model.session, session)
            let offered = rig.model.moods(for: session)
            XCTAssertEqual(offered.count, session.moodNames.count, "every mood a session names exists: \(session)")
            XCTAssertTrue(offered.contains { $0.index == rig.model.dream.saved.mood }, "\(session) plays one of its moods")
            XCTAssertEqual(rig.model.dream.saved.minutes, session.timers.first)
            XCTAssertEqual(rig.model.dream.saved.density, session.density, accuracy: 1e-6)
        }
    }

    func testAMoodChosenOutsideTheSessionSurvivesARelaunch() throws {
        let defaults = UserDefaults.standard
        let keys = ["session", "dreamSettings"]
        let before = keys.map { defaults.object(forKey: $0) }
        defer { for (key, value) in zip(keys, before) { defaults.set(value, forKey: key) } }

        // Teental Kafi chosen from the traditions while in the Sleep session, which does not offer it.
        let first = HorizonModel()
        first.choose(.sleep)
        let kafi = try XCTUnwrap(first.dream.moods.first { $0.name == "Teental Kafi" })
        XCTAssertFalse(first.moods(for: .sleep).contains { $0.index == kafi.index })
        first.dream.choose(mood: kafi.index)

        let relaunched = HorizonModel()
        XCTAssertEqual(relaunched.session, .sleep)
        XCTAssertEqual(relaunched.dream.saved.mood, kafi.index, "a relaunch keeps the mood chosen")

        // The first launch, with nothing saved, plays the session's first mood.
        defaults.removeObject(forKey: "dreamSettings")
        let fresh = HorizonModel()
        XCTAssertEqual(fresh.dream.saved.mood, fresh.moods(for: .sleep).first?.index)
    }

    // MARK: - Controls that change the sound

    func testEachControlChangesTheSound() async {
        let base = await sound(mood: "Drift")
        let changes: [(String, (Rig) -> Void)] = [
            ("mood", { $0.model.dream.choose(mood: $0.model.dream.moods.first { $0.name == "Ocean" }!.index) }),
            ("key", { $0.model.dream.choose(key: 5) }),
            ("density", { $0.model.dream.setDensity(0.1) }),
            ("tuning", { $0.model.dream.setTuning(.verdi) }),
            ("binaural beat", { $0.model.dream.setBeat(.alpha) }),
            ("scale", { $0.model.dream.setScale($0.model.dream.scales.first { $0.name == "Phrygian" }!.index) }),
            ("new piece", { $0.model.dream.newPiece() }),
            ("session", { $0.model.choose(.sleep) }),
        ]
        for (name, change) in changes {
            let changed = await sound(mood: "Drift", change: change)
            XCTAssertGreaterThan(rms(changed), 1e-4, "\(name): still heard")
            XCTAssertGreaterThan(differenceDB(base, changed), -40, "\(name) must change the sound")
        }
    }

    func testTheTuningIsSetOnTheDreamsParts() async {
        let rig = rig(mood: "Drift")
        rig.model.dream.setTuning(.verdi)
        await rig.play()
        _ = rig.render(1)
        let a4 = hk_engine_get_part_param(rig.engine.pointer, HK_PART_BAND_GUITAR, hk_param_find("tuning_a4"))
        XCTAssertEqual(a4, 432, accuracy: 0.01)
    }

    func testAWorldMoodTunesItsPartsOnHomeAndFollowsTheKey() async {
        let rig = rig(mood: "Rast")
        rig.model.dream.choose(key: 2)
        await rig.play()
        _ = rig.render(1)
        let temperament = hk_param_find("temperament"), key = hk_param_find("temperament_key")
        XCTAssertEqual(hk_engine_get_part_param(rig.engine.pointer, HK_PART_BAND_GUITAR, temperament), 7)
        XCTAssertEqual(hk_engine_get_part_param(rig.engine.pointer, HK_PART_BAND_GUITAR, key), 2)
        rig.model.dream.choose(key: 9)
        XCTAssertEqual(hk_engine_get_part_param(rig.engine.pointer, HK_PART_BAND_GUITAR, key), 9)
    }

    func testAKeyChangedWhilePlayingArrivesWithTheNextChord() async {
        let rig = rig(mood: "Drift")
        await rig.play()
        _ = rig.render(2)
        XCTAssertEqual(rig.model.dream.home, 0)
        rig.model.dream.choose(key: 7)
        _ = rig.render(75)
        XCTAssertEqual(rig.model.dream.home, 7)
    }

    func testAScaleChosenWhilePlayingArrivesWithTheNextChord() async {
        let rig = rig(mood: "Drift")
        await rig.play()
        _ = rig.render(2)
        let blues = rig.model.dream.scales.first { $0.name == "Blues" }!
        rig.model.dream.setScale(blues.index)
        _ = rig.render(75)
        XCTAssertEqual(rig.model.dream.scaleNotes, blues.notes, "the scale playing is the blues on C")
        XCTAssertEqual(rig.model.dream.scale?.name, "Blues")
    }

    func testTheLengthEndsItInsideItsTime() async {
        let rig = rig(mood: "Drift")
        rig.model.dream.setMinutes(1)
        await rig.play()
        _ = rig.render(50)
        XCTAssertTrue(rig.model.dream.isPlaying)
        XCTAssertNotNil(rig.model.dream.remainingSeconds)
        _ = rig.render(12)
        XCTAssertFalse(rig.model.dream.isPlaying, "a one-minute session is over after a minute")
    }

    func testABinauralBeatPutsADifferentToneInEachEar() async {
        let off = await sound(mood: "Drift")
        let on = await sound(mood: "Drift") { $0.model.dream.setBeat(.theta) }
        XCTAssertGreaterThan(differenceDB(off, on), -40)
    }

    // MARK: - What the screens read

    func testTheFlowViewReadsTheSound() async {
        let rig = rig(mood: "Yaman")
        await rig.play()
        _ = rig.render(5)
        var scope = [Float](repeating: 0, count: 1024)
        let read = rig.model.readScope(into: &scope)
        XCTAssertGreaterThan(read, 0)
        XCTAssertGreaterThan(rms(Array(scope.prefix(read))), 1e-5, "the Flow view moves with the sound")
    }

    func testTheCircleAndComingUpShowWhatPlays() async {
        let rig = rig(mood: "Yaman")
        await rig.play()
        _ = rig.render(20)
        let dream = rig.model.dream
        XCTAssertFalse(dream.events.isEmpty, "the forecast reaches the app")
        XCTAssertNotEqual(dream.scaleNotes, 0)
        XCTAssertFalse(dream.nowPlaying.chord.isEmpty, "the drone is shown")
        XCTAssertFalse(dream.nowPlaying.phrase.isEmpty && dream.nowPlaying.phraseNext.isEmpty, "the melody is shown")
    }

    func testTheScaleScreenShowsTrueCents() {
        let rig = rig(mood: "Rast")
        let degrees = rig.model.dream.degrees
        XCTAssertEqual(degrees.map(\.cents), [0, 200, 350, 500, 700, 900, 1050])
        XCTAssertEqual(degrees[6].downCents, 1000, "the seventh falls to a full flat coming down")
        XCTAssertEqual(NoteName.tuned(home: 0, cents: 350), "E ½♭")
        XCTAssertEqual(NoteName.tuned(home: 5, cents: 1050), "E ½♭")
        XCTAssertEqual(NoteName.tuned(home: 0, cents: 386.3), "E -14¢")
        XCTAssertEqual(NoteName.tuned(home: 0, cents: 700), "G")
    }

    func testChooseOffersEveryMoodByTraditionAndRagasByTheHour() {
        let rig = rig(mood: "Drift")
        let moods = rig.model.dream.moods
        for mood in moods {
            XCTAssertTrue(Tradition.all.contains { $0.id == mood.tradition }, "\(mood.name) has a tradition on the Choose screen")
        }
        let yaman = moods.first { $0.name == "Yaman" }!
        var evening = DateComponents()
        evening.hour = 19
        XCTAssertTrue(RagaTime.suits(yaman, at: Calendar.current.date(from: evening)!))
        var morning = DateComponents()
        morning.hour = 8
        XCTAssertFalse(RagaTime.suits(yaman, at: Calendar.current.date(from: morning)!))
    }
}
