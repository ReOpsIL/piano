import AppKit
import Observation
import PianoEngine

/// The app's single source of truth: owns the engine, audio, MIDI and
/// computer-keyboard input, mirrors parameter values for the UI and persists
/// the session and user presets.
///
/// ## Data flow
/// * UI → engine: views call `setValue`, `noteOn`, `setPedal`, ... on the main
///   actor; these update the local mirror and call the thread-safe engine API.
/// * Engine → UI: a main-actor polling loop (~60 Hz) reads status, peaks,
///   key states and the MIDI activity counter, and publishes them into small
///   observable models (`status`, `meters`, `keyboard`, `midi`). Each model
///   only assigns properties that actually changed, and each view observes
///   only the model it draws, so the polling cost is proportional to what is
///   visibly changing. Polling stops while the window is fully occluded.
/// * Visualiser: reads the scope buffer itself, once per display frame, via
///   `currentEngine`.
@MainActor
@Observable
final class EngineController {
    // MARK: Parameters & presets

    /// Every parameter, indexed by C API index.
    let parameters: [ParameterState]
    /// Parameters grouped for display, in engine order.
    let groups: [ParameterGroup]
    /// The master volume parameter shown in the header (if the engine has one).
    let volume: ParameterState?
    let factoryPresets: [FactoryPreset]
    private(set) var userPresets: [UserPreset]
    /// Name of the last loaded/saved preset.
    private(set) var presetName: String
    /// True once any parameter was changed after loading `presetName`.
    private(set) var isModified = false
    /// Groups currently showing the "rebuilding" shimmer.
    private(set) var rebuildingGroups: Set<String> = []

    // MARK: Live state

    let status = EngineStatusModel()
    let meters = LevelMeterModel()
    let keyboard = KeyboardModel()
    let midi = MIDIStatusModel()
    let computerKeyboard = ComputerKeyboard()
    /// Notes currently held with the mouse (drawn pressed immediately, before
    /// the engine reports them).
    private(set) var mouseNote: Int?
    /// Latest audio/MIDI problem to surface in the UI, if any.
    private(set) var problem: String?

    /// The engine currently producing sound (for the visualiser).
    @ObservationIgnored private(set) var currentEngine: EngineHandle?

    // MARK: Private

    @ObservationIgnored private let store = PresetStore()
    @ObservationIgnored private let router = MIDIEventRouter()
    @ObservationIgnored private var audioHost: AudioHost?
    @ObservationIgnored private var midiInput: MIDIInput?
    @ObservationIgnored private var pollTask: Task<Void, Never>?
    @ObservationIgnored private var saveTask: Task<Void, Never>?
    @ObservationIgnored private var terminateObserver: NSObjectProtocol?
    @ObservationIgnored private var lastPoll = Date()
    @ObservationIgnored private var lastRebuildRequest = Date.distantPast
    @ObservationIgnored private var keyLevelBuffer = [Float](repeating: 0, count: Int(HK_NUM_KEYS))
    @ObservationIgnored private var keyHeldBuffer = [UInt8](repeating: 0, count: Int(HK_NUM_KEYS))
    @ObservationIgnored private var started = false

    init() {
        let descriptors = ParameterDescriptor.loadAll()
        let session = store.loadSession()
        parameters = descriptors.map { descriptor in
            let saved = session?.parameters[descriptor.id].map(descriptor.clamped)
            return ParameterState(descriptor: descriptor, value: saved ?? descriptor.defaultValue)
        }
        groups = ParameterGroup.make(from: parameters)
        volume = parameters.first { $0.descriptor.id == "volume" }
        factoryPresets = FactoryPreset.loadAll()
        userPresets = store.loadUserPresets()
        presetName = session?.presetName ?? factoryPresets.first?.name ?? "Init"
        isModified = session?.isModified ?? false
    }

    /// Starts audio, MIDI, keyboard input and monitoring. Idempotent.
    func start() {
        guard !started else { return }
        started = true

        let host = AudioHost { [weak self] sampleRate in
            self?.engine(for: sampleRate)
        }
        audioHost = host
        host.onErrorChange = { [weak self] error in self?.problem = error }
        host.start()

        let midiInput = MIDIInput(router: router) { [weak self] names in
            self?.midi.sourceNames = names
        }
        self.midiInput = midiInput
        midiInput.start()
        if let error = midiInput.lastError, problem == nil { problem = error }

        computerKeyboard.onNoteOn = { [weak self] note, velocity in self?.currentEngine?.noteOn(note, velocity: velocity) }
        computerKeyboard.onNoteOff = { [weak self] note in self?.currentEngine?.noteOff(note) }
        computerKeyboard.onSustain = { [weak self] down in self?.setPedal(.sustain, down ? 1 : 0) }
        computerKeyboard.start()

        terminateObserver = NotificationCenter.default.addObserver(
            forName: NSApplication.willTerminateNotification, object: nil, queue: .main
        ) { [weak self] _ in
            MainActor.assumeIsolated {
                self?.saveSessionNow()
                self?.audioHost?.stop()
            }
        }

        startPolling()
    }

    // MARK: - Engine lifecycle

    /// Returns an engine for `sampleRate`, reusing the current one if the rate
    /// matches. A new engine gets the mirrored parameter values pushed into it,
    /// so a device/sample-rate change is transparent to the user.
    private func engine(for sampleRate: Double) -> EngineHandle? {
        if let currentEngine, currentEngine.sampleRate == sampleRate {
            return currentEngine
        }
        guard let handle = EngineHandle(sampleRate: sampleRate, maxBlockFrames: AudioHost.maxBlockFrames) else {
            return nil
        }
        for parameter in parameters {
            handle.setParameter(parameter.descriptor.index, parameter.value)
        }
        currentEngine = handle
        router.setEngine(handle)
        return handle
    }

    // MARK: - Parameters

    /// Sets a parameter from the UI.
    func setValue(_ value: Float, for parameter: ParameterState) {
        let clamped = parameter.descriptor.clamped(value)
        guard clamped != parameter.value else { return }
        parameter.value = clamped
        currentEngine?.setParameter(parameter.descriptor.index, clamped)
        if parameter.descriptor.requiresRebuild {
            markRebuilding([parameter.descriptor.group])
        }
        if !isModified { isModified = true }
        scheduleSave()
    }

    /// Restores a parameter's default value (double-click on a knob).
    func resetToDefault(_ parameter: ParameterState) {
        setValue(parameter.descriptor.defaultValue, for: parameter)
    }

    /// Re-reads every value from the engine after a bulk change (preset load).
    private func syncFromEngine() {
        guard let engine = currentEngine else { return }
        for parameter in parameters {
            let value = engine.parameter(parameter.descriptor.index)
            if parameter.value != value { parameter.value = value }
        }
    }

    /// Shows the shimmer on `groups` until the engine reports the rebuild done.
    private func markRebuilding(_ names: some Sequence<String>) {
        lastRebuildRequest = Date()
        rebuildingGroups.formUnion(names)
    }

    // MARK: - Presets

    func loadFactoryPreset(_ preset: FactoryPreset) {
        if let engine = currentEngine {
            engine.applyFactoryPreset(preset.index)
            syncFromEngine()
        }
        presetName = preset.name
        isModified = false
        markRebuilding(groups.filter(\.hasRebuildParameters).map(\.name))
        scheduleSave()
    }

    func loadUserPreset(_ preset: UserPreset) {
        apply(values: preset.parameters)
        presetName = preset.name
        isModified = false
        markRebuilding(groups.filter(\.hasRebuildParameters).map(\.name))
        scheduleSave()
    }

    /// Steps through the combined factory + user preset list (header arrows).
    func stepPreset(by offset: Int) {
        let names = factoryPresets.map(\.name) + userPresets.map(\.name)
        guard !names.isEmpty else { return }
        let current = names.firstIndex(of: presetName) ?? 0
        let next = (current + offset + names.count) % names.count
        if next < factoryPresets.count {
            loadFactoryPreset(factoryPresets[next])
        } else {
            loadUserPreset(userPresets[next - factoryPresets.count])
        }
    }

    /// Saves the current values as a user preset (replacing one with the same name).
    func saveUserPreset(named rawName: String) {
        let name = rawName.trimmingCharacters(in: .whitespacesAndNewlines)
        guard !name.isEmpty else { return }
        let preset = UserPreset(name: name, parameters: currentValues())
        if let index = userPresets.firstIndex(where: { $0.name == name }) {
            userPresets[index] = preset
        } else {
            userPresets.append(preset)
            userPresets.sort { $0.name.localizedStandardCompare($1.name) == .orderedAscending }
        }
        store.saveUserPresets(userPresets)
        presetName = name
        isModified = false
        scheduleSave()
    }

    /// The current preset if it is a user preset (only those can be deleted).
    var currentUserPreset: UserPreset? {
        userPresets.first { $0.name == presetName }
    }

    func deleteUserPreset(_ preset: UserPreset) {
        userPresets.removeAll { $0.name == preset.name }
        store.saveUserPresets(userPresets)
        if presetName == preset.name { isModified = true }
    }

    /// Applies id-keyed values: unknown ids are ignored, missing ids get defaults.
    private func apply(values: [String: Float]) {
        currentEngine?.resetParameters()
        for parameter in parameters {
            let value = values[parameter.descriptor.id].map(parameter.descriptor.clamped)
                ?? parameter.descriptor.defaultValue
            parameter.value = value
            currentEngine?.setParameter(parameter.descriptor.index, value)
        }
    }

    private func currentValues() -> [String: Float] {
        Dictionary(uniqueKeysWithValues: parameters.map { ($0.descriptor.id, $0.value) })
    }

    // MARK: - Performance

    /// Starts a note from the on-screen keyboard.
    func noteOn(_ note: Int, velocity: Float) {
        mouseNote = note
        currentEngine?.noteOn(note, velocity: velocity)
    }

    /// Releases a note from the on-screen keyboard.
    func noteOff(_ note: Int) {
        if mouseNote == note { mouseNote = nil }
        currentEngine?.noteOff(note)
    }

    func setPedal(_ pedal: Pedal, _ value: Float) {
        currentEngine?.setPedal(pedal, value: value)
    }

    func allNotesOff() {
        computerKeyboard.releaseAll()
        currentEngine?.allNotesOff()
    }

    // MARK: - Monitoring

    private func startPolling() {
        pollTask = Task { @MainActor [weak self] in
            while !Task.isCancelled {
                if let controller = self { controller.poll() } else { return }
                try? await Task.sleep(for: .milliseconds(16))
            }
        }
    }

    /// One monitoring tick. Skipped entirely while the window is occluded.
    private func poll() {
        let now = Date()
        let dt = min(now.timeIntervalSince(lastPoll), 0.1)
        lastPoll = now
        guard NSApp.occlusionState.contains(.visible), let engine = currentEngine else { return }

        let snapshot = engine.status()
        status.update(from: snapshot, now: now)
        meters.update(peakLeft: snapshot.peak_left, peakRight: snapshot.peak_right, dt: dt)

        engine.readKeyStates(levels: &keyLevelBuffer, held: &keyHeldBuffer)
        keyboard.update(levels: keyLevelBuffer, held: keyHeldBuffer)

        midi.update(eventCount: router.eventCount, now: now)

        // Keep the shimmer up for a minimum time so very fast rebuilds still
        // register visually, and so we don't clear it before the engine has
        // even noticed the change.
        if !rebuildingGroups.isEmpty, !snapshot.rebuilding, now.timeIntervalSince(lastRebuildRequest) > 0.35 {
            rebuildingGroups = []
        }
    }

    // MARK: - Persistence

    /// Debounces session writes so a knob drag produces one write, not hundreds.
    private func scheduleSave() {
        saveTask?.cancel()
        saveTask = Task { @MainActor [weak self] in
            try? await Task.sleep(for: .milliseconds(600))
            guard !Task.isCancelled else { return }
            self?.saveSessionNow()
        }
    }

    private func saveSessionNow() {
        saveTask?.cancel()
        store.saveSession(SessionState(presetName: presetName, isModified: isModified, parameters: currentValues()))
    }
}
