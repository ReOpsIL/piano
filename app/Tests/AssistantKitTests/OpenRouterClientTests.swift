import XCTest
@testable import AssistantKit

/// The requests sent, the errors mapped, and whole replies through a fake server.
final class OpenRouterClientTests: XCTestCase {
    override func setUp() {
        super.setUp()
        FakeServer.reset()
    }

    // MARK: Requests

    private func encoded(_ request: ChatRequest) throws -> [String: JSONValue] {
        let data = try APIJSON.encoder().encode(request)
        return try XCTUnwrap(try JSONDecoder().decode(JSONValue.self, from: data).objectValue)
    }

    func testARequestWithToolsCacheAndFallback() throws {
        var request = ChatRequest(model: "anthropic/claude-opus", messages: [
            ChatMessage(role: .system, content: .parts([ContentPart(text: "You design sounds.", cacheControl: .ephemeral)])),
            .user("Warmer, please."),
        ])
        request.fallbackModels = ["anthropic/claude-sonnet"]
        request.tools = [ToolDefinition(name: "get_state", description: "What is playing.",
                                        parameters: .object(["type": .string("object"), "properties": .object([:])]))]
        request.reasoning = .init(effort: "medium")
        request.sessionID = "conversation-1"
        request.provider = .init(dataCollection: "deny")

        let body = try encoded(request)
        XCTAssertEqual(body["model"], .string("anthropic/claude-opus"))
        XCTAssertEqual(body["models"], .array([.string("anthropic/claude-opus"), .string("anthropic/claude-sonnet")]))
        XCTAssertEqual(body["stream"], .bool(true))
        XCTAssertEqual(body["tool_choice"], .string("auto"))
        XCTAssertEqual(body["reasoning"]?["effort"], .string("medium"))
        XCTAssertEqual(body["session_id"], .string("conversation-1"))
        XCTAssertEqual(body["provider"]?["data_collection"], .string("deny"))
        XCTAssertEqual(body["tools"]?.arrayValue?.first?["function"]?["name"], .string("get_state"))
        let system = body["messages"]?.arrayValue?.first
        XCTAssertEqual(system?["content"]?.arrayValue?.first?["cache_control"]?["type"], .string("ephemeral"))
    }

    func testAMessageWithAnImageSendsTextThenAnImageURLPart() throws {
        let image = ImageData(bytes: Data([1, 2, 3]), mediaType: "image/png")
        let body = try encoded(ChatRequest(model: "m", messages: [.user("Write this out.", images: [image])]))
        let parts = try XCTUnwrap(body["messages"]?.arrayValue?.first?["content"]?.arrayValue)
        XCTAssertEqual(parts.count, 2)
        XCTAssertEqual(parts[0]["type"], .string("text"))
        XCTAssertEqual(parts[0]["text"], .string("Write this out."))
        XCTAssertNil(parts[0]["image_url"])
        XCTAssertEqual(parts[1]["type"], .string("image_url"))
        XCTAssertEqual(parts[1]["image_url"]?["url"], .string("data:image/png;base64,AQID"))
        XCTAssertNil(parts[1]["text"])

        // A saved conversation reads back the same, and its text leaves the image out.
        let message = ChatMessage.user("Write this out.", images: [image])
        let back = try JSONDecoder().decode(ChatMessage.self, from: try APIJSON.encoder().encode(message))
        XCTAssertEqual(back, message)
        XCTAssertEqual(back.text, "Write this out.")
    }

    func testARequestWithoutToolsHasNoToolChoiceOrFallbacks() throws {
        let body = try encoded(ChatRequest(model: "m", messages: [.user("Hi")]))
        XCTAssertNil(body["tools"])
        XCTAssertNil(body["tool_choice"])
        XCTAssertNil(body["models"])
        XCTAssertEqual(body["messages"]?.arrayValue?.first?["content"], .string("Hi"))
    }

    func testTheSameRequestIsTheSameBytes() throws {
        // A prompt cache matches on exact bytes, so object keys must not move between runs.
        let schema = JSONValue.object(["type": .string("object"),
                                       "properties": .object(["b": .object(["type": .string("number")]),
                                                              "a": .object(["type": .string("string")])]),
                                       "required": .array([.string("a")])])
        var request = ChatRequest(model: "m", messages: [.user("Hi")])
        request.tools = [ToolDefinition(name: "t", description: "d", parameters: schema)]
        let first = try APIJSON.encoder().encode(request)
        for _ in 0..<20 { XCTAssertEqual(try APIJSON.encoder().encode(request), first) }
    }

    func testAHistoryGoesBackUnchanged() throws {
        // The assistant message keeps its tool calls and reasoning; the tool's answer names its call.
        let reasoning: [JSONValue] = [.object(["type": .string("reasoning.text"), "text": .string("t"),
                                               "signature": .string("s"), "index": .int(0)])]
        let assistant = ChatMessage(role: .assistant, toolCalls: [ToolCall(id: "call_1", name: "get_state", arguments: "{}")],
                                    reasoningDetails: reasoning)
        let body = try encoded(ChatRequest(model: "m", messages: [.user("Hi"), assistant,
                                                                   .toolResult(callID: "call_1", #"{"main":"Concert Grand"}"#)]))
        let messages = try XCTUnwrap(body["messages"]?.arrayValue)
        XCTAssertEqual(messages[1]["reasoning_details"], .array(reasoning))
        XCTAssertEqual(messages[1]["tool_calls"]?.arrayValue?.first?["id"], .string("call_1"))
        XCTAssertNil(messages[1]["content"])
        XCTAssertEqual(messages[2]["role"], .string("tool"))
        XCTAssertEqual(messages[2]["tool_call_id"], .string("call_1"))
        // And a message decodes back to what it was.
        let again = try JSONDecoder().decode(ChatMessage.self, from: APIJSON.encoder().encode(assistant))
        XCTAssertEqual(again, assistant)
    }

    func testIntegersStayIntegers() throws {
        let value = try JSONValue.parse(#"{"index":0,"gain":0.5}"#)
        XCTAssertEqual(value["index"], .int(0))
        XCTAssertEqual(String(decoding: try APIJSON.encoder().encode(value), as: UTF8.self), #"{"gain":0.5,"index":0}"#)
    }

    // MARK: Errors

    func testErrorsByStatus() {
        let body = { (message: String) in Data(#"{"error":{"code":0,"message":"\#(message)"}}"#.utf8) }
        XCTAssertEqual(OpenRouterClient.error(status: 401, body: body("No auth"), retryAfter: nil), .invalidKey)
        XCTAssertEqual(OpenRouterClient.error(status: 402, body: body("Add credits"), retryAfter: nil), .outOfCredits)
        let inFlight = Data(#"{"error":{"code":402,"message":"Busy","metadata":{"limit_source":"openrouter_in_flight_budget"}}}"#.utf8)
        XCTAssertEqual(OpenRouterClient.error(status: 402, body: inFlight, retryAfter: "3"), .rateLimited(retryAfter: 3))
        XCTAssertEqual(OpenRouterClient.error(status: 429, body: body("Slow down"), retryAfter: "2"), .rateLimited(retryAfter: 2))
        XCTAssertEqual(OpenRouterClient.error(status: 502, body: body("Model down"), retryAfter: nil), .modelUnavailable("Model down"))
        XCTAssertEqual(OpenRouterClient.error(status: 400, body: body("Invalid model specified"), retryAfter: nil),
                       .rejected(status: 400, message: "Invalid model specified"))
        XCTAssertTrue(AssistantError.rateLimited(retryAfter: nil).isRetryable)
        XCTAssertFalse(AssistantError.outOfCredits.isRetryable)
        XCTAssertFalse(AssistantError.invalidKey.isRetryable)
    }

    // MARK: Whole replies, through a fake server

    private func client() -> OpenRouterClient {
        let configuration = URLSessionConfiguration.ephemeral
        configuration.protocolClasses = [FakeServer.self]
        return OpenRouterClient(apiKey: "sk-or-test", session: URLSession(configuration: configuration))
    }

    private static let streamed = """
        : OPENROUTER PROCESSING

        data: {"model":"anthropic/claude-opus","choices":[{"delta":{"content":"Here "}}]}

        data: {"choices":[{"delta":{"content":"you go."}}]}

        : OPENROUTER PROCESSING

        data: {"choices":[{"delta":{},"finish_reason":"stop"}],"usage":{"prompt_tokens":10,"completion_tokens":3,"cost":0.001}}

        data: [DONE]

        """

    private func collect(_ stream: AsyncThrowingStream<ReplyEvent, Error>) async throws -> [ReplyEvent] {
        var events: [ReplyEvent] = []
        for try await event in stream { events.append(event) }
        return events
    }

    func testAReplyStreamsAndFinishes() async throws {
        FakeServer.replies = [(200, [:], Data(Self.streamed.utf8))]
        let events = try await collect(client().reply(to: ChatRequest(model: "m", messages: [.user("Hi")])))
        XCTAssertEqual(Array(events.prefix(2)), [.text("Here "), .text("you go.")])
        guard case .finished(let turn) = events.last else { return XCTFail("no finish") }
        XCTAssertEqual(turn.message.text, "Here you go.")
        XCTAssertEqual(turn.usage?.cost ?? 0, 0.001, accuracy: 1e-12)

        let sent = try XCTUnwrap(FakeServer.requests.first)
        XCTAssertEqual(sent.url?.absoluteString, "https://openrouter.ai/api/v1/chat/completions")
        XCTAssertEqual(sent.httpMethod, "POST")
        XCTAssertEqual(sent.value(forHTTPHeaderField: "Authorization"), "Bearer sk-or-test")
        XCTAssertEqual(sent.value(forHTTPHeaderField: "X-OpenRouter-Title"), "Hammerklavier")
    }

    func testABusyServerIsTriedAgain() async throws {
        FakeServer.replies = [(429, ["Retry-After": "0"], Data(#"{"error":{"code":429,"message":"Rate limited"}}"#.utf8)),
                              (200, [:], Data(Self.streamed.utf8))]
        let events = try await collect(client().reply(to: ChatRequest(model: "m", messages: [.user("Hi")])))
        XCTAssertEqual(FakeServer.requests.count, 2)
        guard case .finished = events.last else { return XCTFail("no finish") }
    }

    func testABadKeyIsNotTriedAgain() async {
        FakeServer.replies = [(401, [:], Data(#"{"error":{"code":401,"message":"No auth credentials found"}}"#.utf8))]
        do {
            _ = try await collect(client().reply(to: ChatRequest(model: "m", messages: [.user("Hi")])))
            XCTFail("should have thrown")
        } catch {
            XCTAssertEqual(error as? AssistantError, .invalidKey)
        }
        XCTAssertEqual(FakeServer.requests.count, 1)
    }

    func testAStreamCutShortIsAnError() async {
        FakeServer.replies = [(200, [:], Data("data: {\"choices\":[{\"delta\":{\"content\":\"Half\"}}]}\n\n".utf8))]
        do {
            _ = try await collect(client().reply(to: ChatRequest(model: "m", messages: [.user("Hi")])))
            XCTFail("should have thrown")
        } catch {
            guard case .network = error as? AssistantError else { return XCTFail("\(error)") }
        }
        // Text had already arrived, so it is not retried (it would be shown twice).
        XCTAssertEqual(FakeServer.requests.count, 1)
    }

    func testAKeyIsCheckedWithTheKeyEndpoint() async throws {
        FakeServer.replies = [(200, [:], Data(#"{"data":{"label":"sk-or-…"}}"#.utf8))]
        try await client().checkKey()
        XCTAssertEqual(FakeServer.requests.first?.url?.absoluteString, "https://openrouter.ai/api/v1/key")
        XCTAssertEqual(FakeServer.requests.first?.value(forHTTPHeaderField: "Authorization"), "Bearer sk-or-test")

        FakeServer.reset()
        FakeServer.replies = [(401, [:], Data(#"{"error":{"code":401,"message":"No auth credentials found"}}"#.utf8))]
        do {
            try await client().checkKey()
            XCTFail("a refused key should throw")
        } catch {
            XCTAssertEqual(error as? AssistantError, .invalidKey)
        }
    }

    func testModelsAndTheDefault() async throws {
        let list = #"""
            {"data":[
              {"id":"openai/gpt-x","name":"GPT X","created":300,"supported_parameters":["tools"],"pricing":{"prompt":"0.000001","completion":"0.000002"}},
              {"id":"anthropic/claude-opus-old","name":"Opus old","created":100,"supported_parameters":["tools","reasoning"]},
              {"id":"anthropic/claude-opus-new:batch","name":"Opus new (batch)","created":200,"supported_parameters":["tools","reasoning"]},
              {"id":"anthropic/claude-opus-new","name":"Opus new","created":200,"supported_parameters":["tools","reasoning"]},
              {"id":"some/no-tools","name":"No tools","created":400,"supported_parameters":["temperature"]}
            ]}
            """#
        FakeServer.replies = [(200, [:], Data(list.utf8))]
        let models = try await client().models()
        XCTAssertEqual(models.map(\.id), ["openai/gpt-x", "anthropic/claude-opus-old", "anthropic/claude-opus-new:batch",
                                           "anthropic/claude-opus-new"])
        XCTAssertEqual(models[0].promptPrice ?? 0, 0.000001, accuracy: 1e-15)
        XCTAssertEqual(OpenRouterClient.defaultModel(in: models)?.id, "anthropic/claude-opus-new")
        XCTAssertEqual(FakeServer.requests.first?.url?.query, "supported_parameters=tools")
    }
}

/// Answers requests with canned replies, in order, and remembers what was asked.
final class FakeServer: URLProtocol, @unchecked Sendable {
    nonisolated(unsafe) static var replies: [(Int, [String: String], Data)] = []
    nonisolated(unsafe) static var requests: [URLRequest] = []

    static func reset() {
        replies = []
        requests = []
    }

    override class func canInit(with request: URLRequest) -> Bool { true }
    override class func canonicalRequest(for request: URLRequest) -> URLRequest { request }

    override func startLoading() {
        Self.requests.append(request)
        guard let url = request.url, !Self.replies.isEmpty else {
            client?.urlProtocol(self, didFailWithError: URLError(.badServerResponse))
            return
        }
        let (status, headers, body) = Self.replies.removeFirst()
        let response = HTTPURLResponse(url: url, statusCode: status, httpVersion: "HTTP/1.1", headerFields: headers)
        if let response { client?.urlProtocol(self, didReceive: response, cacheStoragePolicy: .notAllowed) }
        client?.urlProtocol(self, didLoad: body)
        client?.urlProtocolDidFinishLoading(self)
    }

    override func stopLoading() {}
}
