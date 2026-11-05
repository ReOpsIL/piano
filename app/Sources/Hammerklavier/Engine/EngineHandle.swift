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
final class EngineHandle: @unchecked Sendable {
    /// The raw engine pointer. Valid for the lifetime of this object.
    let pointer: OpaquePointer
    /// Sample rate the engine was created with (fixed for its lifetime).
    let sampleRate: Double
    /// The largest block the engine was told to expect; the render block splits
    /// larger host requests into chunks of this size.
    let maxBlockFrames: Int32

    /// Creates an engine. Builds the initial model synchronously (tens of ms).
    /// Returns `nil` if the engine fails to initialise.
    init?(sampleRate: Double, maxBlockFrames: Int32) {
        guard let pointer = hk_engine_create(sampleRate, maxBlockFrames) else { return nil }
        self.pointer = pointer
        self.sampleRate = sampleRate
        self.maxBlockFrames = maxBlockFrames
    }

    deinit {
        hk_engine_destroy(pointer)
    }

    // MARK: Performance (any thread)

    func noteOn(_ note: Int, velocity: Float) {
        hk_engine_note_on(pointer, Int32(note), velocity)
    }

    func noteOff(_ note: Int) {
        hk_engine_note_off(pointer, Int32(note))
    }

    func setPedal(_ pedal: Pedal, value: Float) {
        hk_engine_set_pedal(pointer, pedal.cValue, value)
    }

    func allNotesOff() {
        hk_engine_all_notes_off(pointer)
    }

    /// Forwards raw MIDI 1.0 bytes. Called from the CoreMIDI thread.
    func sendMIDI(_ bytes: UnsafePointer<UInt8>, count: Int) {
        hk_engine_send_midi(pointer, bytes, Int32(count))
    }

    // MARK: Parameters (any thread)

    func setParameter(_ index: Int, _ value: Float) {
        hk_engine_set_param(pointer, Int32(index), value)
    }

    func parameter(_ index: Int) -> Float {
        hk_engine_get_param(pointer, Int32(index))
    }

    func resetParameters() {
        hk_engine_reset_params(pointer)
    }

    @discardableResult
    func applyFactoryPreset(_ index: Int) -> Bool {
        hk_engine_apply_preset(pointer, Int32(index))
    }

    // MARK: Monitoring (any thread)

    func status() -> hk_status {
        var status = hk_status()
        hk_engine_get_status(pointer, &status)
        return status
    }

    /// Fills the caller's buffers with per-key levels and held flags.
    /// The buffers must hold at least `HK_NUM_KEYS` entries.
    func readKeyStates(levels: inout [Float], held: inout [UInt8]) {
        let count = Int32(min(levels.count, held.count))
        _ = hk_engine_get_key_states(pointer, &levels, &held, count)
    }

    /// Copies the most recent `count` mono samples (oldest first) into `buffer`.
    @discardableResult
    func readScope(into buffer: UnsafeMutablePointer<Float>, count: Int) -> Int {
        Int(hk_engine_read_scope(pointer, buffer, Int32(count)))
    }
}

/// The three piano pedals, in the left-to-right order a pianist sees them.
enum Pedal: Int, CaseIterable, Identifiable, Sendable {
    case soft, sostenuto, sustain

    var id: Int { rawValue }

    /// The C enum value used by the engine.
    var cValue: hk_pedal {
        switch self {
        case .soft: HK_PEDAL_SOFT
        case .sostenuto: HK_PEDAL_SOSTENUTO
        case .sustain: HK_PEDAL_SUSTAIN
        }
    }

    /// Display name.
    var title: String {
        switch self {
        case .soft: "Una corda"
        case .sostenuto: "Sostenuto"
        case .sustain: "Sustain"
        }
    }
}
