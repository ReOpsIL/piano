import XCTest
@testable import AssistantKit

/// The model list's filters and orders, on models shaped as OpenRouter lists them.
final class ModelFilterTests: XCTestCase {
    private func model(_ id: String, _ name: String, prompt: String? = nil, completion: String? = nil,
                       input: [String] = ["text"], output: [String] = ["text"]) throws -> ModelInfo {
        var json: [String: Any] = ["id": id, "name": name, "supported_parameters": ["tools"],
                                   "architecture": ["input_modalities": input, "output_modalities": output]]
        if let prompt, let completion { json["pricing"] = ["prompt": prompt, "completion": completion] }
        return try JSONDecoder().decode(ModelInfo.self, from: JSONSerialization.data(withJSONObject: json))
    }

    private func models() throws -> [ModelInfo] {
        [
            try model("anthropic/claude-opus", "Anthropic: Claude Opus", prompt: "0.000005", completion: "0.000025",
                      input: ["file", "image", "text"]),
            try model("anthropic/claude-haiku", "Anthropic: Claude Haiku", prompt: "0.0000001", completion: "0.0000005"),
            try model("google/gemini", "Google: Gemini", prompt: "0.000002", completion: "0.000012",
                      input: ["audio", "image", "text", "video"]),
            try model("openai/gpt-audio", "OpenAI: GPT Audio", prompt: "0.0000025", completion: "0.00001",
                      input: ["audio", "text"], output: ["audio", "text"]),
            try model("openai/gpt-image", "OpenAI: GPT Image", prompt: "0.00001", completion: "0.00004",
                      input: ["image", "text"], output: ["image", "text"]),
            try model("liquid/lfm:free", "LiquidAI: LFM (free)", prompt: "0", completion: "0"),
            try model("openrouter/auto", "Auto Router", prompt: "-1", completion: "-1"),
        ]
    }

    func testModalitiesAreRead() throws {
        let gemini = try models()[2]
        XCTAssertEqual(gemini.inputModalities, ["audio", "image", "text", "video"])
        XCTAssertEqual(gemini.outputModalities, ["text"])
    }

    func testTextOnlyKeepsImagesAndFilesInButNotAudioOrVideo() throws {
        var filter = ModelFilter()
        XCTAssertEqual(filter.apply(to: try models()).map(\.id),
                       ["anthropic/claude-opus", "anthropic/claude-haiku", "liquid/lfm:free", "openrouter/auto"])
        filter.textOnly = false
        XCTAssertEqual(filter.apply(to: try models()).count, 7)
    }

    func testAModelWithoutModalitiesIsKept() throws {
        let json = #"{"id":"x/y","name":"X: Y","supported_parameters":["tools"]}"#
        XCTAssertTrue(try JSONDecoder().decode(ModelInfo.self, from: Data(json.utf8)).isTextModel)
    }

    func testVendors() throws {
        let all = try models()
        XCTAssertEqual(all[0].vendorID, "anthropic")
        XCTAssertEqual(all[0].vendorName, "Anthropic")
        XCTAssertEqual(all[6].vendorName, "openrouter", "no colon in the name: the id's vendor")
        let vendors = ModelFilter.vendors(in: all)
        XCTAssertEqual(vendors.map(\.name), ["Anthropic", "Google", "LiquidAI", "OpenAI", "openrouter"])
        XCTAssertEqual(vendors.first?.count, 2)

        var filter = ModelFilter()
        filter.textOnly = false
        filter.vendor = "openai"
        XCTAssertEqual(filter.apply(to: all).map(\.id), ["openai/gpt-audio", "openai/gpt-image"])
    }

    func testPriceRanges() throws {
        let all = try models()
        var filter = ModelFilter()
        filter.textOnly = false
        func ids(_ range: ModelFilter.PriceRange) -> [String] {
            filter.price = range
            return filter.apply(to: all).map(\.id)
        }
        XCTAssertEqual(ids(.free), ["liquid/lfm:free"])
        XCTAssertEqual(ids(.underOne), ["anthropic/claude-haiku", "liquid/lfm:free"])
        XCTAssertEqual(ids(.oneToFive), ["google/gemini", "openai/gpt-audio"])
        XCTAssertEqual(ids(.fiveToTwenty), ["anthropic/claude-opus", "openai/gpt-image"])
        XCTAssertEqual(ids(.overTwenty), [])
        XCTAssertFalse(ids(.underOne).contains("openrouter/auto"), "a router's price is not known")
    }

    func testSortingByPriceLeavesUnknownPricesLast() throws {
        var filter = ModelFilter()
        filter.order = .cheapestFirst
        XCTAssertEqual(filter.apply(to: try models()).map(\.id),
                       ["liquid/lfm:free", "anthropic/claude-haiku", "anthropic/claude-opus", "openrouter/auto"])
        filter.order = .dearestFirst
        XCTAssertEqual(filter.apply(to: try models()).map(\.id),
                       ["anthropic/claude-opus", "anthropic/claude-haiku", "liquid/lfm:free", "openrouter/auto"])
    }

    func testWordsCombineWithTheOtherFilters() throws {
        var filter = ModelFilter()
        filter.words = "claude"
        filter.price = .underOne
        XCTAssertEqual(filter.apply(to: try models()).map(\.id), ["anthropic/claude-haiku"])
    }

    func testUsageSurvivesBeingSaved() throws {
        let reply = #"{"prompt_tokens":1200,"completion_tokens":80,"cost":0.0123,"prompt_tokens_details":{"cached_tokens":1000,"cache_write_tokens":5},"completion_tokens_details":{"reasoning_tokens":30}}"#
        let usage = try JSONDecoder().decode(Usage.self, from: Data(reply.utf8))
        let again = try JSONDecoder().decode(Usage.self, from: JSONEncoder().encode(usage))
        XCTAssertEqual(again, usage)
        XCTAssertEqual(again.cachedTokens, 1000)
    }
}
