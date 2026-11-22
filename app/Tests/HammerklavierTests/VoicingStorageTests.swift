import PianoEngine
import Voicing
import XCTest
@testable import Hammerklavier

/// A part's voicing goes to the engine and back unchanged, and travels in patch files, old ones
/// still loading.
@MainActor
final class VoicingStorageTests: XCTestCase {
    func testTheEngineDescribesEveryQuantity() {
        let quantities = EngineHandle.voicingQuantities
        XCTAssertEqual(quantities.count, 16)
        XCTAssertEqual(Set(quantities.map(\.id)).count, quantities.count, "ids are unique")
        for quantity in quantities {
            XCTAssertEqual(quantity.value(at: 0), quantity.neutral)
            XCTAssertLessThan(quantity.low, quantity.neutral)
            XCTAssertGreaterThan(quantity.high, quantity.neutral)
            XCTAssertFalse(quantity.name.isEmpty)
        }
    }

    func testAVoicingRoundTripsThroughTheEngine() throws {
        let engine = try XCTUnwrap(EngineHandle(sampleRate: 48_000, maxBlockFrames: 256))
        var voicing = PatchVoicing()
        voicing.set(VoicingCurve.edit(VoicingCurve.neutral, key: 39, to: 0.5, reach: 3), for: "hardness")
        voicing.set(VoicingCurve.edit(VoicingCurve.neutral, key: 10, to: -0.25, reach: 0), for: "tuning")
        engine.setPatchVoicing(voicing, part: .main)
        XCTAssertEqual(engine.patchVoicing(part: .main), voicing)
        XCTAssertTrue(engine.patchVoicing(part: .coupled).isNeutral, "other parts are untouched")

        // The voiced key is built with it: a quarter of -50 cents.
        let plain = try XCTUnwrap(EngineHandle(sampleRate: 48_000, maxBlockFrames: 256))
        let voiced = try XCTUnwrap(engine.describeKey(10, part: .main))
        let reference = try XCTUnwrap(plain.describeKey(10, part: .main))
        XCTAssertEqual(1200 * log2(voiced.frequency / reference.frequency), -12.5, accuracy: 0.01)

        // Giving no voicing clears it.
        engine.setPatchVoicing(nil, part: .main)
        XCTAssertTrue(engine.patchVoicing(part: .main).isNeutral)
    }

    func testPatchFilesCarryTheVoicingAndOldFilesStillLoad() throws {
        var voicing = PatchVoicing()
        voicing.set(VoicingCurve.edit(VoicingCurve.neutral, key: 50, to: 0.3, reach: 2), for: "sustain")
        let preset = UserPreset(name: "Voiced", parameters: ["hammer_hardness": 0.6],
                                parts: [PartPatch(part: .coupled, layout: PartLayout(), parameters: [:], voicing: voicing)],
                                voicing: voicing)
        let decoded = try JSONDecoder().decode(UserPreset.self, from: JSONEncoder().encode(preset))
        XCTAssertEqual(decoded.voicing, voicing)
        XCTAssertEqual(decoded.parts?.first?.voicing, voicing)

        let old = #"{"name":"Old","parameters":{"hammer_hardness":0.4}}"#.data(using: .utf8)!
        let oldPreset = try JSONDecoder().decode(UserPreset.self, from: old)
        XCTAssertNil(oldPreset.voicing)
    }
}
