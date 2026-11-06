import Observation
import PianoEngine

/// The looper as the UI sees it.
@MainActor
@Observable
final class LoopModel {
    private(set) var state = HK_LOOP_EMPTY
    /// How far round the loop, 0...1.
    private(set) var progress = 0.0
    private(set) var seconds = 0.0

    func update(from status: hk_loop_status) {
        let newState = hk_loop_state(rawValue: UInt32(status.state))
        if state != newState { state = newState }
        if seconds != status.length_seconds { seconds = status.length_seconds }
        let position = status.length_seconds > 0 ? status.position_seconds / status.length_seconds : 0
        let stepped = (position * 40).rounded() / 40  // whole steps are all the ring shows
        if progress != stepped { progress = stepped }
    }

    /// What pressing the button will do.
    var nextAction: String {
        switch state {
        case HK_LOOP_ARMED: "Cancel"
        case HK_LOOP_RECORDING: "Close the loop"
        case HK_LOOP_PLAYING: "Overdub"
        case HK_LOOP_OVERDUBBING: "Stop overdubbing"
        case HK_LOOP_STOPPED: "Play the loop"
        default: "Arm: the first note starts recording"
        }
    }

    var hasLoop: Bool { state != HK_LOOP_EMPTY && state != HK_LOOP_ARMED }
}
