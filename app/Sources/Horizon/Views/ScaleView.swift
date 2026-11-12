import DreamKit
import SwiftUI

/// The scale that plays, at its true pitch: a circle with the piano's twelve notes as faint ticks
/// and the scale's steps where they are tuned, and a table of each step's cents, how far it sits from
/// the piano's note, and what it does. Another scale can be chosen here for any mood.
/// Mock: docs/world-dream-app.md, screen 3.
struct ScaleView: View {
    @Environment(HorizonModel.self) private var model
    @Environment(\.dismiss) private var dismiss

    var body: some View {
        let dream = model.dream
        let scale = TrueScale(dream: dream)
        let tradition = Tradition.of(dream.mood)
        VStack(alignment: .leading, spacing: 18) {
            HStack(alignment: .firstTextBaseline) {
                VStack(alignment: .leading, spacing: 4) {
                    Text((dream.mood?.tradition.isEmpty == false ? dream.mood!.tradition : "Dream mood").uppercased())
                        .font(Typography.groupLabel)
                        .tracking(Typography.groupTracking)
                        .foregroundStyle(tradition.colour)
                    Text(dream.scale?.name ?? dream.mood?.name ?? "")
                        .font(.system(size: 40, weight: .regular, design: .serif))
                        .foregroundStyle(Palette.textPrimary)
                    Text("On \(NoteName.of(scale.home))" + (tuningName(dream).map { " · tuned \($0)" } ?? ""))
                        .font(.system(size: 13))
                        .foregroundStyle(Palette.textSecondary)
                }
                Spacer()
                CloseButton { dismiss() }
            }

            HStack(alignment: .top, spacing: 30) {
                ScaleCircle(dream: dream)
                    .frame(width: 360, height: 360)
                VStack(alignment: .leading, spacing: 12) {
                    DegreeTable(scale: scale, colour: tradition.colour)
                    HStack(spacing: 10) {
                        Text("SCALE")
                            .font(Typography.caption)
                            .tracking(Typography.captionTracking)
                            .foregroundStyle(Palette.textTertiary)
                        Menu {
                            ForEach(families(dream), id: \.self) { family in
                                Section(family.isEmpty ? "This mood" : family) {
                                    ForEach(dream.scales.filter { $0.family == family }) { option in
                                        Button(option.name) { dream.setScale(option.index) }
                                    }
                                }
                            }
                        } label: {
                            Text(dream.scale?.name ?? "Mood's own")
                                .font(Typography.control)
                                .foregroundStyle(Palette.textPrimary)
                                .selectFrame()
                        }
                        .menuStyle(.button)
                        .buttonStyle(.plain)
                        .menuIndicator(.hidden)
                        .fixedSize()
                    }
                    Text("Another scale arrives with the next chord. A raga's or maqam's own tuning stays with its own scale.")
                        .font(.system(size: 11))
                        .foregroundStyle(Palette.textTertiary)
                        .fixedSize(horizontal: false, vertical: true)
                }
            }
        }
        .padding(28)
        .frame(width: 900, height: 560)
        .background(Palette.backgroundBottom)
    }

    private func families(_ dream: DreamModel) -> [String] {
        var seen: [String] = []
        for scale in dream.scales where !seen.contains(scale.family) { seen.append(scale.family) }
        return seen
    }

    private func tuningName(_ dream: DreamModel) -> String? {
        guard dream.scale == nil, let temperament = dream.mood?.temperament, temperament > 0 else { return nil }
        let names = [6: "in just intonation", 7: "in Rast's quarter tones", 8: "in quarter tones", 9: "in Sikah's quarter tones",
                     10: "as a raga is sung", 11: "in slendro", 12: "in pelog"]
        return names[temperament]
    }
}

/// Each step: its note as tuned, its cents above home, how far from the piano's note, and its part.
private struct DegreeTable: View {
    let scale: TrueScale
    let colour: Color

    var body: some View {
        Grid(alignment: .leading, horizontalSpacing: 18, verticalSpacing: 7) {
            GridRow {
                header("Note"); header("Cents"); header("From the piano"); header("Role")
            }
            Divider().overlay(Palette.hairline)
            ForEach(Array(scale.degrees.enumerated()), id: \.offset) { index, degree in
                let off = degree.cents - Double(degree.semitones) * 100
                GridRow {
                    Text(NoteName.tuned(home: scale.home, cents: degree.cents))
                        .font(.system(size: 13, weight: .semibold))
                        .foregroundStyle(abs(off) >= 3 ? colour : Palette.textPrimary)
                    Text(String(format: "%.0f", degree.cents))
                        .font(.system(size: 13).monospacedDigit())
                        .foregroundStyle(Palette.textPrimary)
                    Text(abs(off) < 3 ? "same" : String(format: "%+.0f¢", off))
                        .font(.system(size: 13).monospacedDigit())
                        .foregroundStyle(abs(off) >= 3 ? colour : Palette.textTertiary)
                    Text(role(index, degree))
                        .font(.system(size: 12))
                        .foregroundStyle(Palette.textSecondary)
                }
                .opacity(degree.skipped ? 0.45 : 1)
            }
        }
    }

    private func header(_ text: String) -> some View {
        Text(text).font(.system(size: 11)).foregroundStyle(Palette.textTertiary)
    }

    private func role(_ index: Int, _ degree: DreamModel.Degree) -> String {
        var parts: [String] = []
        if index == 0 { parts.append("Home") }
        if degree.dwell && index != 0 { parts.append("Rested on") }
        if degree.skipped { parts.append("Left out of the melody") }
        if degree.downCents != degree.cents {
            parts.append("Coming down: " + NoteName.tuned(home: scale.home, cents: degree.downCents))
        }
        return parts.joined(separator: " · ")
    }
}
