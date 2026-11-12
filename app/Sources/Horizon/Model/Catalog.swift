import DreamKit
import Foundation
import SwiftUI

/// The traditions Horizon offers, in order, with what the Choose screen says about each. A mood
/// belongs to one by its `tradition` (an empty one is Dream's own).
struct Tradition: Identifiable, Hashable {
    let id: String
    let title: String
    let summary: String
    /// Its accent, used for its card, captions and the Flow view.
    let colour: Color

    static let all: [Tradition] = [
        Tradition(id: "", title: "Dream", summary: "Hammerklavier's own: piano, pads and bells in Western modes",
                  colour: Color(red: 0.91, green: 0.66, blue: 0.29)),
        Tradition(id: "Hindustani raga", title: "Hindustani", summary: "Ragas of North India over a tanpura, by time of day",
                  colour: Color(red: 0.96, green: 0.58, blue: 0.24)),
        Tradition(id: "Carnatic raga", title: "Carnatic", summary: "Ragas of South India, curved with gamaka",
                  colour: Color(red: 0.94, green: 0.75, blue: 0.38)),
        Tradition(id: "Arabic maqam", title: "Arabic maqam", summary: "Quarter tones: Rast, Bayati, Saba, Sikah…",
                  colour: Color(red: 0.37, green: 0.76, blue: 0.71)),
        Tradition(id: "Gamelan", title: "Gamelan", summary: "Slendro and pelog, bronze keys and gongs",
                  colour: Color(red: 0.79, green: 0.54, blue: 0.29)),
        Tradition(id: "Japanese", title: "Japanese", summary: "Koto scales by the water and the temple",
                  colour: Color(red: 0.90, green: 0.55, blue: 0.55)),
        Tradition(id: "Celtic", title: "Celtic", summary: "Modes on harp over a drone like the pipes'",
                  colour: Color(red: 0.55, green: 0.79, blue: 0.54)),
    ]

    static func of(_ mood: DreamModel.Mood?) -> Tradition {
        all.first { $0.id == (mood?.tradition ?? "") } ?? all[0]
    }
}

/// When a raga is played, as Hindustani practice has it: a span of the day, in hours from midnight.
/// Bhairavi may close any concert, so it has none.
enum RagaTime {
    private static let spans: [String: (from: Int, to: Int, label: String)] = [
        "Bhairav": (4, 7, "Dawn"),
        "Todi": (7, 10, "Morning"),
        "Keherwa Morning": (7, 11, "Morning"),
        "Teental Kafi": (21, 24, "Late evening"),
        "Yaman": (18, 21, "Evening"),
        "Bageshree": (21, 24, "Late evening"),
        "Malkauns": (0, 3, "Deep night"),
    ]

    /// "Evening", or nil for a mood with no time of its own.
    static func label(of mood: DreamModel.Mood) -> String? { spans[mood.name]?.label }

    /// True if the mood's time is now.
    static func suits(_ mood: DreamModel.Mood, at date: Date = Date()) -> Bool {
        guard let span = spans[mood.name] else { return false }
        let hour = Calendar.current.component(.hour, from: date)
        return hour >= span.from && hour < span.to
    }
}

/// Note names for the circles and tables: a pitch class from C, and how far a tuned note sits from
/// the piano's ("E ½♭" for a quarter tone flat, "A +40¢" otherwise).
enum NoteName {
    static let names = ["C", "D♭", "D", "E♭", "E", "F", "F♯", "G", "A♭", "A", "B♭", "B"]

    static func of(_ pitchClass: Int) -> String { names[((pitchClass % 12) + 12) % 12] }

    /// The name of a note `cents` above `home`, as tuned.
    static func tuned(home: Int, cents: Double) -> String {
        let nearest = Int((cents / 100).rounded())
        let off = cents - Double(nearest) * 100
        // A quarter tone off the piano's note it is nearest: E ½♭ is 50 cents under E.
        if abs(off + 50) < 6 { return of(home + nearest) + " ½♭" }
        if abs(off - 50) < 6 { return of(home + nearest) + " ½♯" }
        let name = of(home + nearest)
        return abs(off) < 3 ? name : name + String(format: " %+.0f¢", off)
    }
}
