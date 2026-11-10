import AppKit
import Arranger
import AssistantKit
import SwiftUI
import UniformTypeIdentifiers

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
    @State private var attachments: [AssistantAttachment] = []
    @State private var attachProblem: String?
    @State private var isDropTarget = false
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
                if controller.arrangement.current != nil {
                    Rectangle().fill(Palette.hairline).frame(height: 1)
                    TakeCard()
                }
                footer(assistant)
            }
        }
        .raisedPanel(cornerRadius: 14)
        .overlay {
            if isDropTarget {
                RoundedRectangle(cornerRadius: 14)
                    .strokeBorder(Palette.accent, style: StrokeStyle(lineWidth: 2, dash: [6, 4]))
                    .background(RoundedRectangle(cornerRadius: 14).fill(Palette.accent.opacity(0.06)))
                    .overlay(Text("Drop music, a picture, a PDF or text").font(.system(size: 13, weight: .semibold))
                        .foregroundStyle(Palette.accent))
                    .allowsHitTesting(false)
            }
        }
        .onDrop(of: [.fileURL, .image], isTargeted: $isDropTarget, perform: drop)
        .onPasteCommand(of: [.fileURL, .png, .tiff, .image], perform: paste)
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
            if !attachments.isEmpty { attachmentChips }
            if let attachProblem {
                Text(attachProblem)
                    .font(.system(size: 11))
                    .foregroundStyle(Palette.warning)
                    .fixedSize(horizontal: false, vertical: true)
                    .frame(maxWidth: .infinity, alignment: .leading)
            }
            HStack(alignment: .bottom, spacing: 8) {
                attachMenu
                TextField(attachments.isEmpty ? "Ask for a sound, a split, a band…" : "What should I do with it?",
                          text: $draft, axis: .vertical)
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
                        .disabled(draft.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty && attachments.isEmpty)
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
        case "write_take": "Writing the take…"
        case "read_take": "Reading the take…"
        case "edit_take": "Changing the take…"
        case "play_take": "Playing the take…"
        case "save_take": "Saving the take…"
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
        let sent = attachments
        guard !text.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty || !sent.isEmpty,
              !controller.assistant.isBusy else { return }
        draft = ""
        attachments = []
        attachProblem = nil
        controller.assistant.send(text, attachments: sent)
    }

    // MARK: Attachments

    private var attachMenu: some View {
        Menu {
            Button("Choose Files…", action: chooseFiles)
            Button("Paste Picture", action: pastePicture)
                .disabled(!NSPasteboard.general.canReadObject(forClasses: [NSImage.self], options: nil))
        } label: {
            Image(systemName: "paperclip")
                .font(.system(size: 13, weight: .semibold))
                .foregroundStyle(Palette.textSecondary)
                .frame(width: 26, height: 30)
                .contentShape(Rectangle())
        }
        .menuStyle(.borderlessButton)
        .menuIndicator(.hidden)
        .fixedSize()
        .help("Attach a score (MusicXML, MIDI), a picture or screenshot of music, a PDF, or a text chart. You can also drop files here or paste a picture.")
        .accessibilityLabel("Attach")
    }

    private var attachmentChips: some View {
        ScrollView(.horizontal) {
            HStack(spacing: 6) {
                ForEach(attachments) { attachment in
                    HStack(spacing: 6) {
                        if let thumbnail = attachment.thumbnail {
                            Image(nsImage: thumbnail)
                                .resizable()
                                .aspectRatio(contentMode: .fill)
                                .frame(width: 28, height: 28)
                                .clipShape(RoundedRectangle(cornerRadius: 4))
                        } else {
                            Image(systemName: attachment.symbol)
                                .font(.system(size: 13))
                                .foregroundStyle(Palette.accent)
                                .frame(width: 28, height: 28)
                        }
                        VStack(alignment: .leading, spacing: 1) {
                            Text(attachment.name)
                                .font(.system(size: 11, weight: .medium))
                                .foregroundStyle(Palette.textPrimary)
                                .lineLimit(1)
                                .truncationMode(.middle)
                            Text(attachment.detail)
                                .font(.system(size: 10))
                                .foregroundStyle(Palette.textTertiary)
                                .lineLimit(1)
                        }
                        .frame(maxWidth: 150, alignment: .leading)
                        Button {
                            attachments.removeAll { $0.id == attachment.id }
                        } label: {
                            Image(systemName: "xmark.circle.fill")
                                .font(.system(size: 12))
                                .foregroundStyle(Palette.textTertiary)
                        }
                        .buttonStyle(.plain)
                        .help("Remove")
                        .accessibilityLabel("Remove \(attachment.name)")
                    }
                    .padding(4)
                    .background(RoundedRectangle(cornerRadius: 8).fill(Palette.ink.opacity(0.05)))
                    .overlay(RoundedRectangle(cornerRadius: 8).strokeBorder(Palette.hairline, lineWidth: 1))
                }
            }
        }
        .scrollIndicators(.never)
    }

    private func add(_ load: () throws -> AssistantAttachment) {
        do {
            let attachment = try load()
            if attachment.kind == .score || attachment.kind == .midi {
                // One score at a time becomes the take.
                attachments.removeAll { $0.kind == .score || $0.kind == .midi }
            }
            attachments.append(attachment)
            attachProblem = attachments.contains(where: { !$0.images.isEmpty }) && !controller.assistant.modelReadsImages
                ? "This model cannot read pictures: choose another in the settings (the gear)." : nil
        } catch {
            attachProblem = error.localizedDescription
        }
    }

    private func chooseFiles() {
        let panel = NSOpenPanel()
        panel.allowsMultipleSelection = true
        panel.canChooseDirectories = false
        panel.allowedContentTypes = AssistantAttachment.readableTypes
        guard panel.runModal() == .OK else { return }
        for url in panel.urls { add { try AssistantAttachment.load(url) } }
        isTyping = true
    }

    private func pastePicture() {
        let board = NSPasteboard.general
        if let urls = board.readObjects(forClasses: [NSURL.self], options: [.urlReadingFileURLsOnly: true]) as? [URL], !urls.isEmpty {
            for url in urls { add { try AssistantAttachment.load(url) } }
        } else if let image = (board.readObjects(forClasses: [NSImage.self], options: nil) as? [NSImage])?.first {
            add { try AssistantAttachment.load(image: image) }
        }
        isTyping = true
    }

    private func paste(_ providers: [NSItemProvider]) {
        _ = drop(providers)
    }

    /// Files and pictures dropped on the panel, or pasted.
    private func drop(_ providers: [NSItemProvider]) -> Bool {
        var handled = false
        for provider in providers {
            if provider.hasItemConformingToTypeIdentifier(UTType.fileURL.identifier) {
                handled = true
                _ = provider.loadObject(ofClass: URL.self) { url, _ in
                    guard let url else { return }
                    Task { @MainActor in add { try AssistantAttachment.load(url) } }
                }
            } else if provider.canLoadObject(ofClass: NSImage.self) {
                handled = true
                _ = provider.loadObject(ofClass: NSImage.self) { object, _ in
                    guard let image = object as? NSImage else { return }
                    let data = image.tiffRepresentation
                    Task { @MainActor in
                        guard let data, let copy = NSImage(data: data) else { return }
                        add { try AssistantAttachment.load(image: copy) }
                    }
                }
            }
        }
        return handled
    }
}

/// The take being arranged: what it is, and Play, Save and Export, so the player has it in hand
/// without asking the assistant.
private struct TakeCard: View {
    @Environment(EngineController.self) private var controller

    var body: some View {
        let model = controller.arrangement
        if let take = model.current {
            VStack(alignment: .leading, spacing: 6) {
                HStack(spacing: 8) {
                    Image(systemName: "music.note.list")
                        .font(.system(size: 12, weight: .semibold))
                        .foregroundStyle(Palette.accent)
                    VStack(alignment: .leading, spacing: 1) {
                        Text(take.title)
                            .font(.system(size: 12, weight: .semibold))
                            .foregroundStyle(Palette.textPrimary)
                            .lineLimit(1)
                        Text("\(take.key.text), \(take.meter.text), \(Int(take.tempo.rounded())) BPM, \(take.barCount) bars")
                            .font(.system(size: 10.5))
                            .foregroundStyle(Palette.textTertiary)
                            .lineLimit(1)
                    }
                    Spacer(minLength: 4)
                    let playing = controller.take.isPlaying && controller.take.loadedName == take.title
                    cardButton(playing ? "stop.fill" : "play.fill", playing ? "Stop" : "Play") {
                        if playing { controller.stopArrangement() } else { controller.playArrangement() }
                    }
                    cardButton("square.and.arrow.down", "Save in Takes") { save(take) }
                    cardButton("square.and.arrow.up", "Export MIDI file…") { controller.exportArrangement() }
                }
                Text(take.tracks.map { track in
                    "\(track.name) · \(track.target == .keys ? "keys" : track.target.rawValue)" + (track.sound.map { " · \($0)" } ?? "")
                }.joined(separator: "\n"))
                    .font(.system(size: 10.5))
                    .foregroundStyle(Palette.textSecondary)
                    .lineLimit(5)
                    .fixedSize(horizontal: false, vertical: true)
                if let message = model.message {
                    HStack(spacing: 6) {
                        Text(message)
                            .font(.system(size: 10.5))
                            .foregroundStyle(Palette.textTertiary)
                        if model.savedURL != nil {
                            Button("Show in Finder") { controller.revealArrangement() }
                                .buttonStyle(.plain)
                                .font(.system(size: 10.5, weight: .medium))
                                .foregroundStyle(Palette.accent)
                        }
                    }
                }
            }
            .padding(.horizontal, 14)
            .padding(.vertical, 8)
            .accessibilityElement(children: .contain)
            .accessibilityLabel("Take \(take.title)")
        }
    }

    private func save(_ take: Arrangement) {
        do {
            _ = try controller.saveArrangement(named: take.title)
        } catch {
            controller.arrangement.message = "Could not save: \(error.localizedDescription)"
        }
    }

    private func cardButton(_ symbol: String, _ help: String, action: @escaping () -> Void) -> some View {
        Button(action: action) {
            Image(systemName: symbol)
                .font(.system(size: 12, weight: .semibold))
                .foregroundStyle(Palette.textSecondary)
                .frame(width: 28, height: 26)
                .background(RoundedRectangle(cornerRadius: 6).fill(Palette.ink.opacity(0.06)))
                .contentShape(Rectangle())
        }
        .buttonStyle(.plain)
        .help(help)
        .accessibilityLabel(help)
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
                VStack(alignment: .trailing, spacing: 4) {
                    Text(entry.text)
                        .font(.system(size: 13))
                        .foregroundStyle(Palette.textPrimary)
                        .textSelection(.enabled)
                    ForEach(entry.attachments ?? [], id: \.self) { name in
                        Label(name, systemImage: "paperclip")
                            .font(.system(size: 10.5))
                            .foregroundStyle(Palette.textSecondary)
                            .lineLimit(1)
                            .truncationMode(.middle)
                    }
                }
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
