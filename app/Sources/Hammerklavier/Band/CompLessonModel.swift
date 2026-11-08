import Foundation
import PianoEngine

/// Learning to comp. The band works out what a pianist would play on each chord of the chart, a
/// couple of bars ahead, and the Band page shows it falling onto the keys. In Show Me the band's
/// pianist plays it, so you can watch and listen; in Your Turn it stays out, and each chord you
/// play is marked right, close or wrong, early or late.
///
/// The choices are kept between launches. The band reads them through `BandModel.applySettings`.
@MainActor
@Observable
final class CompLessonModel {
    /// The ways of voicing a chord, in the order they are usually learnt.
    enum Voicing: Int, CaseIterable, Codable, Identifiable {
        case shells = 1, guideTones, threeNote, rootless, triads

        var id: Int { rawValue }

        var title: String {
            switch self {
            case .shells: "Shells"
            case .guideTones: "Guide Tones"
            case .threeNote: "Three Notes"
            case .rootless: "Rootless"
            case .triads: "Triads"
            }
        }

        var help: String {
            switch self {
            case .shells: "Root, third and seventh: the whole chord in three fingers."
            case .guideTones: "Just the third and the seventh, the two notes that say what a chord is. The bass has the root."
            case .threeNote: "The third and seventh with a colour on top: a ninth or a thirteenth."
            case .rootless: "Four notes and no root, the way most jazz pianists comp beside a bass."
            case .triads: "Three-note chords and their inversions, for the plainer styles."
            }
        }
    }

    /// When to play.
    enum Rhythm: Int, CaseIterable, Codable, Identifiable {
        case onTheChange = 0, charleston, anticipate, twoAndFour

        var id: Int { rawValue }

        var title: String {
            switch self {
            case .onTheChange: "On the Change"
            case .charleston: "Charleston"
            case .anticipate: "Anticipate"
            case .twoAndFour: "Two and Four"
            }
        }

        var help: String {
            switch self {
            case .onTheChange: "Each new chord, and each bar, held."
            case .charleston: "On one, and a short one on the and of two."
            case .anticipate: "Each new chord half a beat early: the push that makes a band swing."
            case .twoAndFour: "Short chords on the backbeat."
            }
        }
    }

    /// How the time round is going.
    struct Score: Equatable {
        var judged = 0, right = 0, onTime = 0
        var lastJudged = 0, lastRight = 0, lastOnTime = 0
    }

    private struct Saved: Codable {
        var isOn = false
        var voicing = Voicing.guideTones
        var rhythm = Rhythm.onTheChange
        var yourTurn = false
    }

    private static let savedKey = "compLesson"

    private var saved: Saved {
        didSet {
            if let data = try? JSONEncoder().encode(saved) { UserDefaults.standard.set(data, forKey: Self.savedKey) }
            onChange?()
        }
    }

    /// Called when a choice changes, so the band hears of it.
    @ObservationIgnored var onChange: (() -> Void)?

    /// The hits from a little behind now to two bars ahead, read each frame while the band plays.
    @ObservationIgnored private(set) var hits: [hk_comp_hit] = []
    /// Where the band was when `hits` was read, and when that was.
    @ObservationIgnored private(set) var status = hk_comp_status()
    @ObservationIgnored private(set) var readAt = Date.distantPast
    @ObservationIgnored private var buffer = [hk_comp_hit](repeating: hk_comp_hit(), count: 48)

    /// This time round and the one before. It stays after the band stops, so you can read it.
    private(set) var score = Score()
    /// The keys of the next chord to play, for the keyboard.
    private(set) var target: [Int] = []

    init() {
        if let data = UserDefaults.standard.data(forKey: Self.savedKey),
           let restored = try? JSONDecoder().decode(Saved.self, from: data) {
            saved = restored
        } else {
            saved = Saved()
        }
    }

    var isOn: Bool { saved.isOn }
    var voicing: Voicing { saved.voicing }
    var rhythm: Rhythm { saved.rhythm }
    /// Your turn: the band's pianist stays out and your chords are judged. Otherwise it shows you.
    var yourTurn: Bool { saved.yourTurn }

    func setOn(_ value: Bool) { saved.isOn = value }
    func setVoicing(_ value: Voicing) { saved.voicing = value }
    func setRhythm(_ value: Rhythm) { saved.rhythm = value }
    func setYourTurn(_ value: Bool) { saved.yourTurn = value }

    /// The band's beat at `date`, moving on smoothly from the last reading.
    func beat(at date: Date) -> Double {
        status.beat + min(max(date.timeIntervalSince(readAt), 0), 0.25) * Double(status.tempo) / 60
    }

    func update(from engine: EngineHandle, playing: Bool) {
        guard isOn, playing else {
            if !hits.isEmpty { hits = [] }
            if !target.isEmpty { target = [] }
            return
        }
        var status = hk_comp_status()
        let count = Int(hk_engine_comp_get_hits(engine.pointer, &buffer, Int32(buffer.count), &status))
        hits = Array(buffer.prefix(count))
        self.status = status
        readAt = Date()
        let score = Score(judged: Int(status.judged), right: Int(status.right), onTime: Int(status.on_time),
                          lastJudged: Int(status.last_judged), lastRight: Int(status.last_right),
                          lastOnTime: Int(status.last_on_time))
        if score != self.score { self.score = score }
        // The chord to play next: the first not yet a moment past.
        let next = hits.first { $0.at + 0.25 > status.beat }
        let notes = next.map(Self.notes(of:)) ?? []
        if notes != target { target = notes }
    }

    // MARK: Reading a hit

    static func notes(of hit: hk_comp_hit) -> [Int] {
        withUnsafeBytes(of: hit.notes) { Array($0.bindMemory(to: Int32.self).prefix(Int(hit.count))).map(Int.init) }
    }

    static func played(of hit: hk_comp_hit) -> [Int] {
        withUnsafeBytes(of: hit.played) { Array($0.bindMemory(to: Int32.self).prefix(Int(hit.played_count))).map(Int.init) }
    }

    static func name(of hit: hk_comp_hit) -> String {
        withUnsafeBytes(of: hit.name) { bytes in
            let characters = bytes.bindMemory(to: UInt8.self).prefix { $0 != 0 }
            return String(decoding: characters, as: UTF8.self)
        }
    }
}
