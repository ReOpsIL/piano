import Foundation

/// What the listener is doing, the first choice in Horizon. It sets the shape of the music: which
/// moods suit it, and how long a session runs.
///
/// Until the world moods exist (docs/world-dream-app.md, phase 2), a session offers the Dream moods
/// that suit it. A mood is named here, not numbered, so the engine can add and reorder moods freely;
/// a name the engine does not have is skipped.
enum Session: String, CaseIterable, Identifiable, Codable {
    case focus, yoga, relax, meditate, sleep

    var id: String { rawValue }

    var title: String {
        switch self {
        case .focus: "Focus"
        case .yoga: "Yoga"
        case .relax: "Relax"
        case .meditate: "Meditate"
        case .sleep: "Sleep"
        }
    }

    /// One line on what it is for, under its name.
    var summary: String {
        switch self {
        case .focus: "Work and coding. Steady, nothing sudden."
        case .yoga: "Slow and even, paced for breathing."
        case .relax: "Phrases drifting over a pad or a drone."
        case .meditate: "Drone first, few notes, room to breathe."
        case .sleep: "Darker and slower, and fades out on a timer."
        }
    }

    /// The moods that suit it, best first: Dream's own and those of other traditions.
    var moodNames: [String] {
        switch self {
        case .focus: ["Drift", "Slendro", "Hirajoshi", "Rast", "Ocean", "Morning", "Deep Space"]
        case .yoga: ["Keherwa Morning", "Teental Kafi", "Breathe", "Hijaz", "Hamsadhwani"]
        case .relax: ["Yaman", "Bayati", "Highland", "Pelog", "Ocean", "Fireside", "Nahawand"]
        case .meditate: ["Meditation", "Bhairav", "Miyako-bushi", "Saba", "Sikah", "Deep Space"]
        case .sleep: ["Sleep", "Malkauns", "Bageshree", "Night", "Snowfall", "Tinnitus Sleep"]
        }
    }

    /// The lengths offered, in minutes; 0 goes on until stopped. The first is the default.
    var timers: [Int] {
        switch self {
        case .focus: [50, 25, 90, 0]
        case .yoga: [60, 30, 90, 0]
        case .relax: [0, 30, 60]
        case .meditate: [20, 10, 30, 0]
        case .sleep: [60, 30, 90]
        }
    }

    /// How busy the music is: Focus and Meditate stay sparse so they keep out of the way.
    var density: Float {
        switch self {
        case .focus: 0.4
        case .yoga: 0.45
        case .relax: 0.55
        case .meditate: 0.3
        case .sleep: 0.35
        }
    }

    /// "50 min", or "Endless" for 0.
    static func timerTitle(_ minutes: Int) -> String { minutes == 0 ? "Endless" : "\(minutes) min" }
}
