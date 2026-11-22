import SwiftUI
import Voicing

/// Voicing key by key: the key and what it is on the left, every quantity at that key on the
/// right, and the chosen quantity's curve over all 88 keys below.
struct VoicingKeysPage: View {
    var body: some View {
        HStack(spacing: 0) {
            VoicingKeyColumn()
                .frame(width: 272)
            Rectangle().fill(Palette.hairline).frame(width: 1)
            VStack(spacing: 0) {
                VoicingQuantityList()
                Rectangle().fill(Palette.hairline).frame(height: 1)
                VoicingCurvePanel()
                    .frame(height: 210)
            }
        }
        .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .top)
    }
}

// MARK: - The key

private struct VoicingKeyColumn: View {
    @Environment(EngineController.self) private var controller

    var body: some View {
        let voicing = controller.voicing
        ScrollView(.vertical) {
            VStack(alignment: .leading, spacing: 16) {
                keyPicker(voicing)
                playRow(voicing)
                reachRow(voicing)
                Button("Reset This Key", action: voicing.resetKeyEverywhere)
                    .buttonStyle(.capsule)
                    .disabled(!voicing.isVoiced(key: voicing.selectedKey))
                    .help("Every quantity back to neutral at this key, and its neighbours within the reach")
                physics(voicing.physics)
            }
            .padding(16)
        }
        .scrollIndicators(.never)
    }

    private func keyPicker(_ voicing: VoicingModel) -> some View {
        VStack(alignment: .leading, spacing: 6) {
            Text("Key").groupLabelStyle()
            HStack(spacing: 10) {
                Button { voicing.selectedKey -= 1 } label: { Image(systemName: "chevron.left") }
                    .buttonStyle(.capsule)
                    .disabled(voicing.selectedKey == 0)
                    .help("The key below")
                VStack(spacing: 0) {
                    Text(VoicingCurve.keyName(voicing.selectedKey))
                        .font(.system(size: 26, weight: .semibold, design: .rounded))
                        .foregroundStyle(voicing.isVoiced(key: voicing.selectedKey) ? Palette.accentHot : Palette.textPrimary)
                    Text("key \(voicing.selectedKey + 1) · MIDI \(voicing.selectedKey + VoicingCurve.firstMIDINote)")
                        .font(Typography.caption)
                        .foregroundStyle(Palette.textTertiary)
                }
                .frame(minWidth: 90)
                Button { voicing.selectedKey += 1 } label: { Image(systemName: "chevron.right") }
                    .buttonStyle(.capsule)
                    .disabled(voicing.selectedKey == VoicingCurve.keyCount - 1)
                    .help("The key above")
            }
            LedToggle(title: "Follow Playing", isOn: voicing.followsPlaying) { voicing.followsPlaying.toggle() }
                .help("Select each key as you play it")
        }
    }

    private func playRow(_ voicing: VoicingModel) -> some View {
        HStack(spacing: 8) {
            Button {
                voicing.playSelectedKey()
            } label: {
                Label("Play", systemImage: "play.fill")
            }
            .buttonStyle(.capsule)
            .help("Strike the key")
            SegmentedChoice(options: [.init(Float(0.3), "pp"), .init(Float(0.6), "mf"), .init(Float(0.9), "ff")],
                            selection: Binding(get: { voicing.playVelocity }, set: { voicing.playVelocity = $0 }))
                .fixedSize()
        }
    }

    private func reachRow(_ voicing: VoicingModel) -> some View {
        VStack(alignment: .leading, spacing: 6) {
            HStack {
                Text("Reach").groupLabelStyle()
                Spacer()
                Text(voicing.reach == 0 ? "this key only" : "±\(voicing.reach) keys")
                    .font(Typography.readout)
                    .foregroundStyle(Palette.textSecondary)
            }
            TrackSlider(value: Binding(get: { Double(voicing.reach) },
                                       set: { voicing.reach = Int($0.rounded()) }),
                        range: 0...Double(VoicingCurve.maximumReach), resting: 0)
                .help("How many keys on either side share a change, less the further they are. 0 changes one key.")
        }
    }

    @ViewBuilder
    private func physics(_ physics: KeyPhysics?) -> some View {
        VStack(alignment: .leading, spacing: 6) {
            Text("This key").groupLabelStyle()
            if let p = physics {
                Grid(alignment: .leading, horizontalSpacing: 12, verticalSpacing: 4) {
                    row("Pitch", String(format: "%.2f Hz", p.frequency))
                    row("Strings", "\(p.stringCount), \(p.partials) partials")
                    row("Length", String(format: "%.0f mm", p.length * 1000))
                    row("Tension", String(format: "%.0f N", p.tension))
                    row("Stiffness B", String(format: "%.2e", p.inharmonicity))
                    row("Strike point", String(format: "%.3f of the length", p.strikeRatio))
                    row("Hammer", String(format: "%.1f g", p.hammerMassGrams))
                    row("Contact (mf)", String(format: "%.2f ms", p.contactMilliseconds))
                    row("Prompt decay", String(format: "%.1f s", p.promptT60))
                    row("Aftersound", String(format: "%.1f s", p.aftersoundT60))
                }
                .help("The key as the model builds it, with the knobs and the voicing. Decays are T60 of the first partial.")
            } else {
                Text("Working it out…")
                    .font(Typography.knobLabel)
                    .foregroundStyle(Palette.textTertiary)
            }
        }
    }

    private func row(_ name: String, _ value: String) -> some View {
        GridRow {
            Text(name)
                .font(Typography.knobLabel)
                .foregroundStyle(Palette.textSecondary)
            Text(value)
                .font(Typography.readout)
                .foregroundStyle(Palette.textPrimary)
        }
    }
}

// MARK: - The quantities at the key

private struct VoicingQuantityList: View {
    @Environment(EngineController.self) private var controller

    var body: some View {
        let voicing = controller.voicing
        ScrollView(.vertical) {
            VStack(alignment: .leading, spacing: 14) {
                ForEach(voicing.groups, id: \.name) { group in
                    VStack(alignment: .leading, spacing: 4) {
                        Text(group.name).groupLabelStyle()
                        ForEach(group.quantities) { quantity in
                            VoicingQuantityRow(quantity: quantity)
                        }
                    }
                }
            }
            .padding(.horizontal, 18)
            .padding(.vertical, 14)
            .frame(maxWidth: .infinity, alignment: .leading)
        }
        .frame(maxHeight: .infinity)
        .scrollIndicators(.automatic)
    }
}

private struct VoicingQuantityRow: View {
    let quantity: VoicingQuantity
    @Environment(EngineController.self) private var controller
    @State private var isHovering = false

    var body: some View {
        let voicing = controller.voicing
        let amount = voicing.amount(quantity)
        let isSelected = voicing.selectedQuantityID == quantity.id
        let isVoiced = !VoicingCurve.isNeutral(voicing.amounts(quantity))
        HStack(spacing: 12) {
            Button {
                voicing.selectedQuantityID = quantity.id
            } label: {
                HStack(spacing: 6) {
                    LED(isOn: isVoiced, color: Palette.accent, size: 5)
                    Text(quantity.name)
                        .font(Typography.control)
                        .foregroundStyle(isSelected ? Palette.accentHot : Palette.textPrimary)
                    Spacer(minLength: 0)
                }
                .frame(width: 130)
                .contentShape(Rectangle())
            }
            .buttonStyle(.plain)
            .help("\(quantity.details) Click to show its curve over the keys.")
            TrackSlider(value: Binding(get: { Double(amount) },
                                       set: { voicing.set(quantity, to: Float($0)) }),
                        range: -1...1, resting: 0)
            Text(quantity.format(amount))
                .font(Typography.readout)
                .foregroundStyle(amount == 0 ? Palette.textTertiary : Palette.textPrimary)
                .frame(width: 84, alignment: .trailing)
            Button { voicing.resetKey(quantity) } label: {
                Image(systemName: "arrow.counterclockwise")
                    .font(.system(size: 10, weight: .semibold))
                    .foregroundStyle(Palette.textSecondary)
                    .frame(width: 18, height: 18)
                    .contentShape(Rectangle())
            }
            .buttonStyle(.plain)
            .opacity(amount == 0 ? 0 : 1)
            .disabled(amount == 0)
            .help("Back to neutral at this key and within the reach")
        }
        .padding(.vertical, 3)
        .padding(.horizontal, 6)
        .background(
            RoundedRectangle(cornerRadius: 7, style: .continuous)
                .fill(Palette.ink.opacity(isSelected ? 0.06 : (isHovering ? 0.03 : 0)))
        )
        .onHover { isHovering = $0 }
    }
}

// MARK: - The curve

private struct VoicingCurvePanel: View {
    @Environment(EngineController.self) private var controller

    var body: some View {
        let voicing = controller.voicing
        VStack(alignment: .leading, spacing: 8) {
            if let quantity = voicing.selectedQuantity {
                HStack(spacing: 10) {
                    Text(quantity.name).groupLabelStyle()
                    Text(quantity.details)
                        .font(Typography.knobLabel)
                        .foregroundStyle(Palette.textTertiary)
                        .lineLimit(1)
                    Spacer(minLength: 8)
                    Button("Smooth") { voicing.smooth(quantity) }
                        .buttonStyle(.capsule)
                        .disabled(VoicingCurve.isNeutral(voicing.amounts(quantity)))
                        .help("Even out this curve, as a voicer evens out a set of hammers")
                    Button("Flatten") { voicing.resetCurve(quantity) }
                        .buttonStyle(.capsule)
                        .disabled(VoicingCurve.isNeutral(voicing.amounts(quantity)))
                        .help("Every key back to neutral for this quantity")
                }
                VoicingCurveView(quantity: quantity)
                    .recessedWell()
            }
        }
        .padding(.horizontal, 18)
        .padding(.vertical, 12)
    }
}
