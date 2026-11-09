import AssistantKit
import XCTest
@testable import Hammerklavier

/// The assistant's tools, without a network: how arguments are read, that every tool's schema is
/// well formed, and that an audition really renders and measures a sound.
@MainActor
final class AssistantToolsTests: XCTestCase {
    private let descriptors = Dictionary(uniqueKeysWithValues: ParameterDescriptor.loadAll().map { ($0.id, $0) })

    private func first(_ kind: ParameterControlKind) throws -> ParameterDescriptor {
        try XCTUnwrap(descriptors.values.sorted { $0.index < $1.index }.first { $0.kind == kind && !$0.isHidden })
    }

    func testValuesForEachKindOfKnob() throws {
        let choice = try first(.choice)
        let second = choice.choices[1]
        XCTAssertEqual(try AssistantTools.value(.string(second), for: choice), choice.minValue + 1)
        XCTAssertEqual(try AssistantTools.value(.string(second.uppercased()), for: choice), choice.minValue + 1)
        XCTAssertThrowsError(try AssistantTools.value("no such label", for: choice))

        let toggle = try first(.toggle)
        XCTAssertEqual(try AssistantTools.value(true, for: toggle), toggle.maxValue)
        XCTAssertEqual(try AssistantTools.value("off", for: toggle), toggle.minValue)

        let knob = try first(.knob)
        XCTAssertEqual(try AssistantTools.value(0.25, for: knob), 0.25)
        XCTAssertEqual(try AssistantTools.value("0.5", for: knob), 0.5)
        XCTAssertThrowsError(try AssistantTools.value("loud", for: knob))
        XCTAssertThrowsError(try AssistantTools.value(nil, for: knob))
    }

    func testKeysAndPitchClasses() throws {
        XCTAssertEqual(try AssistantTools.key("C4"), 60)
        XCTAssertEqual(try AssistantTools.key("A0"), 21)
        XCTAssertEqual(try AssistantTools.key("C8"), 108)
        XCTAssertEqual(try AssistantTools.key("F#2"), 42)
        XCTAssertEqual(try AssistantTools.key("Bb3"), 58)
        XCTAssertEqual(try AssistantTools.key("E♭5"), 75)
        XCTAssertEqual(try AssistantTools.key(59), 59)
        XCTAssertEqual(try AssistantTools.key("72"), 72)
        XCTAssertThrowsError(try AssistantTools.key("H2"))
        XCTAssertEqual(try AssistantTools.pitchClass("Bb"), 10)
        XCTAssertEqual(try AssistantTools.pitchClass("c#"), 1)
        XCTAssertEqual(try AssistantTools.pitchClass("F"), 5)
    }

    func testNearestNamesForAMistypedKnob() {
        let names = ["hammer_hardness", "hammer_mass", "string_damping", "reverb_mix"]
        XCTAssertEqual(AssistantTools.nearest("hardness_hammer", in: names).first, "hammer_hardness")
        XCTAssertTrue(AssistantTools.nearest("volume", in: names).isEmpty)
    }

    func testEveryToolSchemaIsWellFormed() throws {
        let tools = AssistantTools.definitions
        XCTAssertEqual(Set(tools.map(\.function.name)).count, tools.count, "tool names are unique")
        for tool in tools {
            let schema = tool.function.parameters
            XCTAssertEqual(schema["type"], "object", tool.function.name)
            XCTAssertEqual(schema["additionalProperties"], false, tool.function.name)
            let properties = try XCTUnwrap(schema["properties"]?.objectValue, tool.function.name)
            for required in schema["required"]?.arrayValue?.compactMap(\.stringValue) ?? [] {
                XCTAssertNotNil(properties[required], "\(tool.function.name) requires \(required)")
            }
            XCTAssertFalse(tool.function.description.isEmpty)
            XCTAssertNotNil(AssistantPanel.toolTitle(tool.function.name) != "Working…" ? true : nil,
                            "\(tool.function.name) has a status line")
        }
        // The same tools are the same bytes every time, so the prompt cache holds.
        let encoded = try APIJSON.encoder().encode(tools)
        XCTAssertEqual(try APIJSON.encoder().encode(AssistantTools.definitions), encoded)
    }

    func testAnAuditionRendersAndMeasures() throws {
        // The default sound (an acoustic piano), rendered offline as the tool does.
        let values = descriptors.values.map { ($0.index, $0.defaultValue) }
        let measurement = try XCTUnwrap(AssistantAudition.measure(values: values, drums: false))
        XCTAssertFalse(measurement.isSilent)
        XCTAssertFalse(measurement.clips)
        XCTAssertGreaterThan(measurement.brightnessHz, 100)
        XCTAssertLessThan(measurement.brightnessHz, 8000)
        XCTAssertGreaterThan(measurement.releaseSeconds, 0)

        // A brighter hammer measures brighter.
        if let hardness = descriptors["hammer_hardness"] {
            let harder = values.map { $0.0 == hardness.index ? ($0.0, hardness.maxValue) : $0 }
            let bright = try XCTUnwrap(AssistantAudition.measure(values: harder, drums: false))
            XCTAssertGreaterThan(bright.brightnessHz, measurement.brightnessHz)
        }
    }
}
