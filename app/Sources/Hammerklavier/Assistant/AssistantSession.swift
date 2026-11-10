import Arranger
import AssistantKit
import Foundation
import Observation

/// The assistant's conversation and the loop that runs it.
///
/// A message from the player goes to the model with the history and the tools. The reply streams
/// into the chat; if it asks for tools, they run (in order, on the main actor, through the same
/// calls as the controls), their results go back, and the model carries on, until it answers
/// without asking for anything more. The history is only ever appended to, and each reply goes
/// back exactly as it came, reasoning included, so the model keeps its train of thought.
///
/// Before each message the whole setup is taken as a snapshot, so everything one request changed
/// can be undone at once.
@MainActor
@Observable
final class AssistantSession {
    /// One line in the chat.
    struct Entry: Identifiable, Codable, Equatable {
        enum Kind: String, Codable {
            case user, assistant, tool, toolError, error, notice
        }

        var id = UUID()
        var kind: Kind
        var text: String
        /// The names of files and pictures sent with a message from the player.
        var attachments: [String]?
    }

    enum Phase: Equatable {
        case idle
        case thinking
        case writing
        case using(String)
        case waitingForYou
    }

    /// A question the player answers with a button.
    struct Confirmation: Identifiable, Equatable {
        let id = UUID()
        let question: String
        let detail: String
    }

    /// Where the key came from.
    enum KeySource: Equatable {
        case none, environment, keychain
    }

    /// Rounds of tool use allowed for one message, so a confused model cannot run on.
    static let maxRounds = 16
    static let efforts = ["low", "medium", "high"]

    // MARK: State shown

    var isOpen = false
    private(set) var entries: [Entry] = []
    private(set) var phase = Phase.idle
    private(set) var confirmation: Confirmation?
    private(set) var usage = Usage()
    private(set) var models: [ModelInfo] = []
    private(set) var modelsProblem: String?
    private(set) var keySource = KeySource.none
    /// True when the last request changed the setup and can be undone.
    private(set) var canUndoLastTurn = false

    var isBusy: Bool { phase != .idle }

    // MARK: Settings

    var modelID: String {
        didSet { UserDefaults.standard.set(modelID, forKey: Self.modelKey) }
    }

    /// How hard the model thinks: low, medium or high.
    var effort: String {
        didSet { UserDefaults.standard.set(effort, forKey: Self.effortKey) }
    }

    /// Keep requests away from providers that store or train on them.
    var keepsPrivate: Bool {
        didSet { UserDefaults.standard.set(keepsPrivate, forKey: Self.privateKey) }
    }

    private static let modelKey = "assistant.model"
    private static let effortKey = "assistant.effort"
    private static let privateKey = "assistant.private"
    /// Used only if OpenRouter lists no Claude Opus: a model name seen in OpenRouter's documentation.
    static let fallbackModel = "anthropic/claude-sonnet-5.5"

    // MARK: Private

    @ObservationIgnored private weak var controller: EngineController?
    @ObservationIgnored private var tools: AssistantTools?
    @ObservationIgnored private var systemPrompt: String?
    @ObservationIgnored private var messages: [ChatMessage] = []
    @ObservationIgnored private var conversationID = UUID()
    @ObservationIgnored private var task: Task<Void, Never>?
    @ObservationIgnored private var answer: CheckedContinuation<Bool, Never>?
    @ObservationIgnored private var lastSnapshot: EngineController.SetupSnapshot?
    /// The take as it was before the last request, for Undo.
    @ObservationIgnored private var lastTake: Arrangement?
    @ObservationIgnored private var lastRequest = ""
    /// Said to the model with the next message: what happened outside the conversation.
    @ObservationIgnored private var notes: [String] = []
    /// The model the history's reasoning came from.
    @ObservationIgnored private var historyModel: String?
    @ObservationIgnored private var fileURL: URL?

    init() {
        let defaults = UserDefaults.standard
        modelID = defaults.string(forKey: Self.modelKey) ?? ""
        effort = defaults.string(forKey: Self.effortKey) ?? "medium"
        keepsPrivate = defaults.object(forKey: Self.privateKey) as? Bool ?? true
        keySource = Self.key().source
        isOpen = DebugLaunchOptions.opensAssistant
    }

    func attach(_ controller: EngineController) {
        self.controller = controller
        let tools = AssistantTools(controller: controller)
        tools.confirm = { [weak self] question, detail in
            await self?.ask(question, detail) ?? false
        }
        self.tools = tools
        fileURL = controller.store.directory.appendingPathComponent("Assistant", isDirectory: true)
            .appendingPathComponent("Conversation.json")
        loadConversation()
        if let path = DebugLaunchOptions.assistantPromptPath {
            Task { @MainActor [weak self] in
                try? await Task.sleep(for: .seconds(3))
                self?.writePrompt(to: URL(fileURLWithPath: path))
            }
        }
    }

    /// Debug: the system prompt and the tools as sent, to read or measure.
    private func writePrompt(to url: URL) {
        guard let controller else { return }
        let prompt = AssistantPrompt.build(for: controller)
        let tools = (try? APIJSON.encoder().encode(AssistantTools.definitions)).map { String(decoding: $0, as: UTF8.self) } ?? ""
        try? (prompt + "\n\n# Tools (JSON)\n\n" + tools).write(to: url, atomically: true, encoding: .utf8)
    }

    // MARK: Key

    /// The key: OPENROUTER_API_KEY from the environment first, then the Keychain.
    private static func key() -> (key: String?, source: KeySource) {
        if let key = ProcessInfo.processInfo.environment["OPENROUTER_API_KEY"]?
            .trimmingCharacters(in: .whitespacesAndNewlines), !key.isEmpty {
            return (key, .environment)
        }
        if let key = KeyStore.load() { return (key, .keychain) }
        return (nil, .none)
    }

    /// Checks a key with OpenRouter and keeps it in the Keychain. Returns a problem, or nil.
    func saveKey(_ key: String) async -> String? {
        let trimmed = key.trimmingCharacters(in: .whitespacesAndNewlines)
        guard !trimmed.isEmpty else { return "Paste a key first." }
        do {
            try await OpenRouterClient(apiKey: trimmed).checkKey()
        } catch {
            return error.localizedDescription
        }
        guard KeyStore.save(trimmed) else { return "The Keychain would not keep the key." }
        keySource = Self.key().source
        await loadModels()
        return nil
    }

    func forgetKey() {
        KeyStore.delete()
        keySource = Self.key().source
    }

    // MARK: Models

    /// Lists the models that can use tools, and picks one if none is chosen yet.
    func loadModels() async {
        guard let key = Self.key().key else {
            modelsProblem = AssistantError.noKey.errorDescription
            return
        }
        do {
            let list = try await OpenRouterClient(apiKey: key).models()
            models = list.sorted { ($0.id.hasPrefix("anthropic/") ? 0 : 1, $0.name) < ($1.id.hasPrefix("anthropic/") ? 0 : 1, $1.name) }
            modelsProblem = nil
            if modelID.isEmpty || !list.contains(where: { $0.id == modelID }) {
                modelID = OpenRouterClient.defaultModel(in: list)?.id ?? Self.fallbackModel
            }
        } catch {
            modelsProblem = error.localizedDescription
        }
    }

    var currentModel: ModelInfo? { models.first { $0.id == modelID } }

    // MARK: Conversation

    /// True if the chosen model is known to read pictures (or does not say).
    var modelReadsImages: Bool {
        guard let model = currentModel, !model.inputModalities.isEmpty else { return true }
        return model.inputModalities.contains("image")
    }

    /// Sends the player's message, with any files and pictures, and runs the conversation until the
    /// model has answered.
    func send(_ text: String, attachments: [AssistantAttachment] = []) {
        var request = text.trimmingCharacters(in: .whitespacesAndNewlines)
        guard !request.isEmpty || !attachments.isEmpty, !isBusy, let controller, let tools else { return }
        if request.isEmpty { request = "Here is the attached music." }
        let images = attachments.flatMap(\.images)
        if !images.isEmpty, !modelReadsImages {
            entries.append(Entry(kind: .error, text: "\(currentModel?.name ?? modelID) cannot read pictures. Choose a model that can (Claude, GPT or Gemini) in the assistant's settings, or attach MusicXML or MIDI instead."))
            return
        }
        guard let key = Self.key().key else {
            keySource = .none
            entries.append(Entry(kind: .error, text: AssistantError.noKey.errorDescription ?? ""))
            return
        }
        if controller.take.isRecording {
            entries.append(Entry(kind: .notice, text: "The assistant waits while you record."))
            return
        }
        if systemPrompt == nil { systemPrompt = AssistantPrompt.build(for: controller) }

        entries.append(Entry(kind: .user, text: request, attachments: attachments.isEmpty ? nil : attachments.map(\.name)))
        lastRequest = request
        lastSnapshot = controller.setupSnapshot()
        lastTake = controller.arrangement.current
        canUndoLastTurn = false
        // MusicXML and MIDI are read here, exactly, and become the take; the model gets their notes.
        var described: [String] = []
        for attachment in attachments {
            var notes: String?
            if let arrangement = attachment.arrangement {
                controller.arrangement.set(arrangement)
                notes = AssistantTools.takeJSON(arrangement, limit: 10_000).jsonText
                takeChangedByAttachment = true
            }
            described.append(attachment.description(for: notes))
        }
        var said = request
        if !described.isEmpty { said += "\n\n" + described.joined(separator: "\n\n") }
        if !notes.isEmpty {
            said = notes.map { "(\($0))" }.joined(separator: "\n") + "\n\n" + said
            notes = []
        }
        said += "\n\n[" + tools.stateLine() + takeLine(controller) + "]"
        messages.append(.user(said, images: images))
        phase = .thinking
        task = Task { [weak self] in await self?.run(key: key) }
    }

    /// Set when an attachment replaced the take, so the turn can be undone even if no tool ran.
    @ObservationIgnored private var takeChangedByAttachment = false

    /// The take in a few words, for the state line.
    private func takeLine(_ controller: EngineController) -> String {
        guard let take = controller.arrangement.current else { return " Take: none." }
        return " Take: “\(take.title)”, \(take.tracks.count) tracks (" + take.tracks.map { "\($0.name) on \($0.target.rawValue)" }
            .joined(separator: ", ") + "), \(take.barCount) bars, \(take.key.text), \(Int(take.tempo.rounded())) BPM."
    }

    /// Stops the reply now. What it already changed stays, and can be undone.
    func stop() {
        task?.cancel()
        answer?.resume(returning: false)
        answer = nil
        confirmation = nil
    }

    /// Puts the setup back as it was before the last request.
    func undoLastTurn() {
        guard !isBusy, canUndoLastTurn, let snapshot = lastSnapshot, let controller else { return }
        controller.restore(snapshot)
        if controller.arrangement.current != lastTake { controller.arrangement.set(lastTake) }
        canUndoLastTurn = false
        lastSnapshot = nil
        entries.append(Entry(kind: .notice, text: "Undone: the setup is back to how it was before “\(lastRequest)”."))
        notes.append("The player undid everything your last reply changed; the setup is back to how it was before that request.")
        saveConversation()
    }

    /// Starts again with an empty conversation.
    func newChat() {
        stop()
        messages = []
        entries = []
        notes = []
        usage = Usage()
        conversationID = UUID()
        historyModel = nil
        lastSnapshot = nil
        canUndoLastTurn = false
        phase = .idle
        saveConversation()
    }

    func answerConfirmation(_ yes: Bool) {
        answer?.resume(returning: yes)
        answer = nil
        confirmation = nil
    }

    private func ask(_ question: String, _ detail: String) async -> Bool {
        let previous = phase
        phase = .waitingForYou
        let yes = await withCheckedContinuation { continuation in
            answer?.resume(returning: false)
            answer = continuation
            confirmation = Confirmation(question: question, detail: detail)
        }
        phase = previous
        return yes
    }

    // MARK: The loop

    private func run(key: String) async {
        let client = OpenRouterClient(apiKey: key)
        var changed = takeChangedByAttachment
        takeChangedByAttachment = false
        defer {
            if changed { canUndoLastTurn = true }
            phase = .idle
            task = nil
            saveConversation()
        }
        // The first message of a launch learns which models there are, and picks one if needed.
        if models.isEmpty || modelID.isEmpty { await loadModels() }
        guard !modelID.isEmpty else {
            entries.append(Entry(kind: .error, text: modelsProblem ?? "No model is available."))
            if messages.last?.role == .user { messages.removeLast() }
            return
        }
        for round in 0..<Self.maxRounds {
            phase = .thinking
            let turn: AssistantTurn
            do {
                turn = try await reply(client)
            } catch is CancellationError {
                entries.append(Entry(kind: .notice, text: "Stopped."))
                return
            } catch {
                entries.append(Entry(kind: .error, text: error.localizedDescription))
                // A message that got no answer at all is taken back, so it can simply be sent again.
                if round == 0, messages.last?.role == .user { messages.removeLast() }
                return
            }
            messages.append(turn.message)
            historyModel = turn.model ?? modelID
            if let used = turn.usage { usage.add(used) }
            guard !turn.toolCalls.isEmpty, let tools else {
                if (turn.message.text ?? "").isEmpty {
                    entries.append(Entry(kind: .notice, text: "The model gave no answer."))
                }
                return
            }
            var answered = Set<String>()
            for call in turn.toolCalls {
                if Task.isCancelled { break }
                phase = .using(call.function.name)
                let outcome = await tools.run(call)
                messages.append(.toolResult(callID: call.id, outcome.result))
                answered.insert(call.id)
                entries.append(Entry(kind: outcome.isError ? .toolError : .tool, text: outcome.summary))
                if outcome.changedSetup { changed = true }
            }
            if Task.isCancelled {
                // Every call the model made must have an answer, or the history is broken.
                for call in turn.toolCalls where !answered.contains(call.id) {
                    messages.append(.toolResult(callID: call.id, #"{"error":"Stopped by the player."}"#))
                }
                entries.append(Entry(kind: .notice, text: "Stopped."))
                return
            }
        }
        entries.append(Entry(kind: .notice, text: "Stopped after \(Self.maxRounds) steps. Say “go on” to let it continue."))
    }

    /// One reply, streamed into the chat.
    private func reply(_ client: OpenRouterClient) async throws -> AssistantTurn {
        var request = ChatRequest(model: modelID, messages: [systemMessage()] + history())
        request.tools = AssistantTools.definitions
        request.maxTokens = 32_000
        if currentModel?.supportedParameters.contains("reasoning") ?? true {
            request.reasoning = .init(effort: effort)
        }
        request.sessionID = conversationID.uuidString
        if keepsPrivate { request.provider = .init(dataCollection: "deny") }
        // Anthropic's models cache the whole conversation so far as well as the system prompt.
        if modelID.hasPrefix("anthropic/") { request.cacheControl = .ephemeral }

        var written: Int?
        var finished: AssistantTurn?
        for try await event in client.reply(to: request) {
            switch event {
            case .text(let text):
                phase = .writing
                if let index = written {
                    entries[index].text += text
                } else {
                    entries.append(Entry(kind: .assistant, text: text))
                    written = entries.count - 1
                }
            case .thinking:
                if written == nil { phase = .thinking }
            case .toolCallStarted(let name):
                phase = .using(name)
            case .finished(let turn):
                finished = turn
            }
        }
        guard let finished else { throw AssistantError.network("The reply did not finish.") }
        return finished
    }

    private func systemMessage() -> ChatMessage {
        ChatMessage(role: .system, content: .parts([ContentPart(text: systemPrompt ?? AssistantPrompt.instructions,
                                                                cacheControl: .ephemeral)]))
    }

    /// The history to send. A model reads only its own reasoning, so after a change of model the
    /// earlier reasoning is left out (it stays in the saved conversation).
    private func history() -> [ChatMessage] {
        guard let historyModel, historyModel != modelID, !modelID.isEmpty else { return messages }
        return messages.map { message in
            var copy = message
            copy.reasoningDetails = nil
            return copy
        }
    }

    // MARK: Saving

    private struct Saved: Codable {
        var id: UUID
        var messages: [ChatMessage]
        var entries: [Entry]
        var historyModel: String?
        /// Only the cost was kept before the token counts were; such files still load.
        var cost: Double?
        var usage: Usage?
        /// The take being arranged, so it is still there after a restart.
        var take: Arrangement?
    }

    private func saveConversation() {
        guard let fileURL else { return }
        let saved = Saved(id: conversationID, messages: messages, entries: entries, historyModel: historyModel,
                          cost: usage.cost, usage: usage, take: controller?.arrangement.current)
        do {
            try FileManager.default.createDirectory(at: fileURL.deletingLastPathComponent(), withIntermediateDirectories: true)
            try APIJSON.encoder().encode(saved).write(to: fileURL, options: .atomic)
        } catch {
            // A conversation that cannot be saved still works; it is only not kept.
        }
    }

    private func loadConversation() {
        guard let fileURL, let data = try? Data(contentsOf: fileURL),
              let saved = try? JSONDecoder().decode(Saved.self, from: data) else { return }
        conversationID = saved.id
        if let take = saved.take, let controller, controller.arrangement.current == nil { controller.arrangement.set(take) }
        messages = saved.messages
        entries = saved.entries
        historyModel = saved.historyModel
        if let kept = saved.usage {
            usage = kept
        } else {
            usage.cost = saved.cost
        }
        // A conversation saved halfway through a tool call ends with calls nobody answered.
        if let last = messages.last, last.role == .assistant, let calls = last.toolCalls, !calls.isEmpty {
            messages.append(contentsOf: calls.map { .toolResult(callID: $0.id, #"{"error":"The app closed before this ran."}"#) })
        }
    }
}
