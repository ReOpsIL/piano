import SwiftUI

/// Preset display and menu: previous/next arrows around a pill showing the
/// current preset name (with an "edited" dot once anything was changed), and
/// a menu with factory presets, user presets, "Save As…" and "Delete".
struct PresetSelector: View {
    @Environment(EngineController.self) private var controller
    @State private var isSaving = false
    @State private var isConfirmingDelete = false
    @State private var newName = ""

    var body: some View {
        HStack(spacing: 2) {
            arrow("chevron.left") { controller.stepPreset(by: -1) }
            menu
            arrow("chevron.right") { controller.stepPreset(by: 1) }
        }
        .padding(3)
        .recessedWell(cornerRadius: 10)
        .alert("Save Preset", isPresented: $isSaving) {
            TextField("Preset name", text: $newName)
            Button("Save") { controller.saveUserPreset(named: newName) }
            Button("Cancel", role: .cancel) {}
        } message: {
            Text("Saving with an existing name replaces that preset.")
        }
        .confirmationDialog("Delete “\(controller.currentUserPreset?.name ?? "")”?",
                            isPresented: $isConfirmingDelete) {
            Button("Delete", role: .destructive) {
                if let preset = controller.currentUserPreset { controller.deleteUserPreset(preset) }
            }
        }
    }

    private var menu: some View {
        Menu {
            Section("Factory") {
                ForEach(controller.factoryPresets) { preset in
                    Button(preset.name) { controller.loadFactoryPreset(preset) }
                        .help(preset.description)
                }
            }
            if !controller.userPresets.isEmpty {
                Section("User") {
                    ForEach(controller.userPresets) { preset in
                        Button(preset.name) { controller.loadUserPreset(preset) }
                    }
                }
            }
            Divider()
            Button("Save As…") {
                newName = controller.isModified ? "\(controller.presetName) (edited)" : controller.presetName
                isSaving = true
            }
            Button("Delete “\(controller.currentUserPreset?.name ?? "User Preset")”") {
                isConfirmingDelete = true
            }
            .disabled(controller.currentUserPreset == nil)
        } label: {
            HStack(spacing: 8) {
                Circle()
                    .fill(Palette.accent)
                    .frame(width: 5, height: 5)
                    .glow(radius: 3)
                    .opacity(controller.isModified ? 1 : 0)
                    .help("Modified since the preset was loaded")
                Text(controller.presetName)
                    .font(Typography.presetName)
                    .foregroundStyle(Palette.textPrimary)
                    .lineLimit(1)
                Image(systemName: "chevron.up.chevron.down")
                    .font(.system(size: 9, weight: .semibold))
                    .foregroundStyle(Palette.textTertiary)
            }
            .frame(width: 220)
            .padding(.vertical, 6)
            .contentShape(Rectangle())
        }
        .menuStyle(.button)
        .buttonStyle(.plain)
        .menuIndicator(.hidden)
        .focusEffectDisabled()
        .fixedSize()
        .help(currentDescription)
    }

    private var currentDescription: String {
        controller.factoryPresets.first { $0.name == controller.presetName }?.description ?? "Presets"
    }

    private func arrow(_ symbol: String, action: @escaping () -> Void) -> some View {
        Button(action: action) {
            Image(systemName: symbol)
                .font(.system(size: 10, weight: .bold))
                .foregroundStyle(Palette.textSecondary)
                .frame(width: 24, height: 24)
                .contentShape(Rectangle())
        }
        .buttonStyle(.plain)
        .focusEffectDisabled()
    }
}
