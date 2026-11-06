import AVFoundation
import Observation

/// One recorded demo in the app's resources.
struct Demo: Identifiable, Hashable, Sendable {
    let file: String
    let title: String
    let summary: String

    var id: String { file }

    /// In the order they are listed: the most striking first.
    static let all = [
        Demo(file: "nebula", title: "Nebula", summary: "Particle clouds, a synth peak and a felt piano"),
        Demo(file: "neon_drive", title: "Neon Drive", summary: "Synthwave: sequences, stabs and a soaring lead"),
        Demo(file: "cathedral", title: "Cathedral", summary: "Bach's Toccata opening, then pipes, choir and bells"),
        Demo(file: "paris_night", title: "Paris Night", summary: "An accordion waltz in a riverside cafe"),
        Demo(file: "blue_hour", title: "Blue Hour", summary: "Tines, vibes and a walking bass after midnight"),
        Demo(file: "rain_room", title: "Rain Room", summary: "Felt piano, rain on the roof and falling snow"),
        Demo(file: "prelude_in_c", title: "Prelude in C", summary: "Bach on the Midnight Grand"),
    ]

    /// Finds the file itself, because SwiftPM's `Bundle.module` only looks where the app was built,
    /// and stops the app if the bundle has moved into `Contents/Resources`.
    var url: URL? {
        let bundleName = "Hammerklavier_Hammerklavier.bundle"
        let roots = [Bundle.main.resourceURL, Bundle.main.bundleURL, Bundle.main.executableURL?.deletingLastPathComponent()]
        for root in roots.compactMap({ $0 }) {
            let candidate = root.appendingPathComponent(bundleName).appendingPathComponent("Demos/\(file).m4a")
            if FileManager.default.fileExists(atPath: candidate.path) { return candidate }
        }
        return nil
    }
}

/// Plays the demos. They are recordings, so they go straight to the output, and the engine and the
/// selected sound are left alone. Playing the keyboard over one is fine.
@MainActor
@Observable
final class DemoPlayer: NSObject {
    private(set) var playing: Demo?
    /// How far through, 0...1.
    private(set) var progress = 0.0

    @ObservationIgnored private var player: AVAudioPlayer?
    @ObservationIgnored private var ticker: Task<Void, Never>?

    /// Starts `demo`, or stops it if it is already playing.
    func toggle(_ demo: Demo) {
        if playing == demo {
            stop()
        } else {
            play(demo)
        }
    }

    func stop() {
        ticker?.cancel()
        ticker = nil
        player?.stop()
        player = nil
        playing = nil
        progress = 0
    }

    private func play(_ demo: Demo) {
        stop()
        guard let url = demo.url, let player = try? AVAudioPlayer(contentsOf: url), player.play() else { return }
        self.player = player
        playing = demo
        ticker = Task { @MainActor [weak self] in
            while !Task.isCancelled {
                try? await Task.sleep(for: .milliseconds(200))
                guard let self, let player = self.player else { return }
                guard player.isPlaying else {
                    self.stop()
                    return
                }
                self.progress = player.currentTime / max(player.duration, 0.001)
            }
        }
    }
}
