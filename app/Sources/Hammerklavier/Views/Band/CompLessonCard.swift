import SwiftUI

/// A comping lesson's choices: how to voice the chords, when to play them, whose turn it is, and
/// how the time round is going.
struct CompLessonCard: View {
    let lesson: CompLessonModel

    var body: some View {
        VStack(alignment: .leading, spacing: 8) {
            HStack(alignment: .bottom, spacing: 10) {
                BandMenu(title: "Voicing", value: lesson.voicing.title, id: "comp-voicing", width: 150,
                         sections: [("", CompLessonModel.Voicing.allCases.map { ($0.rawValue, $0.title) })],
                         selected: lesson.voicing.rawValue) { lesson.setVoicing(CompLessonModel.Voicing(rawValue: $0) ?? .guideTones) }
                    .help(lesson.voicing.help)
                BandMenu(title: "Rhythm", value: lesson.rhythm.title, id: "comp-rhythm", width: 150,
                         sections: [("", CompLessonModel.Rhythm.allCases.map { ($0.rawValue, $0.title) })],
                         selected: lesson.rhythm.rawValue) { lesson.setRhythm(CompLessonModel.Rhythm(rawValue: $0) ?? .onTheChange) }
                    .help(lesson.rhythm.help)
                TurnSwitch(yourTurn: lesson.yourTurn) { lesson.setYourTurn($0) }
                Spacer(minLength: 0)
                ScoreView(score: lesson.score)
            }
            Text(tip)
                .font(.system(size: 11))
                .foregroundStyle(Palette.textTertiary)
                .lineLimit(2)
                .fixedSize(horizontal: false, vertical: true)
        }
    }

    private var tip: String {
        let turn = lesson.yourTurn
            ? "Play the green keys as each chord lands; a note two chords share can stay down."
            : "Watch the keys and listen, or play along: what you play is marked too."
        return "\(lesson.voicing.help) \(lesson.rhythm.help) \(turn)"
    }
}

/// Show Me or Your Turn, as two halves of one capsule.
private struct TurnSwitch: View {
    let yourTurn: Bool
    let choose: (Bool) -> Void

    var body: some View {
        HStack(spacing: 0) {
            half("SHOW ME", symbol: "eye", selected: !yourTurn) { choose(false) }
                .help("The band's pianist plays each chord as it falls, so you can watch and listen.")
            half("YOUR TURN", symbol: "hand.raised", selected: yourTurn) { choose(true) }
                .help("The pianist stays out: you play each chord, and it is marked right, close or wrong, early or late.")
        }
        .background(Capsule().fill(Palette.well))
        .overlay(Capsule().strokeBorder(Palette.accent.opacity(0.3), lineWidth: 1))
        .clipShape(Capsule())
    }

    private func half(_ title: String, symbol: String, selected: Bool, action: @escaping () -> Void) -> some View {
        Button(action: action) {
            HStack(spacing: 5) {
                Image(systemName: symbol)
                    .font(.system(size: 10, weight: .semibold))
                Text(title)
                    .font(Typography.groupLabel)
                    .tracking(1.0)
                    .fixedSize()
            }
            .foregroundStyle(selected ? Palette.led : Palette.textSecondary)
            .padding(.horizontal, 12)
            .frame(height: BandCapsule.height)
            .background(selected ? Palette.led.opacity(0.12) : .clear)
            .contentShape(Rectangle())
        }
        .buttonStyle(.plain)
        .focusEffectDisabled()
        .accessibilityLabel(title.capitalized)
        .accessibilityAddTraits(selected ? .isSelected : [])
    }
}

/// How many chords came out right, and on time, this time round and the last.
private struct ScoreView: View {
    let score: CompLessonModel.Score

    var body: some View {
        if score.judged > 0 || score.lastJudged > 0 {
            VStack(alignment: .trailing, spacing: 2) {
                line("THIS TIME", judged: score.judged, right: score.right, onTime: score.onTime)
                if score.lastJudged > 0 {
                    line("LAST TIME", judged: score.lastJudged, right: score.lastRight, onTime: score.lastOnTime)
                }
            }
            .help("Chords played with the right notes, and within 70 ms of the beat. Right notes in another order count as right.")
        }
    }

    private func line(_ title: String, judged: Int, right: Int, onTime: Int) -> some View {
        HStack(spacing: 6) {
            Text(title)
                .font(Typography.caption)
                .foregroundStyle(Palette.textTertiary)
            Text("\(right) of \(judged) right · \(onTime) on time")
                .font(Typography.readout)
                .foregroundStyle(judged > 0 && right == judged ? Palette.led : Palette.textSecondary)
        }
    }
}
