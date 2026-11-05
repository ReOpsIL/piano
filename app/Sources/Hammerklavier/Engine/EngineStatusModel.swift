import Foundation
import Observation
import PianoEngine

/// Slow-moving engine status shown as text and pedal positions.
///
/// Every setter is guarded by an equality check in `update`, because
/// `@Observable` notifies on *every* assignment — without the guard, polling
/// at 60 Hz would re-render the readouts 60 times a second for nothing.
@MainActor
@Observable
final class EngineStatusModel {
    private(set) var activeVoices = 0
    /// Render load in percent (rounded, refreshed a few times per second so it is readable).
    private(set) var cpuPercent = 0
    private(set) var sustain: Float = 0
    private(set) var sostenuto: Float = 0
    private(set) var soft: Float = 0
    private(set) var rebuilding = false
    private(set) var sampleRate: Double = 0

    @ObservationIgnored private var lastCPUUpdate = Date.distantPast

    /// Pedal position for a given pedal.
    func value(of pedal: Pedal) -> Float {
        switch pedal {
        case .soft: soft
        case .sostenuto: sostenuto
        case .sustain: sustain
        }
    }

    func update(from status: hk_status, now: Date) {
        if activeVoices != Int(status.active_voices) { activeVoices = Int(status.active_voices) }
        // Throttle the CPU readout to 4 Hz: a number changing at 60 Hz is unreadable.
        if now.timeIntervalSince(lastCPUUpdate) > 0.25 {
            lastCPUUpdate = now
            let cpu = Int((status.cpu_load * 100).rounded())
            if cpuPercent != cpu { cpuPercent = cpu }
        }
        // Quantise pedal positions so sensor noise doesn't cause redraws.
        let sus = (status.sustain_pedal * 64).rounded() / 64
        let sos = (status.sostenuto_pedal * 64).rounded() / 64
        let sft = (status.soft_pedal * 64).rounded() / 64
        if sustain != sus { sustain = sus }
        if sostenuto != sos { sostenuto = sos }
        if soft != sft { soft = sft }
        if rebuilding != status.rebuilding { rebuilding = status.rebuilding }
        if sampleRate != status.sample_rate { sampleRate = status.sample_rate }
    }
}
