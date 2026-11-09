import Foundation

/// Talks to OpenRouter (https://openrouter.ai), which reaches many models through one key and one
/// API: the OpenAI-style Chat Completions endpoint, streamed.
///
/// A reply streams as `ReplyEvent`s, ending with `.finished` and the whole turn. Rate limits,
/// overloads and dropped connections are retried, but only before anything has been shown, so a
/// retried reply never repeats text. Cancelling the task that reads the stream closes the
/// connection, and OpenRouter stops billing for providers that support it.
public struct OpenRouterClient: Sendable {
    public static let defaultBaseURL = URL(string: "https://openrouter.ai/api/v1")!

    public var apiKey: String
    public var baseURL: URL
    /// Shown on the player's OpenRouter activity page, so they can tell where usage came from.
    public var appTitle = "Hammerklavier"
    public var session: URLSession
    /// Further attempts after a retryable failure, before the reply has started.
    public var maxRetries = 2

    public init(apiKey: String, baseURL: URL = OpenRouterClient.defaultBaseURL, session: URLSession = .shared) {
        self.apiKey = apiKey
        self.baseURL = baseURL
        self.session = session
    }

    // MARK: Replies

    /// Asks for a reply, streamed.
    public func reply(to request: ChatRequest) -> AsyncThrowingStream<ReplyEvent, Error> {
        AsyncThrowingStream { continuation in
            let task = Task {
                do {
                    let body = try APIJSON.encoder().encode(request)
                    var attempt = 0
                    while true {
                        var started = false
                        do {
                            let turn = try await stream(body: body) { event in
                                started = true
                                continuation.yield(event)
                            }
                            continuation.yield(.finished(turn))
                            continuation.finish()
                            return
                        } catch let error as AssistantError where error.isRetryable && !started && attempt < maxRetries {
                            attempt += 1
                            try await Task.sleep(for: .seconds(Self.backoff(for: error, attempt: attempt)))
                        }
                    }
                } catch {
                    continuation.finish(throwing: Self.normalized(error))
                }
            }
            continuation.onTermination = { _ in task.cancel() }
        }
    }

    /// One attempt: sends the request and reads the stream to its end.
    private func stream(body: Data, onEvent: (ReplyEvent) -> Void) async throws -> AssistantTurn {
        var request = urlRequest(path: "chat/completions")
        request.httpMethod = "POST"
        request.setValue("application/json", forHTTPHeaderField: "Content-Type")
        request.setValue("text/event-stream", forHTTPHeaderField: "Accept")
        request.httpBody = body

        let (bytes, response): (URLSession.AsyncBytes, URLResponse)
        do {
            (bytes, response) = try await session.bytes(for: request)
        } catch {
            throw Self.normalized(error)
        }
        guard let http = response as? HTTPURLResponse else { throw AssistantError.network("No reply from the server.") }
        guard http.statusCode == 200 else {
            var data = Data()
            for try await byte in bytes { data.append(byte) }
            throw Self.error(status: http.statusCode, body: data, retryAfter: http.value(forHTTPHeaderField: "Retry-After"))
        }

        var assembler = ReplyAssembler()
        var sawDone = false
        do {
            reading: for try await line in bytes.lines {
                switch StreamLine(line) {
                case .data(let json):
                    for event in try assembler.take(json) { onEvent(event) }
                case .done:
                    sawDone = true
                    break reading
                case .ignored:
                    continue
                }
            }
        } catch let error as AssistantError {
            throw error
        } catch {
            throw Self.normalized(error)
        }
        try Task.checkCancellation()
        if !sawDone && assembler.finishReason == nil {
            throw AssistantError.network("The connection closed before the reply finished.")
        }
        return try assembler.finish()
    }

    // MARK: Models

    /// The models that can use tools, as OpenRouter lists them.
    public func models() async throws -> [ModelInfo] {
        var components = URLComponents(url: baseURL.appendingPathComponent("models"), resolvingAgainstBaseURL: false)
        components?.queryItems = [URLQueryItem(name: "supported_parameters", value: "tools")]
        guard let url = components?.url else { throw AssistantError.network("Bad address.") }
        var request = urlRequest(url: url)
        request.httpMethod = "GET"
        let (data, response): (Data, URLResponse)
        do {
            (data, response) = try await session.data(for: request)
        } catch {
            throw Self.normalized(error)
        }
        let status = (response as? HTTPURLResponse)?.statusCode ?? 0
        guard status == 200 else {
            throw Self.error(status: status, body: data,
                             retryAfter: (response as? HTTPURLResponse)?.value(forHTTPHeaderField: "Retry-After"))
        }
        struct List: Decodable { var data: [ModelInfo] }
        do {
            return try JSONDecoder().decode(List.self, from: data).data.filter(\.supportsTools)
        } catch {
            throw AssistantError.malformedReply(String(decoding: data.prefix(200), as: UTF8.self))
        }
    }

    /// The model to start with: the newest Claude Opus on offer, else the newest Claude, else the
    /// first model listed. Variants (`:batch`, `:nitro`…) are left out: they share the model's date
    /// but are meant for other uses.
    public static func defaultModel(in models: [ModelInfo]) -> ModelInfo? {
        let newest = { (prefix: String) in
            models.filter { $0.id.hasPrefix(prefix) && !$0.id.contains(":") }.max { ($0.created ?? 0) < ($1.created ?? 0) }
        }
        return newest("anthropic/claude-opus") ?? newest("anthropic/claude") ?? models.first
    }

    /// Checks a key with OpenRouter's key endpoint (`GET /key`; the model list answers without one).
    /// A refused key throws `.invalidKey`; anything else unexpected lets the key through rather
    /// than block the player, since the first request will say what is wrong.
    public func checkKey() async throws {
        var request = urlRequest(path: "key")
        request.httpMethod = "GET"
        let response: URLResponse
        do {
            (_, response) = try await session.data(for: request)
        } catch {
            throw Self.normalized(error)
        }
        let status = (response as? HTTPURLResponse)?.statusCode ?? 0
        if status == 401 || status == 403 { throw AssistantError.invalidKey }
    }

    // MARK: Plumbing

    private func urlRequest(path: String) -> URLRequest {
        urlRequest(url: baseURL.appendingPathComponent(path))
    }

    private func urlRequest(url: URL) -> URLRequest {
        var request = URLRequest(url: url)
        request.setValue("Bearer \(apiKey)", forHTTPHeaderField: "Authorization")
        request.setValue(appTitle, forHTTPHeaderField: "X-OpenRouter-Title")
        request.timeoutInterval = 300  // a model may think for minutes before its first word
        return request
    }

    /// The error for a failed request, from its status and the `error` object in its body.
    static func error(status: Int, body: Data, retryAfter: String?) -> AssistantError {
        let detail = try? JSONDecoder().decode(APIErrorBody.Envelope.self, from: body).error
        let message = detail?.message ?? HTTPURLResponse.localizedString(forStatusCode: status)
        let wait = retryAfter.flatMap(Double.init)
        switch status {
        case 401:
            return .invalidKey
        case 402:
            // Out of credits, unless only the key's in-flight budget is used up for now.
            if detail?.metadata?["limit_source"]?.stringValue == "openrouter_in_flight_budget" {
                return .rateLimited(retryAfter: wait)
            }
            return .outOfCredits
        case 408:
            return .network("The request timed out.")
        case 429:
            return .rateLimited(retryAfter: wait)
        case 502, 503:
            return .modelUnavailable(message)
        default:
            return .rejected(status: status, message: message)
        }
    }

    /// Seconds to wait before another attempt: what the server asked for, or 1, 2, 4… seconds.
    static func backoff(for error: AssistantError, attempt: Int) -> Double {
        if case .rateLimited(let wait?) = error { return min(wait, 30) }
        return min(pow(2, Double(attempt - 1)), 8)
    }

    /// Cancellation stays cancellation; other system errors become `AssistantError.network`.
    static func normalized(_ error: Error) -> Error {
        if error is AssistantError || error is CancellationError { return error }
        if let url = error as? URLError {
            return url.code == .cancelled ? CancellationError() : AssistantError.network(url.localizedDescription)
        }
        return AssistantError.network(error.localizedDescription)
    }
}
