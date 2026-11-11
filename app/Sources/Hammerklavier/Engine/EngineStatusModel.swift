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
    /// The slowest recent callback as a percentage of its deadline. Above 100 is a click.
    private(set) var peakPercent = 0
    /// Clicks counted so far: the larger of the engine's missed deadlines and the device's reports,
    /// since one click usually shows up in both.
    private(set) var overloads = 0
    /// Notes the load guard faded out to avoid a click.
    private(set) var shedVoices = 0
    private(set) var renderThreads = 1
    /// What the output is really doing.
    var output = AudioOutputInfo()
    /// The output devices connected now, for the meter's panel.
    var outputDevices: [AudioDeviceInfo] = []
    /// The device the player chose, by UID, or nil for the system's default.
    var outputDeviceUID: String?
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
            let peak = Int((status.peak_load * 100).rounded())
            if peakPercent != peak { peakPercent = peak }
            if shedVoices != Int(status.shed_voices) { shedVoices = Int(status.shed_voices) }
            if renderThreads != Int(status.render_threads) { renderThreads = Int(status.render_threads) }
        }
        // Not throttled: a click should show at once.
        let counted = Int(max(status.missed_deadlines, status.device_overloads))
        if overloads != counted { overloads = counted }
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
