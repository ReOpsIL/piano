import XCTest
@testable import AssistantKit

/// Reading a streamed reply: the lines, the text, tool calls in fragments, reasoning, and errors.
final class ReplyStreamTests: XCTestCase {
    func testStreamLines() {
        XCTAssertEqual(StreamLine("data: {\"a\":1}"), .data("{\"a\":1}"))
        XCTAssertEqual(StreamLine("data:{\"a\":1}"), .data("{\"a\":1}"))
        XCTAssertEqual(StreamLine("data: [DONE]"), .done)
        XCTAssertEqual(StreamLine(": OPENROUTER PROCESSING"), .ignored)
        XCTAssertEqual(StreamLine(""), .ignored)
        XCTAssertEqual(StreamLine("event: message"), .ignored)
    }

    func testTextUsageAndModel() throws {
        var assembler = ReplyAssembler()
        XCTAssertEqual(try assembler.take(#"{"model":"anthropic/claude-x","choices":[{"delta":{"role":"assistant","content":"Warm"}}]}"#),
                       [.text("Warm")])
        XCTAssertEqual(try assembler.take(#"{"choices":[{"delta":{"content":"er."}}]}"#), [.text("er.")])
        _ = try assembler.take(#"{"choices":[{"delta":{},"finish_reason":"stop"}],"usage":{"prompt_tokens":1200,"completion_tokens":40,"prompt_tokens_details":{"cached_tokens":1000,"cache_write_tokens":0},"completion_tokens_details":{"reasoning_tokens":12},"cost":0.0042}}"#)
        let turn = try assembler.finish()
        XCTAssertEqual(turn.message.text, "Warmer.")
        XCTAssertNil(turn.message.toolCalls)
        XCTAssertEqual(turn.finishReason, "stop")
        XCTAssertEqual(turn.model, "anthropic/claude-x")
        XCTAssertEqual(turn.usage?.promptTokens, 1200)
        XCTAssertEqual(turn.usage?.cachedTokens, 1000)
        XCTAssertEqual(turn.usage?.reasoningTokens, 12)
        XCTAssertEqual(turn.usage?.cost ?? 0, 0.0042, accuracy: 1e-12)
    }

    func testTwoToolCallsInFragments() throws {
        var assembler = ReplyAssembler()
        let first = try assembler.take(#"{"choices":[{"delta":{"tool_calls":[{"index":0,"id":"call_a","type":"function","function":{"name":"set_parameters","arguments":""}}]}}]}"#)
        XCTAssertEqual(first, [.toolCallStarted(name: "set_parameters")])
        _ = try assembler.take(#"{"choices":[{"delta":{"tool_calls":[{"index":0,"function":{"arguments":"{\"part\":\"main\","}}]}}]}"#)
        _ = try assembler.take(#"{"choices":[{"delta":{"tool_calls":[{"index":1,"id":"call_b","function":{"name":"get_state"}}]}}]}"#)
        _ = try assembler.take(#"{"choices":[{"delta":{"tool_calls":[{"index":0,"function":{"arguments":"\"values\":[]}"}}]}}]}"#)
        // A provider repeating the name does not announce the call twice.
        XCTAssertEqual(try assembler.take(#"{"choices":[{"delta":{"tool_calls":[{"index":1,"function":{"name":"get_state"}}]}}]}"#), [])
        _ = try assembler.take(#"{"choices":[{"delta":{},"finish_reason":"tool_calls"}]}"#)

        let turn = try assembler.finish()
        XCTAssertEqual(turn.finishReason, "tool_calls")
        XCTAssertEqual(turn.toolCalls.map(\.id), ["call_a", "call_b"])
        XCTAssertEqual(turn.toolCalls[0].function.name, "set_parameters")
        XCTAssertEqual(try JSONValue.parse(turn.toolCalls[0].function.arguments),
                       .object(["part": .string("main"), "values": .array([])]))
        // No arguments at all is an empty object.
        XCTAssertEqual(turn.toolCalls[1].function.arguments, "{}")
    }

    func testReasoningIsJoinedAndKeptForSendingBack() throws {
        var assembler = ReplyAssembler()
        XCTAssertEqual(try assembler.take(#"{"choices":[{"delta":{"reasoning_details":[{"type":"reasoning.text","text":"The user wants ","format":"anthropic-claude-v1","index":0}]}}]}"#),
                       [.thinking])
        _ = try assembler.take(#"{"choices":[{"delta":{"reasoning_details":[{"type":"reasoning.text","text":"a darker tone.","index":0}]}}]}"#)
        _ = try assembler.take(#"{"choices":[{"delta":{"reasoning_details":[{"type":"reasoning.text","signature":"sig123","index":0}]}}]}"#)
        _ = try assembler.take(#"{"choices":[{"delta":{"reasoning_details":[{"type":"reasoning.encrypted","data":"opaque","index":1}]}}]}"#)
        _ = try assembler.take(#"{"choices":[{"delta":{"content":"Done."},"finish_reason":"stop"}]}"#)

        let details = try XCTUnwrap(try assembler.finish().message.reasoningDetails)
        XCTAssertEqual(details.count, 2)
        XCTAssertEqual(details[0]["text"], .string("The user wants a darker tone."))
        XCTAssertEqual(details[0]["signature"], .string("sig123"))
        XCTAssertEqual(details[0]["format"], .string("anthropic-claude-v1"))
        XCTAssertEqual(details[0]["index"], .int(0))
        XCTAssertEqual(details[1]["data"], .string("opaque"))
    }

    func testAnErrorInsideTheStreamStopsIt() {
        var assembler = ReplyAssembler()
        XCTAssertThrowsError(try assembler.take(#"{"error":{"code":502,"message":"Provider disconnected"},"choices":[{"delta":{"content":""},"finish_reason":"error"}]}"#)) {
            XCTAssertEqual($0 as? AssistantError, .streamFailed("Provider disconnected"))
        }
        var other = ReplyAssembler()
        XCTAssertThrowsError(try other.take(#"{"choices":[{"delta":{},"finish_reason":"error"}]}"#))
        var garbled = ReplyAssembler()
        XCTAssertThrowsError(try garbled.take("{not json")) {
            guard case .malformedReply = $0 as? AssistantError else { return XCTFail("\($0)") }
        }
    }

    func testRunningOutOfTokensWithNothingSaid() throws {
        var assembler = ReplyAssembler()
        _ = try assembler.take(#"{"choices":[{"delta":{"reasoning_details":[{"type":"reasoning.text","text":"hmm","index":0}]},"finish_reason":"length"}]}"#)
        XCTAssertThrowsError(try assembler.finish()) { XCTAssertEqual($0 as? AssistantError, .truncated) }
    }
}
