import AVFoundation
import AudioToolbox
import CoreAudio
import PianoEngine

/// Runs the audio output: an `AVAudioEngine` whose only source is an
/// `AVAudioSourceNode` that calls `hk_engine_render` directly.
///
/// ## Threading
/// `AudioHost` lives on the main actor. The render block it installs runs on
/// Core Audio's real-time I/O thread and touches nothing but the immutable
/// `EngineHandle` it captured and the buffers it is given: no allocation, no
/// locks, no Objective-C messaging, no actor hops. The block is built in a
/// `nonisolated` static function so that Swift 6 does not infer main-actor
/// isolation for it (which would insert a runtime executor check and trap on
/// the audio thread).
///
/// ## Device changes
/// When the output device or its sample rate changes, `AVAudioEngine` stops
/// and posts `AVAudioEngineConfigurationChange`. We then tear the graph down
/// completely and build a new one at the new rate, asking the owner for an
/// engine at that rate (the hk_engine's rate is fixed at creation, so the
/// owner may create a fresh one and copy the parameters over).
@MainActor
final class AudioHost {
    /// Provides an engine for a given sample rate. Called on the main actor
    /// while no audio is running.
    typealias EngineProvider = (_ sampleRate: Double) -> EngineHandle?

    /// Desired hardware I/O buffer, in frames (~5 ms at 48 kHz).
    static let preferredIOBufferFrames: UInt32 = 256
    /// Largest block we promise the engine; larger host requests are chunked.
    static let maxBlockFrames: Int32 = 4096

    private let engineProvider: EngineProvider
    private var audioEngine: AVAudioEngine?
    private var sourceNode: AVAudioSourceNode?
    /// The engine currently being rendered; kept so it outlives the render block's use.
    private var renderingEngine: EngineHandle?
    private var configurationObserver: NSObjectProtocol?

    /// Human-readable description of the last start failure, if any.
    private(set) var lastError: String? {
        didSet { onErrorChange?(lastError) }
    }
    /// Called on the main actor whenever `lastError` changes (including after
    /// automatic rebuilds on device changes).
    var onErrorChange: ((String?) -> Void)?

    init(engineProvider: @escaping EngineProvider) {
        self.engineProvider = engineProvider
    }

    /// Builds the graph and starts audio. Safe to call again to rebuild.
    func start() {
        stop()

        let engine = AVAudioEngine()
        let output = engine.outputNode
        let hardwareRate = output.outputFormat(forBus: 0).sampleRate
        let sampleRate = hardwareRate > 0 ? hardwareRate : 48_000

        guard let pianoEngine = engineProvider(sampleRate) else {
            lastError = "The piano engine could not be created."
            return
        }
        guard let format = AVAudioFormat(commonFormat: .pcmFormatFloat32, sampleRate: sampleRate,
                                         channels: 2, interleaved: false) else {
            lastError = "Unsupported output format."
            return
        }

        Self.setIOBufferSize(Self.preferredIOBufferFrames, on: output)

        let node = AVAudioSourceNode(format: format, renderBlock: Self.makeRenderBlock(for: pianoEngine))
        engine.attach(node)
        engine.connect(node, to: engine.mainMixerNode, format: format)
        engine.connect(engine.mainMixerNode, to: output, format: nil)
        if DebugLaunchOptions.isMuted { engine.mainMixerNode.outputVolume = 1e-5 }  // exactly 0 stops the pull
        engine.prepare()

        do {
            try engine.start()
            lastError = nil
        } catch {
            lastError = "Audio output failed to start: \(error.localizedDescription)"
        }

        audioEngine = engine
        sourceNode = node
        renderingEngine = pianoEngine
        observeConfigurationChanges(of: engine)
    }

    /// Stops audio and releases the graph. After this returns the audio thread
    /// no longer calls into the engine, so it is safe to destroy it.
    func stop() {
        if let configurationObserver {
            NotificationCenter.default.removeObserver(configurationObserver)
        }
        configurationObserver = nil
        if let audioEngine {
            audioEngine.stop()
            if let sourceNode { audioEngine.detach(sourceNode) }
        }
        sourceNode = nil
        audioEngine = nil
        renderingEngine = nil
    }

    // MARK: - Configuration changes

    private func observeConfigurationChanges(of engine: AVAudioEngine) {
        configurationObserver = NotificationCenter.default.addObserver(
            forName: .AVAudioEngineConfigurationChange, object: engine, queue: .main
        ) { [weak self] _ in
            // Delivered on the main queue (queue: .main), so we are on the main actor.
            MainActor.assumeIsolated {
                self?.handleConfigurationChange()
            }
        }
    }

    /// Rebuilds the whole graph. Deferred by one run-loop turn because the
    /// notification can arrive while Core Audio is still reconfiguring.
    private func handleConfigurationChange() {
        stop()
        Task { @MainActor [weak self] in
            try? await Task.sleep(for: .milliseconds(50))
            self?.start()
        }
    }

    // MARK: - Real-time render block

    /// Creates the render block. `nonisolated` so the closure carries no actor
    /// isolation (see type documentation).
    ///
    /// The block writes the engine's output straight into the node's two
    /// non-interleaved buffers, splitting requests larger than the engine's
    /// declared maximum block size.
    nonisolated private static func makeRenderBlock(for engine: EngineHandle) -> AVAudioSourceNodeRenderBlock {
        let maxBlock = Int(engine.maxBlockFrames)
        // The block captures the handle itself (Sendable) — that keeps the
        // engine alive for as long as the block exists. Reading the immutable
        // `pointer` field of a final class costs a plain load, no ARC traffic.
        return { _, _, frameCount, audioBufferList in
            let pointer = engine.pointer
            let buffers = UnsafeMutableAudioBufferListPointer(audioBufferList)
            guard buffers.count >= 2,
                  let left = buffers[0].mData?.assumingMemoryBound(to: Float.self),
                  let right = buffers[1].mData?.assumingMemoryBound(to: Float.self)
            else {
                // Unexpected layout: output silence rather than garbage.
                for buffer in buffers {
                    if let data = buffer.mData { memset(data, 0, Int(buffer.mDataByteSize)) }
                }
                return noErr
            }
            var offset = 0
            var remaining = Int(frameCount)
            while remaining > 0 {
                let n = min(remaining, maxBlock)
                hk_engine_render(pointer, left + offset, right + offset, Int32(n))
                offset += n
                remaining -= n
            }
            return noErr
        }
    }

    // MARK: - Device buffer size

    /// Asks the output device for a small I/O buffer to minimise latency.
    ///
    /// `AVAudioEngine` has no API for this on macOS, so we fetch the device
    /// backing the output unit and set `kAudioDevicePropertyBufferFrameSize`
    /// on it, clamped to the device's supported range. Failure is harmless —
    /// we just keep the default (usually 512 frames).
    private static func setIOBufferSize(_ frames: UInt32, on output: AVAudioOutputNode) {
        guard let unit = output.audioUnit else { return }

        var device = AudioDeviceID(0)
        var size = UInt32(MemoryLayout<AudioDeviceID>.size)
        guard AudioUnitGetProperty(unit, kAudioOutputUnitProperty_CurrentDevice,
                                   kAudioUnitScope_Global, 0, &device, &size) == noErr,
              device != kAudioObjectUnknown
        else { return }

        var target = frames
        var rangeAddress = AudioObjectPropertyAddress(
            mSelector: kAudioDevicePropertyBufferFrameSizeRange,
            mScope: kAudioObjectPropertyScopeGlobal,
            mElement: kAudioObjectPropertyElementMain)
        var range = AudioValueRange()
        var rangeSize = UInt32(MemoryLayout<AudioValueRange>.size)
        if AudioObjectGetPropertyData(device, &rangeAddress, 0, nil, &rangeSize, &range) == noErr {
            target = UInt32(Double(target).clamped(to: range.mMinimum...max(range.mMinimum, range.mMaximum)))
        }

        var address = AudioObjectPropertyAddress(
            mSelector: kAudioDevicePropertyBufferFrameSize,
            mScope: kAudioObjectPropertyScopeGlobal,
            mElement: kAudioObjectPropertyElementMain)
        _ = AudioObjectSetPropertyData(device, &address, 0, nil,
                                       UInt32(MemoryLayout<UInt32>.size), &target)
    }
}
