import AssistantKit
import SwiftUI

/// The assistant's settings: the key, the model, how hard it thinks, and privacy.
struct AssistantSettingsView: View {
    @Environment(EngineController.self) private var controller
    @Environment(\.dismiss) private var dismiss
    @State private var modelFilter = ModelFilter()
    @State private var newKey = ""
    @State private var problem: String?
    @State private var isChecking = false

    var body: some View {
        @Bindable var assistant = controller.assistant
        VStack(alignment: .leading, spacing: 14) {
            Text("Assistant").font(.system(size: 15, weight: .semibold))

            section("Key") {
                Text(keyText(assistant.keySource))
                    .font(.system(size: 12))
                    .foregroundStyle(.secondary)
                HStack {
                    SecureField(assistant.keySource == .none ? "Paste an OpenRouter key" : "Replace with another key",
                                text: $newKey)
                        .textFieldStyle(.roundedBorder)
                    Button(isChecking ? "Checking…" : "Save") { save() }
                        .disabled(newKey.isEmpty || isChecking)
                    if assistant.keySource == .keychain {
                        Button("Forget") { assistant.forgetKey() }
                    }
                }
                if let problem {
                    Text(problem).font(.system(size: 11)).foregroundStyle(.red)
                }
            }

            section("Model") {
                let shown = modelFilter.apply(to: assistant.models)
                TextField("Filter models", text: $modelFilter.words)
                    .textFieldStyle(.roundedBorder)
                HStack(spacing: 8) {
                    Picker("Vendor", selection: $modelFilter.vendor) {
                        Text("All vendors").tag(String?.none)
                        Divider()
                        ForEach(vendors(assistant), id: \.id) { vendor in
                            Text("\(vendor.name) (\(vendor.count))").tag(String?.some(vendor.id))
                        }
                    }
                    Picker("Input price per M", selection: $modelFilter.price) {
                        ForEach(ModelFilter.PriceRange.allCases) { Text($0.title).tag($0) }
                    }
                    Picker("Sort", selection: $modelFilter.order) {
                        ForEach(ModelFilter.Order.allCases) { Text($0.title).tag($0) }
                    }
                }
                .labelsHidden()
                .pickerStyle(.menu)
                .font(.system(size: 12))
                HStack {
                    Toggle("Text models only", isOn: $modelFilter.textOnly)
                        .help("Hides models that make images or sound, or that are built to take in audio or video.")
                    Spacer()
                    if !assistant.models.isEmpty {
                        Text("\(shown.count) of \(assistant.models.count) models · prices in and out, per million tokens")
                            .foregroundStyle(.secondary)
                    }
                }
                .font(.system(size: 11))
                List(shown, id: \.id, selection: Binding(get: { assistant.modelID },
                                                                             set: { if let id = $0 { assistant.modelID = id } })) { model in
                    HStack {
                        VStack(alignment: .leading, spacing: 1) {
                            Text(model.name).font(.system(size: 12))
                            Text(model.id).font(.system(size: 10)).foregroundStyle(.secondary)
                        }
                        Spacer()
                        Text(price(model)).font(.system(size: 10).monospacedDigit()).foregroundStyle(.secondary)
                    }
                    .tag(model.id)
                }
                .frame(height: 220)
                if let problem = assistant.modelsProblem {
                    Text(problem).font(.system(size: 11)).foregroundStyle(.red)
                } else if assistant.models.isEmpty {
                    Text("Loading the models…").font(.system(size: 11)).foregroundStyle(.secondary)
                } else if shown.isEmpty {
                    Text("No model matches these filters.").font(.system(size: 11)).foregroundStyle(.secondary)
                }
                Text("Every model here can use tools, but they follow instructions differently: Claude models are the ones the assistant is written and checked with.")
                    .font(.system(size: 11))
                    .foregroundStyle(.secondary)
                    .fixedSize(horizontal: false, vertical: true)
            }

            section("Thinking") {
                Picker("Effort", selection: $assistant.effort) {
                    ForEach(AssistantSession.efforts, id: \.self) { Text($0.capitalized).tag($0) }
                }
                .pickerStyle(.segmented)
                .labelsHidden()
                Text("Higher thinks longer before acting: better for arranging a band or a whole setup, slower and dearer for a small change.")
                    .font(.system(size: 11))
                    .foregroundStyle(.secondary)
                    .fixedSize(horizontal: false, vertical: true)
            }

            Toggle("Only providers that do not keep or train on requests", isOn: $assistant.keepsPrivate)
                .font(.system(size: 12))

            HStack {
                if let cost = assistant.usage.cost, cost > 0 {
                    Text(String(format: "This chat so far: $%.3f · %d tokens in, %d cached, %d out",
                                cost, assistant.usage.promptTokens, assistant.usage.cachedTokens, assistant.usage.completionTokens))
                        .font(.system(size: 10.5).monospacedDigit())
                        .foregroundStyle(.secondary)
                }
                Spacer()
                Button("Done") { dismiss() }.keyboardShortcut(.defaultAction)
            }
        }
        .padding(20)
        .frame(width: 520)
        .task { if assistant.models.isEmpty { await assistant.loadModels() } }
    }

    private func section(_ title: String, @ViewBuilder content: () -> some View) -> some View {
        VStack(alignment: .leading, spacing: 6) {
            Text(title.uppercased()).font(.system(size: 10, weight: .semibold)).foregroundStyle(.secondary)
            content()
        }
    }

    private func keyText(_ source: AssistantSession.KeySource) -> String {
        switch source {
        case .none: "No key yet."
        case .environment: "Using OPENROUTER_API_KEY from the environment."
        case .keychain: "Using the key kept in your Keychain."
        }
    }

    /// The vendors to choose from: those with a model the text-only switch lets through.
    private func vendors(_ assistant: AssistantSession) -> [(id: String, name: String, count: Int)] {
        ModelFilter.vendors(in: modelFilter.textOnly ? assistant.models.filter(\.isTextModel) : assistant.models)
    }

    private func price(_ model: ModelInfo) -> String {
        if model.isFree { return "Free" }
        guard let input = model.promptPricePerMillion, let output = model.completionPrice, output >= 0 else {
            return "Varies"
        }
        return String(format: "$%.2f / $%.2f per M", input, output * 1_000_000)
    }

    private func save() {
        isChecking = true
        Task {
            problem = await controller.assistant.saveKey(newKey)
            isChecking = false
            if problem == nil { newKey = "" }
        }
    }
}
