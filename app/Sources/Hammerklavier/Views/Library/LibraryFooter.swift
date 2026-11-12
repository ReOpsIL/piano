import SwiftUI

/// Bottom of the library: details of the selected preset (full description
/// and every tag) on the left; preset actions and keyboard hints on the right.
///
/// "Save current as…" stores what you hear now (it is not tied to the
/// selection). Rename and Delete act on the *selected* preset and are only
/// enabled for user presets — factory presets are read-only.
struct LibraryFooter: View {
    @Environment(EngineController.self) private var controller
    @State private var isSaving = false
    @State private var isRenaming = false
    @State private var isConfirmingDelete = false
    @State private var newName = ""
    /// The user preset Rename/Delete was invoked on (fixed when the dialog opens).
    @State private var target: PresetReference?

    var body: some View {
        let selected = controller.browser.selectedItem
        HStack(alignment: .center, spacing: 20) {
            details(selected)
                .frame(maxWidth: .infinity, alignment: .leading)
            VStack(alignment: .trailing, spacing: 9) {
                actions(selected)
                hints
            }
        }
        .padding(.horizontal, 18)
        .frame(height: 96)
        .background(Palette.shadow(0.14))
        .alert("Save Current Sound", isPresented: $isSaving) {
            TextField("Preset name", text: $newName)
            Button("Save") { controller.saveUserPreset(named: newName) }
            Button("Cancel", role: .cancel) {}
        } message: {
            Text("Saves what you hear now as a user preset. Saving with the name of one of your presets replaces it.")
        }
        .alert("Rename Preset", isPresented: $isRenaming) {
            TextField("Preset name", text: $newName)
            Button("Rename") {
                if let target { controller.renameUserPreset(target, to: newName) }
            }
            Button("Cancel", role: .cancel) {}
        } message: {
            Text("Names must be unique among your presets.")
        }
        .confirmationDialog("Delete “\(target?.name ?? "")”?", isPresented: $isConfirmingDelete) {
            Button("Delete", role: .destructive) {
                if let target { controller.deleteUserPreset(target) }
            }
        } message: {
            Text("This cannot be undone.")
        }
    }

    // MARK: Details

    @ViewBuilder
    private func details(_ item: LibraryItem?) -> some View {
        if let item {
            VStack(alignment: .leading, spacing: 4) {
                HStack(spacing: 8) {
                    Text(item.name)
                        .font(.system(size: 13, weight: .semibold))
                        .foregroundStyle(Palette.textPrimary)
                        .lineLimit(1)
                    Text(item.category)
                        .font(Typography.caption)
                        .tracking(Typography.captionTracking)
                        .foregroundStyle(Palette.textTertiary)
                        .lineLimit(1)
                }
                Text(item.description)
                    .font(.system(size: 11))
                    .foregroundStyle(Palette.textSecondary)
                    .lineLimit(2)
                    .fixedSize(horizontal: false, vertical: true)
                HStack(spacing: 4) {
                    ForEach(item.tags, id: \.self) { TagChip(text: $0) }
                }
                .lineLimit(1)
            }
            .id(item.reference)
            .transition(.opacity)
            .animation(.easeOut(duration: 0.15), value: item.reference)
        } else {
            Text("Select a preset to see its details.")
                .font(.system(size: 11))
                .foregroundStyle(Palette.textTertiary)
        }
    }

    // MARK: Actions

    private func actions(_ selected: LibraryItem?) -> some View {
        let userTarget = selected?.isUser == true ? selected?.reference : nil
        return HStack(spacing: 8) {
            FooterButton(title: "Save current as…", symbol: "square.and.arrow.down") {
                newName = controller.suggestedPresetName
                isSaving = true
            }
            FooterButton(title: "Rename…", symbol: "pencil", isEnabled: userTarget != nil) {
                target = userTarget
                newName = userTarget?.name ?? ""
                isRenaming = true
            }
            FooterButton(title: "Delete", symbol: "trash", isEnabled: userTarget != nil, isDestructive: true) {
                target = userTarget
                isConfirmingDelete = true
            }
        }
    }

    private var hints: some View {
        HStack(spacing: 10) {
            previewSwitch
            hint("↑↓", "audition")
            hint("←→", "section")
            hint("↩", "keep")
            hint("esc", "close")
        }
    }

    private var previewSwitch: some View {
        LedToggle(title: "Play notes", isOn: controller.preview.isEnabled) {
            controller.preview.isEnabled.toggle()
        }
        .help("Plays a few notes when you choose a sound. Turn this off on stage.")
    }

    private func hint(_ key: String, _ text: String) -> some View {
        HStack(spacing: 4) {
            KeyHint(key)
            Text(text)
                .font(Typography.caption)
                .foregroundStyle(Palette.textTertiary)
        }
    }
}

/// A capsule action button for the library footer (`CapsuleButtonStyle`); a destructive one
/// letters its label in the clip colour.
private struct FooterButton: View {
    let title: String
    let symbol: String
    var isEnabled = true
    var isDestructive = false
    let action: () -> Void

    var body: some View {
        Button(action: action) {
            HStack(spacing: 5) {
                Image(systemName: symbol).font(.system(size: 10, weight: .semibold))
                Text(title)
            }
            .foregroundStyle(isDestructive && isEnabled ? Palette.clip.opacity(0.9) : Palette.textPrimary)
        }
        .buttonStyle(.capsule)
        .focusEffectDisabled()
        .disabled(!isEnabled)
    }
}
