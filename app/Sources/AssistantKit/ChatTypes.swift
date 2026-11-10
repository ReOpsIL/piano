import Foundation

// The request and reply shapes of OpenRouter's Chat Completions endpoint
// (POST https://openrouter.ai/api/v1/chat/completions), the OpenAI-style API that works with every
// model OpenRouter offers. Keys are written out by hand, with no snake-case conversion, so nothing
// inside a `JSONValue` (a reply's reasoning, a tool schema) is ever renamed on the way through.

// MARK: Messages

/// One message of a conversation.
public struct ChatMessage: Sendable, Equatable, Codable {
    public enum Role: String, Sendable, Codable {
        case system, user, assistant, tool
    }

    public var role: Role
    public var content: MessageContent?
    /// The tools an assistant message asked for.
    public var toolCalls: [ToolCall]?
    /// On a `tool` message: the call it answers.
    public var toolCallID: String?
    /// On an assistant message: the model's reasoning, exactly as it came, to be sent back with the
    /// message so the model keeps its thinking across tool calls. Never edited or reordered.
    public var reasoningDetails: [JSONValue]?

    public init(role: Role, content: MessageContent? = nil, toolCalls: [ToolCall]? = nil,
                toolCallID: String? = nil, reasoningDetails: [JSONValue]? = nil) {
        self.role = role
        self.content = content
        self.toolCalls = toolCalls
        self.toolCallID = toolCallID
        self.reasoningDetails = reasoningDetails
    }

    public static func system(_ text: String) -> ChatMessage { ChatMessage(role: .system, content: .text(text)) }
    public static func user(_ text: String) -> ChatMessage { ChatMessage(role: .user, content: .text(text)) }

    /// The answer to one tool call.
    public static func toolResult(callID: String, _ text: String) -> ChatMessage {
        ChatMessage(role: .tool, content: .text(text), toolCallID: callID)
    }

    /// The message's text, joined if it is in parts (images left out).
    public var text: String? {
        switch content {
        case .text(let text): text
        case .parts(let parts): parts.compactMap(\.text).joined()
        case nil: nil
        }
    }

    /// A message from the player with pictures: the text first, then each image.
    public static func user(_ text: String, images: [ImageData]) -> ChatMessage {
        guard !images.isEmpty else { return .user(text) }
        return ChatMessage(role: .user, content: .parts([ContentPart(text: text)] + images.map(ContentPart.init(image:))))
    }

    enum CodingKeys: String, CodingKey {
        case role, content
        case toolCalls = "tool_calls"
        case toolCallID = "tool_call_id"
        case reasoningDetails = "reasoning_details"
    }
}

/// A message's content: plain text, or parts (text, which can carry a cache breakpoint, and images).
public enum MessageContent: Sendable, Equatable, Codable {
    case text(String)
    case parts([ContentPart])

    public init(from decoder: Decoder) throws {
        let container = try decoder.singleValueContainer()
        if let text = try? container.decode(String.self) {
            self = .text(text)
        } else {
            self = .parts(try container.decode([ContentPart].self))
        }
    }

    public func encode(to encoder: Encoder) throws {
        var container = encoder.singleValueContainer()
        switch self {
        case .text(let text): try container.encode(text)
        case .parts(let parts): try container.encode(parts)
        }
    }
}

/// A picture to send, as a data URL ("data:image/png;base64,…"). Every model that reads images
/// on OpenRouter takes them this way, in an `image_url` part.
public struct ImageData: Sendable, Equatable, Codable {
    public var url: String

    public init(url: String) { self.url = url }

    /// Encodes image bytes of a type such as "image/png" or "image/jpeg".
    public init(bytes: Data, mediaType: String) {
        url = "data:\(mediaType);base64,\(bytes.base64EncodedString())"
    }
}

/// A part of a message: text, or an image.
public struct ContentPart: Sendable, Equatable, Codable {
    /// "text" or "image_url".
    public var type = "text"
    public var text: String?
    public var image: ImageData?
    /// Marks the end of a prefix to cache: everything up to and including this part.
    public var cacheControl: CacheControl?

    public init(text: String, cacheControl: CacheControl? = nil) {
        self.text = text
        self.cacheControl = cacheControl
    }

    public init(image: ImageData) {
        type = "image_url"
        self.image = image
    }

    enum CodingKeys: String, CodingKey {
        case type, text
        case image = "image_url"
        case cacheControl = "cache_control"
    }
}

/// A prompt cache breakpoint. Five minutes by default; `ttl: "1h"` keeps it an hour, at a higher
/// price to write.
public struct CacheControl: Sendable, Equatable, Codable {
    public var type = "ephemeral"
    public var ttl: String?

    public init(ttl: String? = nil) { self.ttl = ttl }

    public static let ephemeral = CacheControl()
}

// MARK: Tools

/// A tool the model may call.
public struct ToolDefinition: Sendable, Equatable, Encodable {
    public struct Function: Sendable, Equatable, Encodable {
        public var name: String
        public var description: String
        /// A JSON Schema for the arguments.
        public var parameters: JSONValue
    }

    public var type = "function"
    public var function: Function

    public init(name: String, description: String, parameters: JSONValue) {
        function = Function(name: name, description: description, parameters: parameters)
    }
}

/// A call the model made to a tool.
public struct ToolCall: Sendable, Equatable, Codable {
    public struct Function: Sendable, Equatable, Codable {
        public var name: String
        /// The arguments as JSON text, as the model wrote them. Parse with `JSONValue.parse`, and
        /// check them against the tool's schema before acting: nothing upstream has.
        public var arguments: String

        public init(name: String, arguments: String) {
            self.name = name
            self.arguments = arguments
        }
    }

    public var id: String
    public var type = "function"
    public var function: Function

    public init(id: String, name: String, arguments: String) {
        self.id = id
        function = Function(name: name, arguments: arguments)
    }
}

// MARK: Request

/// One request for a reply.
public struct ChatRequest: Sendable, Encodable {
    /// How hard the model thinks before answering.
    public struct Reasoning: Sendable, Encodable {
        /// "minimal", "low", "medium", "high", "xhigh" or "max".
        public var effort: String?
        /// True leaves the reasoning out of the reply (it still happens, and is still billed).
        public var exclude: Bool?

        public init(effort: String? = nil, exclude: Bool? = nil) {
            self.effort = effort
            self.exclude = exclude
        }
    }

    /// Which providers OpenRouter may send the request to.
    public struct Provider: Sendable, Encodable {
        /// "deny" keeps the request away from providers that store or train on data.
        public var dataCollection: String?

        public init(dataCollection: String? = nil) { self.dataCollection = dataCollection }

        enum CodingKeys: String, CodingKey { case dataCollection = "data_collection" }
    }

    public var model: String
    /// Models to fall back on, in order, if the first cannot answer.
    public var fallbackModels: [String] = []
    public var messages: [ChatMessage]
    public var tools: [ToolDefinition] = []
    public var maxTokens: Int?
    public var reasoning: Reasoning?
    /// Keeps a conversation on one provider, so its prompt cache is found again.
    public var sessionID: String?
    public var provider: Provider?
    /// Caches the whole request up to its last message (for providers that offer it, Anthropic's
    /// among them), on top of any breakpoints in the messages.
    public var cacheControl: CacheControl?

    public init(model: String, messages: [ChatMessage]) {
        self.model = model
        self.messages = messages
    }

    enum CodingKeys: String, CodingKey {
        case model, models, messages, tools, stream, reasoning, provider
        case toolChoice = "tool_choice"
        case maxTokens = "max_tokens"
        case sessionID = "session_id"
        case cacheControl = "cache_control"
    }

    public func encode(to encoder: Encoder) throws {
        var container = encoder.container(keyedBy: CodingKeys.self)
        try container.encode(model, forKey: .model)
        if !fallbackModels.isEmpty { try container.encode([model] + fallbackModels, forKey: .models) }
        try container.encode(messages, forKey: .messages)
        if !tools.isEmpty {
            try container.encode(tools, forKey: .tools)
            try container.encode("auto", forKey: .toolChoice)
        }
        try container.encode(true, forKey: .stream)
        try container.encodeIfPresent(maxTokens, forKey: .maxTokens)
        try container.encodeIfPresent(reasoning, forKey: .reasoning)
        try container.encodeIfPresent(sessionID, forKey: .sessionID)
        try container.encodeIfPresent(provider, forKey: .provider)
        try container.encodeIfPresent(cacheControl, forKey: .cacheControl)
    }
}

// MARK: Reply

/// What a reply cost.
public struct Usage: Sendable, Equatable, Codable {
    public var promptTokens = 0
    public var completionTokens = 0
    /// Prompt tokens read from the cache: zero on every turn means the cache is not working.
    public var cachedTokens = 0
    public var cacheWriteTokens = 0
    public var reasoningTokens = 0
    /// OpenRouter credits (US dollars when bought with dollars).
    public var cost: Double?

    public init() {}

    enum CodingKeys: String, CodingKey {
        case cost
        case promptTokens = "prompt_tokens"
        case completionTokens = "completion_tokens"
        case promptDetails = "prompt_tokens_details"
        case completionDetails = "completion_tokens_details"
    }

    enum PromptKeys: String, CodingKey {
        case cachedTokens = "cached_tokens"
        case cacheWriteTokens = "cache_write_tokens"
    }

    enum CompletionKeys: String, CodingKey {
        case reasoningTokens = "reasoning_tokens"
    }

    public init(from decoder: Decoder) throws {
        let container = try decoder.container(keyedBy: CodingKeys.self)
        promptTokens = try container.decodeIfPresent(Int.self, forKey: .promptTokens) ?? 0
        completionTokens = try container.decodeIfPresent(Int.self, forKey: .completionTokens) ?? 0
        cost = try container.decodeIfPresent(Double.self, forKey: .cost)
        if let details = try? container.nestedContainer(keyedBy: PromptKeys.self, forKey: .promptDetails) {
            cachedTokens = try details.decodeIfPresent(Int.self, forKey: .cachedTokens) ?? 0
            cacheWriteTokens = try details.decodeIfPresent(Int.self, forKey: .cacheWriteTokens) ?? 0
        }
        if let details = try? container.nestedContainer(keyedBy: CompletionKeys.self, forKey: .completionDetails) {
            reasoningTokens = try details.decodeIfPresent(Int.self, forKey: .reasoningTokens) ?? 0
        }
    }

    /// Writes the same shape it reads, so a saved conversation keeps its running totals.
    public func encode(to encoder: Encoder) throws {
        var container = encoder.container(keyedBy: CodingKeys.self)
        try container.encode(promptTokens, forKey: .promptTokens)
        try container.encode(completionTokens, forKey: .completionTokens)
        try container.encodeIfPresent(cost, forKey: .cost)
        var prompt = container.nestedContainer(keyedBy: PromptKeys.self, forKey: .promptDetails)
        try prompt.encode(cachedTokens, forKey: .cachedTokens)
        try prompt.encode(cacheWriteTokens, forKey: .cacheWriteTokens)
        var completion = container.nestedContainer(keyedBy: CompletionKeys.self, forKey: .completionDetails)
        try completion.encode(reasoningTokens, forKey: .reasoningTokens)
    }

    /// Adds another reply's usage, for a conversation's running total.
    public mutating func add(_ other: Usage) {
        promptTokens += other.promptTokens
        completionTokens += other.completionTokens
        cachedTokens += other.cachedTokens
        cacheWriteTokens += other.cacheWriteTokens
        reasoningTokens += other.reasoningTokens
        if let more = other.cost { cost = (cost ?? 0) + more }
    }
}

/// A finished reply.
public struct AssistantTurn: Sendable, Equatable {
    /// The assistant message, ready to append to the conversation as it is.
    public var message: ChatMessage
    /// "stop", "tool_calls", "length", "content_filter", or another the provider sends.
    public var finishReason: String?
    /// The model that answered, which may be a fallback.
    public var model: String?
    public var usage: Usage?

    public var toolCalls: [ToolCall] { message.toolCalls ?? [] }
}

/// A model on offer.
public struct ModelInfo: Sendable, Equatable, Decodable, Identifiable {
    public var id: String
    public var name: String
    /// When it was added, in seconds since 1970: the larger, the newer.
    public var created: Int?
    public var contextLength: Int?
    /// Price per token in US dollars, as OpenRouter lists it.
    public var promptPrice: Double?
    public var completionPrice: Double?
    public var supportedParameters: [String]
    /// What it reads and writes: "text", "image", "file", "audio", "video". Empty when not listed.
    public var inputModalities: [String] = []
    public var outputModalities: [String] = []

    enum CodingKeys: String, CodingKey {
        case id, name, pricing, created, architecture
        case contextLength = "context_length"
        case supportedParameters = "supported_parameters"
    }

    enum PricingKeys: String, CodingKey { case prompt, completion }

    enum ArchitectureKeys: String, CodingKey {
        case inputModalities = "input_modalities"
        case outputModalities = "output_modalities"
    }

    public init(from decoder: Decoder) throws {
        let container = try decoder.container(keyedBy: CodingKeys.self)
        id = try container.decode(String.self, forKey: .id)
        name = try container.decodeIfPresent(String.self, forKey: .name) ?? id
        created = try container.decodeIfPresent(Int.self, forKey: .created)
        contextLength = try container.decodeIfPresent(Int.self, forKey: .contextLength)
        supportedParameters = try container.decodeIfPresent([String].self, forKey: .supportedParameters) ?? []
        if let pricing = try? container.nestedContainer(keyedBy: PricingKeys.self, forKey: .pricing) {
            // Prices come as strings.
            promptPrice = (try? pricing.decode(String.self, forKey: .prompt)).flatMap(Double.init)
            completionPrice = (try? pricing.decode(String.self, forKey: .completion)).flatMap(Double.init)
        }
        if let architecture = try? container.nestedContainer(keyedBy: ArchitectureKeys.self, forKey: .architecture) {
            inputModalities = (try? architecture.decodeIfPresent([String].self, forKey: .inputModalities)) ?? []
            outputModalities = (try? architecture.decodeIfPresent([String].self, forKey: .outputModalities)) ?? []
        }
    }

    public var supportsTools: Bool { supportedParameters.contains("tools") }

    /// The company behind it, from its id: "anthropic" for "anthropic/claude-opus-5.5".
    public var vendorID: String { id.split(separator: "/").first.map(String.init) ?? id }

    /// The company's name as OpenRouter writes it before the colon ("Anthropic: Claude …"),
    /// else its id.
    public var vendorName: String {
        if let colon = name.range(of: ": ") { return String(name[..<colon.lowerBound]) }
        return vendorID
    }

    /// The input price in US dollars per million tokens, when it is known. Routers that pick a
    /// model per request list a negative price, which means "it depends".
    public var promptPricePerMillion: Double? {
        guard let promptPrice, promptPrice >= 0 else { return nil }
        return promptPrice * 1_000_000
    }

    /// Costs nothing to ask or to answer.
    public var isFree: Bool { promptPrice == 0 && completionPrice == 0 }

    /// Writes only text, and reads nothing but text, images and files. Models built for audio or
    /// video, or that make pictures or sound, are of no use to the assistant. A model that does
    /// not list its modalities is given the benefit of the doubt.
    public var isTextModel: Bool {
        outputModalities.allSatisfy { $0 == "text" }
            && !inputModalities.contains { $0 == "audio" || $0 == "video" }
    }
}
