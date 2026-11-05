import Foundation
import Observation

/// The transport as the UI sees it.
@MainActor
@Observable
final class TakeModel {
    /// Formats saved with the next take.
    var formats = TakeFormats()
    private(set) var isRecording = false
    private(set) var isPlaying = false
    /// Seconds into the take being recorded, or the sequence being played.
    private(set) var seconds = 0.0
    /// Length of the loaded sequence, 0 if none.
    private(set) var loadedLength = 0.0
    /// Name of the loaded take.
    var loadedName: String?
    /// The last thing worth telling the player about a take.
    var message: String?

    func update(isRecording: Bool, isPlaying: Bool, seconds: Double, loadedLength: Double) {
        if self.isRecording != isRecording { self.isRecording = isRecording }
        if self.isPlaying != isPlaying { self.isPlaying = isPlaying }
        // Whole tenths are all the display shows, so nothing redraws in between.
        let tenths = (seconds * 10).rounded(.down) / 10
        if self.seconds != tenths { self.seconds = tenths }
        if self.loadedLength != loadedLength { self.loadedLength = loadedLength }
    }
}
