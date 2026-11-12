import CoreAudio
import Foundation
import PianoEngine

/// Owns a single `hk_engine*` instance and destroys it when the last reference
/// goes away.
///
/// ## Why `@unchecked Sendable` is sound
/// The handle is shared between three threads: the main actor (parameters,
/// mouse/keyboard notes, monitoring), the CoreMIDI receive thread
/// (`sendMIDI`) and the real-time audio thread (`render`). That is safe because:
///  * the stored state is a single immutable `let` pointer (plus an immutable
///    sample rate) — the Swift object itself never mutates after `init`;
///  * `hk_engine.h` guarantees every function except `hk_engine_render` is
///    callable from any thread (events go through a lock-free queue and
///    parameters are atomics), and `render` is only ever called from the one
///    `AVAudioSourceNode` render block owned by `AudioHost`;
///  * `hk_engine_destroy` runs in `deinit`, i.e. only once no thread can hold a
///    reference any more. `AudioHost` additionally stops the audio engine
///    before it drops its reference, so the audio thread can never observe a
///    destroyed engine.
package final class EngineHandle: @unchecked Sendable {
    /// The raw engine pointer. Valid for the lifetime of this object.
    package let pointer: OpaquePointer
    /// Sample rate the engine was created with (fixed for its lifetime).
    package let sampleRate: Double
    /// The largest block the engine was told to expect; the render block splits
    /// larger host requests into chunks of this size.
    package let maxBlockFrames: Int32

    /// Creates an engine. Builds the initial model synchronously (tens of ms).
    /// Returns `nil` if the engine fails to initialise.
    package init?(sampleRate: Double, maxBlockFrames: Int32) {
        guard let pointer = hk_engine_create(sampleRate, maxBlockFrames) else { return nil }
        self.pointer = pointer
        self.sampleRate = sampleRate
        self.maxBlockFrames = maxBlockFrames
    }

    deinit {
        hk_engine_destroy(pointer)
    }

    // MARK: Performance (any thread)

    package func noteOn(_ note: Int, velocity: Float) {
        hk_engine_note_on(pointer, Int32(note), velocity)
    }

    package func noteOff(_ note: Int) {
        hk_engine_note_off(pointer, Int32(note))
    }

    package func setPedal(_ pedal: Pedal, value: Float) {
        hk_engine_set_pedal(pointer, pedal.cValue, value)
    }

    package func allNotesOff() {
        hk_engine_all_notes_off(pointer)
    }

    /// Gives MIDI channel `channel` (1...16) to a part, or back to the keys with nil.
    package func setChannelPart(_ channel: Int, _ part: KeyboardPart?) {
        _ = hk_engine_set_channel_part(pointer, Int32(channel), Int32(part?.rawValue ?? -1))
    }

    /// Forwards raw MIDI 1.0 bytes. Called from the CoreMIDI thread.
    package func sendMIDI(_ bytes: UnsafePointer<UInt8>, count: Int) {
        hk_engine_send_midi(pointer, bytes, Int32(count))
    }

    // MARK: Parameters (any thread)

    package func setParameter(_ index: Int, _ value: Float) {
        hk_engine_set_param(pointer, Int32(index), value)
    }

    package func parameter(_ index: Int) -> Float {
        hk_engine_get_param(pointer, Int32(index))
    }

    // MARK: Parts (any thread except audio; may build the part, a few hundred ms)

    package func setParameter(_ index: Int, _ value: Float, part: KeyboardPart) {
        hk_engine_set_part_param(pointer, part.cValue, Int32(index), value)
    }

    package func parameter(_ index: Int, part: KeyboardPart) -> Float {
        hk_engine_get_part_param(pointer, part.cValue, Int32(index))
    }

    package func setPart(_ part: KeyboardPart, _ layout: PartLayout) {
        var settings = layout.cValue
        hk_engine_set_part(pointer, part.cValue, &settings)
    }

    package func partLayout(_ part: KeyboardPart) -> PartLayout {
        var settings = hk_part_settings()
        hk_engine_get_part(pointer, part.cValue, &settings)
        return PartLayout(settings)
    }

    /// Applies a factory preset as a whole patch. A layered one may build parts.
    @discardableResult
    package func applyWholePreset(_ index: Int) -> Bool {
        hk_engine_apply_preset(pointer, Int32(index))
    }

    package func partStatus(_ part: KeyboardPart) -> hk_part_status {
        var status = hk_part_status()
        hk_engine_get_part_status(pointer, part.cValue, &status)
        return status
    }

    /// Applies a factory preset to one part, leaving the others as they are.
    @discardableResult
    package func applyFactoryPreset(_ index: Int, part: KeyboardPart) -> Bool {
        hk_engine_apply_part_preset(pointer, part.cValue, Int32(index))
    }

    package var morph: Float { hk_engine_get_morph(pointer) }

    package func setMorph(_ value: Float) {
        hk_engine_set_morph(pointer, value)
    }

    // MARK: Recording and playback (any thread except audio)

    package func startCapture() { hk_engine_capture_start(pointer) }

    package func stopCapture() { hk_engine_capture_stop(pointer) }

    package func captureStatus() -> hk_capture_status {
        var status = hk_capture_status()
        hk_engine_capture_get_status(pointer, &status)
        return status
    }

    /// Copies recorded frames into the buffers. One reader only.
    package func readCapturedAudio(left: UnsafeMutablePointer<Float>, right: UnsafeMutablePointer<Float>, maximum: Int) -> Int {
        Int(hk_engine_capture_read_audio(pointer, left, right, Int32(maximum)))
    }

    /// Takes the recorded MIDI messages so far. One reader only.
    package func readCapturedMIDI() -> [hk_midi_event] {
        var result: [hk_midi_event] = []
        var buffer = [hk_midi_event](repeating: hk_midi_event(), count: 1024)
        while true {
            let count = Int(hk_engine_capture_read_midi(pointer, &buffer, Int32(buffer.count)))
            result.append(contentsOf: buffer[0..<count])
            if count < buffer.count { return result }
        }
    }

    /// Encodes messages as a Standard MIDI File, in the click's tempo and meter if it was played to one.
    package static func midiFile(from events: [hk_midi_event], sampleRate: Double, click: (bpm: Double, beatsPerBar: Int)? = nil) -> Data {
        let bpm = click?.bpm ?? 0, beats = Int32(click?.beatsPerBar ?? 4)
        let size = hk_midi_file_encode_in_time(events, Int32(events.count), sampleRate, bpm, beats, nil, 0)
        var bytes = [UInt8](repeating: 0, count: Int(size))
        _ = hk_midi_file_encode_in_time(events, Int32(events.count), sampleRate, bpm, beats, &bytes, size)
        return Data(bytes)
    }

    /// Reads a MIDI file's notes, tempo, meter and key for a score, or nil if it is not a MIDI file.
    package static func score(of data: Data) -> (notes: [hk_score_note], info: hk_score_info)? {
        var info = hk_score_info()
        let count = data.withUnsafeBytes { raw -> Int32 in
            guard let base = raw.bindMemory(to: UInt8.self).baseAddress else { return -1 }
            return hk_midi_file_read_score(base, Int32(raw.count), nil, 0, &info)
        }
        guard count >= 0 else { return nil }
        var notes = [hk_score_note](repeating: hk_score_note(), count: Int(count))
        let written = data.withUnsafeBytes { raw -> Int32 in
            guard let base = raw.bindMemory(to: UInt8.self).baseAddress else { return -1 }
            return hk_midi_file_read_score(base, Int32(raw.count), &notes, count, &info)
        }
        guard written >= 0 else { return nil }
        return (Array(notes.prefix(Int(min(written, count)))), info)
    }

    @discardableResult
    package func loadSequence(_ data: Data) -> Bool {
        data.withUnsafeBytes { buffer in
            guard let bytes = buffer.bindMemory(to: UInt8.self).baseAddress else { return false }
            return hk_engine_player_load(pointer, bytes, Int32(buffer.count))
        }
    }

    package func playSequence() { hk_engine_player_play(pointer) }

    package func stopSequence() { hk_engine_player_stop(pointer) }

    /// Playback speed, 0.25...2; the notes keep their pitch.
    package func setPlaybackSpeed(_ speed: Float) { hk_engine_player_set_speed(pointer, speed) }

    /// A section of the sequence played round and round, in seconds of the sequence.
    package func setPlaybackLoop(_ on: Bool, from start: Double, to end: Double) {
        hk_engine_player_set_loop(pointer, on, start, end)
    }

    /// The practice click. It is never in a take.
    package func setMetronome(_ on: Bool, level: Float, beatsPerBar: Int) {
        hk_engine_set_metronome(pointer, on, level, Int32(beatsPerBar))
    }

    package func playerStatus() -> hk_player_status {
        var status = hk_player_status()
        hk_engine_player_get_status(pointer, &status)
        return status
    }

    // MARK: Looper

    package func loopCommand(_ command: hk_loop_command) { hk_engine_loop_command(pointer, command) }

    package func loopStatus() -> hk_loop_status {
        var status = hk_loop_status()
        hk_engine_loop_get_status(pointer, &status)
        return status
    }

    // MARK: Real-time health

    package func reportDeviceOverload() { hk_engine_report_device_overload(pointer) }
    package func resetHealth() { hk_engine_reset_health(pointer) }
    package func setLoadGuard(_ enabled: Bool) { hk_engine_set_load_guard(pointer, enabled) }

    /// Starts the helper threads that render parts on other cores. Does nothing the second time.
    package func startRenderWorkers(_ count: Int32, callbackSeconds: Double) {
        hk_engine_start_render_workers(pointer, count, callbackSeconds)
    }

    /// Puts the helper threads in the audio device's workgroup, so they share the audio thread's
    /// deadline and its choice of cores.
    package func joinAudioWorkgroup(of device: AudioDeviceID) {
        var address = AudioObjectPropertyAddress(mSelector: kAudioDevicePropertyIOThreadOSWorkgroup,
                                                 mScope: kAudioObjectPropertyScopeGlobal,
                                                 mElement: kAudioObjectPropertyElementMain)
        var workgroup: UnsafeMutableRawPointer?
        var size = UInt32(MemoryLayout<UnsafeMutableRawPointer?>.size)
        guard AudioObjectGetPropertyData(device, &address, 0, nil, &size, &workgroup) == noErr,
              let workgroup else { return }
        hk_engine_set_render_workgroup(pointer, workgroup)
        Unmanaged<AnyObject>.fromOpaque(workgroup).release()  // Core Audio returned it retained
    }

    // MARK: Monitoring (any thread)

    package func status() -> hk_status {
        var status = hk_status()
        hk_engine_get_status(pointer, &status)
        return status
    }

    /// Fills the caller's buffers with per-key levels and held flags.
    /// The buffers must hold at least `HK_NUM_KEYS` entries.
    package func readKeyStates(levels: inout [Float], held: inout [UInt8]) {
        let count = Int32(min(levels.count, held.count))
        _ = hk_engine_get_key_states(pointer, &levels, &held, count)
    }

    /// Copies the most recent `count` mono samples (oldest first) into `buffer`.
    @discardableResult
    package func readScope(into buffer: UnsafeMutablePointer<Float>, count: Int) -> Int {
        Int(hk_engine_read_scope(pointer, buffer, Int32(count)))
    }
}

/// The three piano pedals, in the left-to-right order a pianist sees them.
package enum Pedal: Int, CaseIterable, Identifiable, Sendable {
    case soft, sostenuto, sustain

    package var id: Int { rawValue }

    /// The C enum value used by the engine.
    package var cValue: hk_pedal {
        switch self {
        case .soft: HK_PEDAL_SOFT
        case .sostenuto: HK_PEDAL_SOSTENUTO
        case .sustain: HK_PEDAL_SUSTAIN
        }
    }

    /// Display name.
    package var title: String {
        switch self {
        case .soft: "Una corda"
        case .sostenuto: "Sostenuto"
        case .sustain: "Sustain"
        }
    }
}
