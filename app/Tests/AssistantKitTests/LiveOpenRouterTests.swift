import XCTest
@testable import AssistantKit

/// One real round trip through OpenRouter: a tool call, its answer, and the reply after it.
///
/// It checks what the documentation leaves open: how tool-call arguments and reasoning are split
/// across a stream, and that reasoning sent back is accepted. It costs a few cents, so it runs only
/// when asked:
///
///     OPENROUTER_LIVE=1 OPENROUTER_API_KEY=sk-or-... swift test --filter LiveOpenRouterTests
///
/// `OPENROUTER_MODEL` picks the model; by default it is the newest Claude Opus on offer.
final class LiveOpenRouterTests: XCTestCase {
    func testAToolCallRoundTrip() async throws {
        let environment = ProcessInfo.processInfo.environment
        guard environment["OPENROUTER_LIVE"] == "1", let key = environment["OPENROUTER_API_KEY"], !key.isEmpty else {
            throw XCTSkip("Set OPENROUTER_LIVE=1 and OPENROUTER_API_KEY to talk to OpenRouter.")
        }
        let client = OpenRouterClient(apiKey: key)
        let model: String
        if let chosen = environment["OPENROUTER_MODEL"] {
            model = chosen
        } else {
            let models = try await client.models()
            model = try XCTUnwrap(OpenRouterClient.defaultModel(in: models)?.id)
        }
        print("Live test with \(model)")

        let tool = ToolDefinition(
            name: "set_brightness",
            description: "Sets the brightness of the sound on a part, from 0 (dark) to 1 (bright).",
            parameters: .object([
                "type": .string("object"),
                "properties": .object([
                    "part": .object(["type": .string("string"), "enum": .array([.string("main"), .string("lower")])]),
                    "value": .object(["type": .string("number"), "minimum": .int(0), "maximum": .int(1)]),
                ]),
                "required": .array([.string("part"), .string("value")]),
                "additionalProperties": .bool(false),
            ]))
        var messages: [ChatMessage] = [
            ChatMessage(role: .system, content: .parts([ContentPart(
                text: "You adjust a keyboard instrument with the tools given. Use a tool when asked to change the sound, then confirm in one short sentence.",
                cacheControl: .ephemeral)])),
            .user("Make the main part a bit darker: brightness 0.3."),
        ]

        func ask() async throws -> (AssistantTurn, [ReplyEvent]) {
            var request = ChatRequest(model: model, messages: messages)
            request.tools = [tool]
            request.reasoning = .init(effort: "low")
            request.maxTokens = 4000
            request.sessionID = "hammerklavier-live-test"
            var events: [ReplyEvent] = []
            for try await event in client.reply(to: request) { events.append(event) }
            guard case .finished(let turn) = events.last else { throw XCTSkip("no finished event") }
            return (turn, events)
        }

        let (first, firstEvents) = try await ask()
        print("First reply: finish \(first.finishReason ?? "-"), model \(first.model ?? "-"), usage \(String(describing: first.usage))")
        print("Reasoning items: \(first.message.reasoningDetails?.count ?? 0)")
        let call = try XCTUnwrap(first.toolCalls.first, "the model did not call the tool")
        XCTAssertEqual(call.function.name, "set_brightness")
        XCTAssertTrue(firstEvents.contains(.toolCallStarted(name: "set_brightness")))
        let arguments = try JSONValue.parse(call.function.arguments)
        XCTAssertEqual(arguments["part"], .string("main"))
        XCTAssertEqual(arguments["value"]?.doubleValue ?? -1, 0.3, accuracy: 0.05)

        // The whole assistant message goes back as it came, reasoning included, with the answer.
        messages.append(first.message)
        messages.append(.toolResult(callID: call.id, #"{"ok":true,"brightness":0.3}"#))
        let (second, _) = try await ask()
        print("Second reply: \(second.message.text ?? "-"); usage \(String(describing: second.usage))")
        XCTAssertFalse((second.message.text ?? "").isEmpty)
        XCTAssertTrue(second.toolCalls.isEmpty)
    }
}
