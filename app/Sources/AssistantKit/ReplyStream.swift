import Foundation

/// One line of a streamed reply (server-sent events), as OpenRouter sends them: each event a
/// single `data:` line holding a JSON chunk, `: OPENROUTER PROCESSING` comments to keep the
/// connection alive while a model thinks, and `data: [DONE]` at the end.
public enum StreamLine: Equatable, Sendable {
    case data(String)
    case done
    /// A comment, a blank line, or a field this client does not use (`event:`, `id:`, `retry:`).
    case ignored

    public init(_ line: Substring) {
        if line.hasPrefix(":") || line.isEmpty {
            self = .ignored
        } else if line.hasPrefix("data:") {
            var payload = line.dropFirst(5)
            if payload.first == " " { payload = payload.dropFirst() }
            self = payload == "[DONE]" ? .done : .data(String(payload))
        } else {
            self = .ignored
        }
    }

    public init(_ line: String) { self.init(Substring(line)) }
}

/// One JSON chunk of a streamed reply.
struct StreamChunk: Decodable {
    struct Choice: Decodable {
        var delta: Delta?
        var finishReason: String?

        enum CodingKeys: String, CodingKey {
            case delta
            case finishReason = "finish_reason"
        }
    }

    struct Delta: Decodable {
        var content: String?
        var toolCalls: [ToolCallDelta]?
        var reasoningDetails: [JSONValue]?

        enum CodingKeys: String, CodingKey {
            case content
            case toolCalls = "tool_calls"
            case reasoningDetails = "reasoning_details"
        }
    }

    struct ToolCallDelta: Decodable {
        struct Function: Decodable {
            var name: String?
            var arguments: String?
        }

        var index: Int?
        var id: String?
        var function: Function?
    }

    var model: String?
    var choices: [Choice]?
    var usage: Usage?
    var error: APIErrorBody?
}

/// The `error` object OpenRouter sends, before a stream (as the whole body) or inside one.
struct APIErrorBody: Decodable, Sendable {
    var code: JSONValue?
    var message: String?
    var metadata: JSONValue?

    var codeNumber: Int? { code?.intValue ?? code?.stringValue.flatMap(Int.init) }

    struct Envelope: Decodable { var error: APIErrorBody }
}

/// What happened in a reply so far, for the chat panel to show as it arrives.
public enum ReplyEvent: Sendable, Equatable {
    /// More of the answer's text.
    case text(String)
    /// The model is thinking (its reasoning grew).
    case thinking
    /// The model started a tool call; its arguments are still arriving.
    case toolCallStarted(name: String)
    /// The reply is complete.
    case finished(AssistantTurn)
}

/// Puts a streamed reply back together, chunk by chunk.
///
/// Text is appended. Tool calls arrive in fragments that carry the call's `index`; the first
/// fragment of a call has its id and name, and the arguments come in pieces to be joined.
/// Reasoning arrives as `reasoning_details` items with an `index` too; pieces of the same item
/// are joined (`text`, `summary`), and fields that arrive once (`signature`, `data`, `id`,
/// `format`, `type`) are kept as they come, so the item can be sent back as the model wrote it.
public struct ReplyAssembler: Sendable {
    private var text = ""
    private var calls: [Int: (id: String, name: String, arguments: String)] = [:]
    private var callOrder: [Int] = []
    private var reasoning: [JSONValue] = []
    private(set) var finishReason: String?
    private var model: String?
    private var usage: Usage?

    public init() {}

    /// Takes one chunk's JSON and returns what it added. Throws `AssistantError.streamFailed`
    /// for an error sent inside the stream.
    public mutating func take(_ json: String) throws -> [ReplyEvent] {
        let chunk: StreamChunk
        do {
            chunk = try JSONDecoder().decode(StreamChunk.self, from: Data(json.utf8))
        } catch {
            throw AssistantError.malformedReply(String(json.prefix(200)))
        }
        if let error = chunk.error {
            throw AssistantError.streamFailed(error.message ?? "The model stopped with an error.")
        }
        if let model = chunk.model { self.model = model }
        if let usage = chunk.usage { self.usage = usage }

        var events: [ReplyEvent] = []
        for choice in chunk.choices ?? [] {
            if let reason = choice.finishReason {
                if reason == "error" { throw AssistantError.streamFailed("The model stopped with an error.") }
                finishReason = reason
            }
            guard let delta = choice.delta else { continue }
            if let content = delta.content, !content.isEmpty {
                text += content
                events.append(.text(content))
            }
            for piece in delta.toolCalls ?? [] {
                // A fragment without an index belongs to the call before it, or starts the first.
                let index = piece.index ?? (piece.id == nil ? callOrder.last ?? 0 : (callOrder.last ?? -1) + 1)
                if calls[index] == nil {
                    calls[index] = ("", "", "")
                    callOrder.append(index)
                }
                if let id = piece.id, !id.isEmpty { calls[index]?.id = id }
                if let name = piece.function?.name, !name.isEmpty {
                    // Announced once, when the name first arrives (some providers repeat it).
                    if calls[index]?.name.isEmpty ?? true { events.append(.toolCallStarted(name: name)) }
                    calls[index]?.name = name
                }
                if let arguments = piece.function?.arguments { calls[index]?.arguments += arguments }
            }
            if let details = delta.reasoningDetails, !details.isEmpty {
                for item in details { merge(reasoning: item) }
                events.append(.thinking)
            }
        }
        return events
    }

    private mutating func merge(reasoning item: JSONValue) {
        guard case .object(let incoming) = item else {
            reasoning.append(item)
            return
        }
        let index = incoming["index"]?.intValue
        let position = reasoning.lastIndex { existing in
            guard let members = existing.objectValue else { return false }
            return index != nil && members["index"]?.intValue == index
                && members["type"]?.stringValue == incoming["type"]?.stringValue
        }
        guard let position, case .object(var members) = reasoning[position] else {
            reasoning.append(item)
            return
        }
        for (key, value) in incoming {
            if (key == "text" || key == "summary"), case .string(let more) = value,
               case .string(let sofar)? = members[key] {
                members[key] = .string(sofar + more)
            } else if value != .null {
                members[key] = value
            }
        }
        reasoning[position] = .object(members)
    }

    /// The finished reply. Throws `AssistantError.truncated` when the reply ran out of tokens
    /// before saying or asking for anything.
    public func finish() throws -> AssistantTurn {
        let toolCalls = callOrder.compactMap { index -> ToolCall? in
            guard let call = calls[index], !call.name.isEmpty else { return nil }
            // A call with no arguments at all means an empty object.
            return ToolCall(id: call.id, name: call.name, arguments: call.arguments.isEmpty ? "{}" : call.arguments)
        }
        if finishReason == "length", text.isEmpty, toolCalls.isEmpty { throw AssistantError.truncated }
        let message = ChatMessage(role: .assistant,
                                  content: text.isEmpty ? nil : .text(text),
                                  toolCalls: toolCalls.isEmpty ? nil : toolCalls,
                                  reasoningDetails: reasoning.isEmpty ? nil : reasoning)
        return AssistantTurn(message: message, finishReason: finishReason, model: model, usage: usage)
    }
}

/// What can go wrong talking to the model, each with a message the chat can show as it is.
public enum AssistantError: Error, Equatable, Sendable, LocalizedError {
    case noKey
    case invalidKey
    case outOfCredits
    case rateLimited(retryAfter: Double?)
    case modelUnavailable(String)
    case rejected(status: Int, message: String)
    case streamFailed(String)
    case malformedReply(String)
    case truncated
    case network(String)

    public var errorDescription: String? {
        switch self {
        case .noKey: "Add your OpenRouter key in Settings to use the assistant."
        case .invalidKey: "OpenRouter did not accept the key. Check it in Settings."
        case .outOfCredits: "Your OpenRouter account is out of credits. Add credits at openrouter.ai and try again."
        case .rateLimited: "OpenRouter is busy. Try again in a moment."
        case .modelUnavailable(let message): "The model is unavailable just now: \(message)"
        case .rejected(_, let message): "OpenRouter refused the request: \(message)"
        case .streamFailed(let message): message
        case .malformedReply: "The reply could not be read."
        case .truncated: "The model ran out of room before answering. Try a shorter request."
        case .network(let message): "No connection to OpenRouter: \(message)"
        }
    }

    /// Worth trying again, after a pause.
    public var isRetryable: Bool {
        switch self {
        case .rateLimited, .network: true
        case .modelUnavailable: true
        default: false
        }
    }
}
