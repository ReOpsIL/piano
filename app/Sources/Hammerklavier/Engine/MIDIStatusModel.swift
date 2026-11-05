import Foundation
import Observation

/// MIDI connection state for the header indicator.
@MainActor
@Observable
final class MIDIStatusModel {
    /// Display names of the connected MIDI sources.
    var sourceNames: [String] = []
    /// True for a short moment after any incoming channel message.
    private(set) var activity = false

    @ObservationIgnored private var lastCount: UInt64 = 0
    @ObservationIgnored private var lastActivity = Date.distantPast

    /// Turns the MIDI thread's monotonically increasing event counter into an
    /// LED flash. Polling a counter (instead of pushing every event to the main
    /// actor) bounds UI work to the poll rate no matter how dense the MIDI is.
    func update(eventCount: UInt64, now: Date) {
        if eventCount != lastCount {
            lastCount = eventCount
            lastActivity = now
        }
        let lit = now.timeIntervalSince(lastActivity) < 0.08
        if lit != activity { activity = lit }
    }
}
