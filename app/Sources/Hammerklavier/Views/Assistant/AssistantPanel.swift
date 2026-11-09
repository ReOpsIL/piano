import AssistantKit
import SwiftUI

/// The assistant's drawer, over the right of the window. The instrument stays playable beside it
/// and the cards change as the assistant works, so the player sees each change as it is made.
struct AssistantOverlay: View {
    @Environment(EngineController.self) private var controller

    static let width: CGFloat = 400

    var body: some View {
        let assistant = controller.assistant
        GeometryReader { proxy in
            HStack {
                Spacer(minLength: 0)
                if assistant.isOpen {
                    AssistantPanel()
                        .frame(width: min(Self.width, proxy.size.width - 40))
                        .frame(height: max(320, proxy.size.height - 64 - 250))
                        .padding(.top, 60)
                        .padding(.trailing, 18)
                        .transition(.move(edge: .trailing).combined(with: .opacity))
                }
            }
            .frame(width: proxy.size.width, height: proxy.size.height, alignment: .top)
        }
        .animation(.spring(response: 0.35, dampingFraction: 0.86), value: assistant.isOpen)
        .allowsHitTesting(assistant.isOpen)
    }
}

/// The conversation, what the model is doing, and the message box.
struct AssistantPanel: View {
    @Environment(EngineController.self) private var controller
    @State private var draft = ""
    @State private var showsSettings = DebugLaunchOptions.opensAssistantSettings
    @FocusState private var isTyping: Bool

    private static let suggestions = [
        "A warmer, darker Rhodes for a slow ballad",
        "Split the keyboard: upright bass on the left, piano on the right",
        "Set up a jazz trio in F at 120 BPM",
        "Rain-like Dream music for sleep, 30 minutes",
    ]

    var body: some View {
        let assistant = controller.assistant
        VStack(spacing: 0) {
            header(assistant)
            Rectangle().fill(Palette.hairline).frame(height: 1)
            if assistant.keySource == .none {
                AssistantKeySetup()
                    .frame(maxHeight: .infinity, alignment: .top)
            } else {
                conversation(assistant)
                footer(assistant)
            }
        }
        .raisedPanel(cornerRadius: 14)
        .sheet(isPresented: $showsSettings) { AssistantSettingsView() }
        .onAppear {
            isTyping = true
            if assistant.models.isEmpty, assistant.keySource != .none { Task { await assistant.loadModels() } }
        }
    }

    // MARK: Header

    private func header(_ assistant: AssistantSession) -> some View {
        HStack(spacing: 8) {
            Image(systemName: "sparkles")
                .font(.system(size: 12, weight: .semibold))
                .foregroundStyle(Palette.accent)
            Text("assistant").groupLabelStyle()
            Text(assistant.currentModel?.name ?? assistant.modelID)
                .font(Typography.caption)
                .foregroundStyle(Palette.textTertiary)
                .lineLimit(1)
                .truncationMode(.middle)
            Spacer(minLength: 4)
            iconButton("square.and.pencil", help: "New chat") { assistant.newChat() }
                .disabled(assistant.entries.isEmpty)
            iconButton("gearshape", help: "Key, model and privacy") { showsSettings = true }
            iconButton("xmark", help: "Close (⌘K)") { assistant.isOpen = false }
        }
        .padding(.horizontal, 14)
        .frame(height: 40)
    }

    private func iconButton(_ symbol: String, help: String, action: @escaping () -> Void) -> some View {
        Button(action: action) {
            Image(systemName: symbol)
                .font(.system(size: 11, weight: .semibold))
                .foregroundStyle(Palette.textSecondary)
                .frame(width: 24, height: 24)
                .contentShape(Rectangle())
        }
        .buttonStyle(.plain)
        .focusEffectDisabled()
        .help(help)
        .accessibilityLabel(help)
    }

    // MARK: Conversation

    private func conversation(_ assistant: AssistantSession) -> some View {
        ScrollViewReader { reader in
            ScrollView(.vertical) {
                LazyVStack(alignment: .leading, spacing: 10) {
                    if assistant.entries.isEmpty { welcome(assistant) }
                    ForEach(assistant.entries) { entry in
                        EntryRow(entry: entry)
                            .id(entry.id)
                    }
                    if let confirmation = assistant.confirmation {
                        confirmationCard(confirmation, assistant)
                    }
                    Color.clear.frame(height: 1).id("end")
                }
                .padding(14)
            }
            .scrollIndicators(.automatic)
            .onChange(of: assistant.entries.last?.text) { reader.scrollTo("end", anchor: .bottom) }
            .onChange(of: assistant.entries.count) { reader.scrollTo("end", anchor: .bottom) }
            .onChange(of: assistant.confirmation) { reader.scrollTo("end", anchor: .bottom) }
            .onAppear { reader.scrollTo("end", anchor: .bottom) }
        }
    }

    private func welcome(_ assistant: AssistantSession) -> some View {
        VStack(alignment: .leading, spacing: 10) {
            Text("Ask for a sound, a split, a band or a Dream. Changes show on the cards as they are made, and Undo takes a whole request back.")
                .font(.system(size: 12))
                .foregroundStyle(Palette.textSecondary)
                .fixedSize(horizontal: false, vertical: true)
            ForEach(Self.suggestions, id: \.self) { suggestion in
                Button {
                    assistant.send(suggestion)
                } label: {
                    Text(suggestion)
                        .font(.system(size: 12))
                        .foregroundStyle(Palette.textPrimary)
                        .multilineTextAlignment(.leading)
                        .padding(.horizontal, 10)
                        .padding(.vertical, 7)
                        .frame(maxWidth: .infinity, alignment: .leading)
                        .background(RoundedRectangle(cornerRadius: 8).fill(Palette.ink.opacity(0.05)))
                        .overlay(RoundedRectangle(cornerRadius: 8).strokeBorder(Palette.hairline, lineWidth: 1))
                        .contentShape(Rectangle())
                }
                .buttonStyle(.plain)
            }
        }
    }

    private func confirmationCard(_ confirmation: AssistantSession.Confirmation, _ assistant: AssistantSession) -> some View {
        VStack(alignment: .leading, spacing: 8) {
            Text(confirmation.question)
                .font(.system(size: 12, weight: .semibold))
                .foregroundStyle(Palette.textPrimary)
            Text(confirmation.detail)
                .font(.system(size: 11))
                .foregroundStyle(Palette.textSecondary)
            HStack {
                Spacer()
                Button("Don't") { assistant.answerConfirmation(false) }
                Button("Save") { assistant.answerConfirmation(true) }
                    .keyboardShortcut(.defaultAction)
            }
            .controlSize(.small)
        }
        .padding(10)
        .background(RoundedRectangle(cornerRadius: 10).fill(Palette.accent.opacity(0.08)))
        .overlay(RoundedRectangle(cornerRadius: 10).strokeBorder(Palette.accent.opacity(0.4), lineWidth: 1))
    }

    // MARK: Footer

    private func footer(_ assistant: AssistantSession) -> some View {
        VStack(spacing: 8) {
            HStack(spacing: 8) {
                status(assistant)
                Spacer(minLength: 4)
                if assistant.canUndoLastTurn && !assistant.isBusy {
                    Button {
                        assistant.undoLastTurn()
                    } label: {
                        Label("Undo these changes", systemImage: "arrow.uturn.backward")
                            .font(.system(size: 11, weight: .medium))
                    }
                    .buttonStyle(.plain)
                    .foregroundStyle(Palette.accent)
                    .help("Put everything back as it was before your last request.")
                }
            }
            .frame(height: 16)
            HStack(alignment: .bottom, spacing: 8) {
                TextField("Ask for a sound, a split, a band…", text: $draft, axis: .vertical)
                    .textFieldStyle(.plain)
                    .font(.system(size: 13))
                    .foregroundStyle(Palette.textPrimary)
                    .lineLimit(1...6)
                    .focused($isTyping)
                    .onSubmit(send)
                    .padding(.horizontal, 10)
                    .padding(.vertical, 8)
                    .background(RoundedRectangle(cornerRadius: 10).fill(Palette.well))
                    .overlay(RoundedRectangle(cornerRadius: 10).strokeBorder(Palette.hairline, lineWidth: 1))
                if assistant.isBusy {
                    roundButton("stop.fill", help: "Stop", tint: Palette.warning) { assistant.stop() }
                } else {
                    roundButton("arrow.up", help: "Send (Return)", tint: Palette.accent, action: send)
                        .disabled(draft.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty)
                }
            }
            if let cost = assistant.usage.cost, cost > 0 {
                Text(String(format: "This chat so far: $%.3f", cost))
                    .font(.system(size: 9.5, weight: .medium).monospacedDigit())
                    .foregroundStyle(Palette.textTertiary)
                    .frame(maxWidth: .infinity, alignment: .trailing)
            }
        }
        .padding(.horizontal, 14)
        .padding(.top, 8)
        .padding(.bottom, 12)
    }

    @ViewBuilder
    private func status(_ assistant: AssistantSession) -> some View {
        let text: String? = switch assistant.phase {
        case .idle: nil
        case .thinking: "Thinking…"
        case .writing: "Writing…"
        case .using(let tool): Self.toolTitle(tool)
        case .waitingForYou: "Waiting for your answer"
        }
        if let text {
            HStack(spacing: 6) {
                ProgressView().controlSize(.mini)
                Text(text)
                    .font(.system(size: 11))
                    .foregroundStyle(Palette.textTertiary)
            }
        }
    }

    static func toolTitle(_ tool: String) -> String {
        switch tool {
        case "get_state": "Looking at the setup…"
        case "get_parameters": "Reading knobs…"
        case "set_parameters": "Turning knobs…"
        case "search_presets": "Searching presets…"
        case "load_preset": "Loading a preset…"
        case "set_part": "Setting up a part…"
        case "audition": "Listening to the sound…"
        case "play_preview": "Playing a preview…"
        case "save_patch": "Saving…"
        case "set_band": "Setting up the band…"
        case "set_dream": "Setting up Dream…"
        case "transport": "Starting or stopping…"
        default: "Working…"
        }
    }

    private func roundButton(_ symbol: String, help: String, tint: Color, action: @escaping () -> Void) -> some View {
        Button(action: action) {
            Image(systemName: symbol)
                .font(.system(size: 12, weight: .bold))
                .foregroundStyle(Palette.isDark ? Color.black : Color.white)
                .frame(width: 30, height: 30)
                .background(Circle().fill(tint))
                .contentShape(Circle())
        }
        .buttonStyle(.plain)
        .focusEffectDisabled()
        .help(help)
        .accessibilityLabel(help)
    }

    private func send() {
        let text = draft
        guard !text.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty, !controller.assistant.isBusy else { return }
        draft = ""
        controller.assistant.send(text)
    }
}

/// One line of the conversation.
private struct EntryRow: View {
    let entry: AssistantSession.Entry

    var body: some View {
        switch entry.kind {
        case .user:
            HStack {
                Spacer(minLength: 40)
                Text(entry.text)
                    .font(.system(size: 13))
                    .foregroundStyle(Palette.textPrimary)
                    .textSelection(.enabled)
                    .padding(.horizontal, 10)
                    .padding(.vertical, 7)
                    .background(RoundedRectangle(cornerRadius: 10).fill(Palette.accent.opacity(0.14)))
            }
        case .assistant:
            Text(Self.markdown(entry.text))
                .font(.system(size: 13))
                .foregroundStyle(Palette.textPrimary)
                .textSelection(.enabled)
                .fixedSize(horizontal: false, vertical: true)
        case .tool, .toolError:
            Label {
                Text(entry.text)
                    .font(.system(size: 11))
                    .foregroundStyle(entry.kind == .tool ? Palette.textSecondary : Palette.warning)
                    .fixedSize(horizontal: false, vertical: true)
            } icon: {
                Image(systemName: entry.kind == .tool ? "slider.horizontal.3" : "exclamationmark.triangle")
                    .font(.system(size: 10))
                    .foregroundStyle(entry.kind == .tool ? Palette.accent : Palette.warning)
            }
        case .error:
            Label(entry.text, systemImage: "exclamationmark.octagon")
                .font(.system(size: 12))
                .foregroundStyle(Palette.clip)
                .fixedSize(horizontal: false, vertical: true)
        case .notice:
            Text(entry.text)
                .font(.system(size: 11).italic())
                .foregroundStyle(Palette.textTertiary)
                .frame(maxWidth: .infinity)
                .multilineTextAlignment(.center)
        }
    }

    static func markdown(_ text: String) -> AttributedString {
        (try? AttributedString(markdown: text, options: .init(interpretedSyntax: .inlineOnlyPreservingWhitespace)))
            ?? AttributedString(text)
    }
}

/// Shown until there is a key: where to get one and how to give it.
struct AssistantKeySetup: View {
    @Environment(EngineController.self) private var controller
    @State private var key = ""
    @State private var problem: String?
    @State private var isChecking = false

    var body: some View {
        VStack(alignment: .leading, spacing: 10) {
            Text("The assistant talks to AI models through OpenRouter, with your own key.")
                .font(.system(size: 12))
                .foregroundStyle(Palette.textSecondary)
                .fixedSize(horizontal: false, vertical: true)
            Text("Paste an OpenRouter key below, or start the app with OPENROUTER_API_KEY set. Give the key a credit limit at openrouter.ai: each request is paid from your account.")
                .font(.system(size: 11))
                .foregroundStyle(Palette.textTertiary)
                .fixedSize(horizontal: false, vertical: true)
            Link("Get a key at openrouter.ai/keys", destination: URL(string: "https://openrouter.ai/keys")!)
                .font(.system(size: 11, weight: .medium))
            HStack(spacing: 8) {
                SecureField("sk-or-…", text: $key)
                    .textFieldStyle(.roundedBorder)
                    .onSubmit(save)
                Button(isChecking ? "Checking…" : "Save", action: save)
                    .disabled(key.isEmpty || isChecking)
            }
            if let problem {
                Text(problem)
                    .font(.system(size: 11))
                    .foregroundStyle(Palette.clip)
                    .fixedSize(horizontal: false, vertical: true)
            }
            Text("The key is kept in your Keychain and sent only to OpenRouter.")
                .font(.system(size: 10.5))
                .foregroundStyle(Palette.textTertiary)
        }
        .padding(14)
    }

    private func save() {
        guard !key.isEmpty, !isChecking else { return }
        isChecking = true
        Task {
            problem = await controller.assistant.saveKey(key)
            isChecking = false
            if problem == nil { key = "" }
        }
    }
}
