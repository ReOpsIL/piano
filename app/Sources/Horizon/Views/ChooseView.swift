import DreamKit
import SwiftUI

/// Choosing the music: the session, then a tradition, then one of its moods. Ragas carry their time
/// of day, and one that suits the hour is suggested. Mock: docs/world-dream-app.md, screen 2.
struct ChooseView: View {
    @Environment(HorizonModel.self) private var model
    @Environment(\.dismiss) private var dismiss
    @State private var tradition: Tradition = Tradition.all[1]

    var body: some View {
        let dream = model.dream
        VStack(alignment: .leading, spacing: 20) {
            HStack {
                Text("What are you doing?")
                    .font(.system(size: 30, weight: .regular, design: .serif))
                    .foregroundStyle(Palette.textPrimary)
                Spacer()
                CloseButton { dismiss() }
            }
            SessionPicker()

            HStack(alignment: .top, spacing: 24) {
                VStack(alignment: .leading, spacing: 10) {
                    caption("TRADITIONS")
                    LazyVGrid(columns: Array(repeating: GridItem(.flexible(), spacing: 10), count: 3), spacing: 10) {
                        ForEach(Tradition.all) { item in
                            TraditionCard(tradition: item, count: moods(of: item).count, isOn: item == tradition) {
                                tradition = item
                            }
                        }
                    }
                }
                .frame(maxWidth: .infinity, alignment: .topLeading)

                VStack(alignment: .leading, spacing: 10) {
                    caption(tradition.title.uppercased())
                    if let suggestion = moods(of: tradition).first(where: { RagaTime.suits($0) }) {
                        HStack(spacing: 8) {
                            LED(isOn: true, size: 6)
                            Text("Now, \(Date().formatted(date: .omitted, time: .shortened)): \(suggestion.name) suits the hour")
                                .font(.system(size: 12))
                                .foregroundStyle(Palette.textPrimary)
                        }
                        .padding(10)
                        .frame(maxWidth: .infinity, alignment: .leading)
                        .background(RoundedRectangle(cornerRadius: 8).fill(tradition.colour.opacity(0.12)))
                    }
                    ScrollView {
                        VStack(spacing: 2) {
                            ForEach(moods(of: tradition)) { mood in
                                MoodRow(mood: mood, colour: tradition.colour, isOn: mood.index == dream.saved.mood) {
                                    dream.choose(mood: mood.index)
                                    dismiss()
                                }
                            }
                        }
                    }
                }
                .frame(width: 360)
            }
        }
        .padding(28)
        .frame(width: 1020, height: 600)
        .background(Palette.backgroundBottom)
        .onAppear { tradition = Tradition.of(model.dream.mood) }
    }

    private func moods(of tradition: Tradition) -> [DreamModel.Mood] {
        model.dream.moods.filter { $0.tradition == tradition.id }
    }

    private func caption(_ text: String) -> some View {
        Text(text)
            .font(Typography.caption)
            .tracking(Typography.captionTracking)
            .foregroundStyle(Palette.textTertiary)
    }
}

private struct TraditionCard: View {
    let tradition: Tradition
    let count: Int
    let isOn: Bool
    let action: () -> Void

    var body: some View {
        Button(action: action) {
            VStack(alignment: .leading, spacing: 6) {
                Capsule().fill(tradition.colour).frame(width: 28, height: 4)
                Text(tradition.title)
                    .font(.system(size: 15, weight: .semibold))
                    .foregroundStyle(Palette.textPrimary)
                Text(tradition.summary)
                    .font(.system(size: 11))
                    .foregroundStyle(Palette.textSecondary)
                    .fixedSize(horizontal: false, vertical: true)
                Spacer(minLength: 0)
                Text(count == 1 ? "1 mood" : "\(count) moods")
                    .font(Typography.readout)
                    .foregroundStyle(Palette.textTertiary)
            }
            .padding(14)
            .frame(maxWidth: .infinity, minHeight: 108, alignment: .topLeading)
            .background(RoundedRectangle(cornerRadius: 12, style: .continuous)
                .fill(isOn ? tradition.colour.opacity(0.12) : Palette.well))
            .overlay(RoundedRectangle(cornerRadius: 12, style: .continuous)
                .strokeBorder(isOn ? tradition.colour : Palette.hairline, lineWidth: 1))
        }
        .buttonStyle(.plain)
        .accessibilityAddTraits(isOn ? .isSelected : [])
    }
}

private struct MoodRow: View {
    let mood: DreamModel.Mood
    let colour: Color
    let isOn: Bool
    let action: () -> Void
    @State private var isHovering = false

    var body: some View {
        Button(action: action) {
            HStack(alignment: .top, spacing: 10) {
                VStack(alignment: .leading, spacing: 3) {
                    HStack(spacing: 6) {
                        Text(mood.name)
                            .font(.system(size: 14, weight: .semibold))
                            .foregroundStyle(isOn ? colour : Palette.textPrimary)
                        if !mood.cycle.isEmpty {
                            Text(mood.cycle)
                                .font(Typography.readout)
                                .foregroundStyle(Palette.textTertiary)
                        }
                    }
                    Text(mood.description)
                        .font(.system(size: 11))
                        .foregroundStyle(Palette.textSecondary)
                        .fixedSize(horizontal: false, vertical: true)
                }
                Spacer(minLength: 0)
                if let time = RagaTime.label(of: mood) {
                    Text(time)
                        .font(Typography.readout)
                        .foregroundStyle(RagaTime.suits(mood) ? colour : Palette.textTertiary)
                }
            }
            .padding(10)
            .frame(maxWidth: .infinity, alignment: .leading)
            .background(RoundedRectangle(cornerRadius: 8)
                .fill(isOn ? colour.opacity(0.10) : isHovering ? Palette.ink.opacity(0.05) : .clear))
        }
        .buttonStyle(.plain)
        .onHover { isHovering = $0 }
    }
}
