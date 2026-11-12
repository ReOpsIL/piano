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
package final class AudioHost {
    /// Provides an engine for a given sample rate. Called on the main actor
    /// while no audio is running.
    package typealias EngineProvider = (_ sampleRate: Double) -> EngineHandle?

    /// The buffer sizes offered to the player, shortest first.
    package static let bufferChoices: [UInt32] = [128, 256, 512]
    /// Default hardware I/O buffer, in frames (2.7 ms at 48 kHz). `hk_bench` shows the heaviest
    /// patch keeps its margin here, and the buffer is the largest delay we control.
    package static let defaultBufferFrames: UInt32 = 128
    private static let bufferDefaultsKey = "audioBufferFrames"
    private static let deviceDefaultsKey = "audioOutputDevice"
    private static let retryDelay: Duration = .seconds(2)
    /// Helpers beyond this leave nothing for them to do: four parts, and two of them heavy.
    private static let maxRenderHelpers: Int32 = 2
    /// Largest block we promise the engine; larger host requests are chunked.
    package static let maxBlockFrames: Int32 = 4096

    private let engineProvider: EngineProvider
    private var audioEngine: AVAudioEngine?
    private var sourceNode: AVAudioSourceNode?
    /// The engine currently being rendered; kept so it outlives the render block's use.
    private var renderingEngine: EngineHandle?
    private var configurationObserver: NSObjectProtocol?
    /// The device's overload listener, kept so it can be removed.
    private var overloadListener: (device: AudioDeviceID, block: AudioObjectPropertyListenerBlock)?

    /// The buffer size the player chose. Takes effect when set.
    package var bufferFrames: UInt32 {
        didSet {
            UserDefaults.standard.set(Int(bufferFrames), forKey: Self.bufferDefaultsKey)
            if audioEngine != nil { start() }
        }
    }
    /// The output device the player chose, by UID, or nil to follow the system's default. A chosen
    /// device that is not connected falls back to the default, and comes back when it is plugged in.
    package var outputDeviceUID: String? {
        didSet {
            guard outputDeviceUID != oldValue else { return }
            UserDefaults.standard.set(outputDeviceUID, forKey: Self.deviceDefaultsKey)
            if audioEngine != nil { start() }
        }
    }
    /// The output devices connected now.
    package private(set) var devices: [AudioDeviceInfo] = []
    /// Called on the main actor when a device comes or goes.
    package var onDevicesChange: (([AudioDeviceInfo]) -> Void)?
    /// The device being played through now.
    private var currentDevice: AudioDeviceID?
    private var devicesListener: AudioObjectPropertyListenerBlock?

    /// What the output is really doing, after the device has had its say.
    package private(set) var outputInfo = AudioOutputInfo()
    /// Called on the main actor when `outputInfo` changes.
    package var onOutputInfoChange: ((AudioOutputInfo) -> Void)?

    /// Human-readable description of the last start failure, if any.
    package private(set) var lastError: String? {
        didSet { onErrorChange?(lastError) }
    }
    /// Called on the main actor whenever `lastError` changes (including after
    /// automatic rebuilds on device changes).
    package var onErrorChange: ((String?) -> Void)?

    /// Runs the engine and meters but sends next to nothing to the speakers (a debug run's choice).
    package var isMuted = false

    package init(engineProvider: @escaping EngineProvider) {
        self.engineProvider = engineProvider
        let saved = UInt32(UserDefaults.standard.integer(forKey: Self.bufferDefaultsKey))
        bufferFrames = Self.bufferChoices.contains(saved) ? saved : Self.defaultBufferFrames
        outputDeviceUID = UserDefaults.standard.string(forKey: Self.deviceDefaultsKey)
        devices = AudioDevices.outputs()
        devicesListener = AudioDevices.watch { [weak self] in self?.devicesChanged() }
    }

    /// A device came or went. If it is the one the player chose, play through it again.
    private func devicesChanged() {
        devices = AudioDevices.outputs()
        onDevicesChange?(devices)
        guard audioEngine != nil, let uid = outputDeviceUID,
              let chosen = devices.first(where: { $0.uid == uid }), chosen.id != currentDevice else { return }
        start()
    }

    /// Builds the graph and starts audio. Safe to call again to rebuild.
    package func start() {
        stop()

        let engine = AVAudioEngine()
        let output = engine.outputNode
        if let uid = outputDeviceUID, let chosen = AudioDevices.device(uid: uid) {
            Self.setDevice(chosen.id, on: output)
        }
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

        Self.setIOBufferSize(bufferFrames, on: output)
        let device = Self.device(of: output)
        let grantedFrames = device.flatMap { Self.bufferSize(of: $0) } ?? bufferFrames
        pianoEngine.startRenderWorkers(Self.renderHelperCount(), callbackSeconds: Double(grantedFrames) / sampleRate)
        pianoEngine.setLoadGuard(true)

        let node = AVAudioSourceNode(format: format, renderBlock: Self.makeRenderBlock(for: pianoEngine))
        engine.attach(node)
        engine.connect(node, to: engine.mainMixerNode, format: format)
        engine.connect(engine.mainMixerNode, to: output, format: nil)
        if isMuted { engine.mainMixerNode.outputVolume = 1e-5 }  // exactly 0 stops the pull
        engine.prepare()

        do {
            try engine.start()
            lastError = nil
        } catch {
            lastError = "Audio output failed to start: \(error.localizedDescription)"
            retryStart()
        }

        audioEngine = engine
        sourceNode = node
        renderingEngine = pianoEngine
        observeConfigurationChanges(of: engine)

        currentDevice = device
        if let device {
            pianoEngine.joinAudioWorkgroup(of: device)
            listenForOverloads(on: device, reportingTo: pianoEngine)
            outputInfo = Self.outputInfo(of: device, sampleRate: sampleRate)
            outputInfo.deviceName = AudioDevices.name(of: device) ?? ""
        } else {
            outputInfo = AudioOutputInfo(bufferFrames: bufferFrames, sampleRate: sampleRate)
        }
        onOutputInfoChange?(outputInfo)
    }

    /// Stops audio and releases the graph. After this returns the audio thread
    /// no longer calls into the engine, so it is safe to destroy it.
    package func stop() {
        if let configurationObserver {
            NotificationCenter.default.removeObserver(configurationObserver)
        }
        configurationObserver = nil
        if let overloadListener {
            var address = Self.overloadAddress
            AudioObjectRemovePropertyListenerBlock(overloadListener.device, &address, Self.listenerQueue, overloadListener.block)
        }
        overloadListener = nil
        if let audioEngine {
            audioEngine.stop()
            if let sourceNode { audioEngine.detach(sourceNode) }
        }
        sourceNode = nil
        audioEngine = nil
        renderingEngine = nil
    }

    /// A device can vanish on stage: a cable pulled, an interface powered off. Keep trying rather
    /// than leave the instrument silent until someone restarts it.
    private func retryStart() {
        Task { @MainActor [weak self] in
            try? await Task.sleep(for: Self.retryDelay)
            guard let self, self.audioEngine?.isRunning != true else { return }
            self.start()
        }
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

    // MARK: - Device health

    private static let overloadAddress = AudioObjectPropertyAddress(
        mSelector: kAudioDeviceProcessorOverload,
        mScope: kAudioObjectPropertyScopeGlobal,
        mElement: kAudioObjectPropertyElementMain)
    private static let listenerQueue = DispatchQueue(label: "Hammerklavier.AudioHealth", qos: .utility)

    /// The device's own overload report catches what the engine cannot see: a late wake-up of the
    /// audio thread never shows as a slow render, but it is heard as a click just the same.
    private func listenForOverloads(on device: AudioDeviceID, reportingTo engine: EngineHandle) {
        let block = Self.makeOverloadBlock(for: engine)
        var address = Self.overloadAddress
        if AudioObjectAddPropertyListenerBlock(device, &address, Self.listenerQueue, block) == noErr {
            overloadListener = (device, block)
        }
    }

    /// `nonisolated` for the same reason as the render block: Core Audio calls this on its own
    /// queue, and a closure formed on the main actor would trap there.
    nonisolated private static func makeOverloadBlock(for engine: EngineHandle) -> AudioObjectPropertyListenerBlock {
        { _, _ in engine.reportDeviceOverload() }
    }

    /// Helpers to run: enough for the heavy parts, leaving performance cores for the system.
    private static func renderHelperCount() -> Int32 {
        var cores: Int32 = 0
        var size = MemoryLayout<Int32>.size
        guard sysctlbyname("hw.perflevel0.physicalcpu", &cores, &size, nil, 0) == 0, cores >= 4 else { return 1 }
        return min(maxRenderHelpers, cores - 2)
    }

    /// Points the output at a device. Done before the graph is built, so the format read next is
    /// the device's own.
    private static func setDevice(_ device: AudioDeviceID, on output: AVAudioOutputNode) {
        guard let unit = output.audioUnit else { return }
        var id = device
        AudioUnitSetProperty(unit, kAudioOutputUnitProperty_CurrentDevice, kAudioUnitScope_Global, 0,
                             &id, UInt32(MemoryLayout<AudioDeviceID>.size))
    }

    private static func device(of output: AVAudioOutputNode) -> AudioDeviceID? {
        guard let unit = output.audioUnit else { return nil }
        var device = AudioDeviceID(0)
        var size = UInt32(MemoryLayout<AudioDeviceID>.size)
        guard AudioUnitGetProperty(unit, kAudioOutputUnitProperty_CurrentDevice,
                                   kAudioUnitScope_Global, 0, &device, &size) == noErr,
              device != kAudioObjectUnknown
        else { return nil }
        return device
    }

    private static func bufferSize(of device: AudioDeviceID) -> UInt32? {
        deviceValue(kAudioDevicePropertyBufferFrameSize, of: device, scope: kAudioObjectPropertyScopeGlobal)
    }

    private static func deviceValue(_ selector: AudioObjectPropertySelector, of device: AudioDeviceID,
                                    scope: AudioObjectPropertyScope) -> UInt32? {
        var address = AudioObjectPropertyAddress(mSelector: selector, mScope: scope,
                                                 mElement: kAudioObjectPropertyElementMain)
        var value: UInt32 = 0
        var size = UInt32(MemoryLayout<UInt32>.size)
        guard AudioObjectGetPropertyData(device, &address, 0, nil, &size, &value) == noErr else { return nil }
        return value
    }

    /// Adds up the delay the device reports after our output, beyond the buffer itself.
    private static func outputInfo(of device: AudioDeviceID, sampleRate: Double) -> AudioOutputInfo {
        let scope = kAudioObjectPropertyScopeOutput
        let frames = bufferSize(of: device) ?? 0
        let deviceLatency = deviceValue(kAudioDevicePropertyLatency, of: device, scope: scope) ?? 0
        let safetyOffset = deviceValue(kAudioDevicePropertySafetyOffset, of: device, scope: scope) ?? 0

        var streamLatency: UInt32 = 0
        var address = AudioObjectPropertyAddress(mSelector: kAudioDevicePropertyStreams, mScope: scope,
                                                 mElement: kAudioObjectPropertyElementMain)
        var stream = AudioStreamID(0)
        var size = UInt32(MemoryLayout<AudioStreamID>.size)
        if AudioObjectGetPropertyData(device, &address, 0, nil, &size, &stream) == noErr {
            streamLatency = deviceValue(kAudioStreamPropertyLatency, of: stream, scope: kAudioObjectPropertyScopeGlobal) ?? 0
        }
        return AudioOutputInfo(bufferFrames: frames, sampleRate: sampleRate,
                               deviceLatencyFrames: deviceLatency + safetyOffset + streamLatency)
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
