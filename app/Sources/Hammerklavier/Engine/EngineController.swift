import AppKit
import Observation
import PianoEngine
import Voicing

/// The app's single source of truth: owns the engine, audio, MIDI and
/// computer-keyboard input, mirrors parameter values for the UI and persists
/// the session and user presets. Preset loading, saving and "modified"
/// tracking live in `EngineController+Presets.swift`.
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
/// * Parameters can also change *inside* the engine (a MIDI program change
///   loads a preset, the mod wheel flips the rotary speed). The engine bumps
///   `hk_status.param_generation` on any change; when the poll sees it move,
///   every mirrored value is re-read (and a new `preset_index` is adopted as
///   the loaded preset).
/// * Visualiser: reads the scope buffer itself, once per display frame, via
///   `currentEngine`.
@MainActor
@Observable
final class EngineController {
    // MARK: Parameters & presets

    /// Every parameter, indexed by C API index.
    let parameters: [ParameterState]
    /// Parameters grouped for display, in the engine's group order.
    let groups: [ParameterGroup]
    /// The master volume parameter shown in the header (if the engine has one).
    let volume: ParameterState?
    /// The hidden "instrument" parameter (selects the engine; set by presets).
    let instrumentParameter: ParameterState?
    /// The organ's rotary speed (Slow/Fast/Stop), shown in the pedal row.
    let rotarySpeed: ParameterState?
    let factoryPresets: [FactoryPreset]
    /// Factory + user presets with favourites and recents.
    let library: PresetLibrary
    /// The library browser overlay.
    let browser = LibraryBrowserModel()
    /// The voicing panel: the selected piano part, key by key.
    let voicing = VoicingModel()
    /// Plays a few notes when a sound is chosen.
    let preview = SoundPreview()
    /// Steps through the library from the preset pill.
    let scroller = PresetScroller()
    /// The recorded demos of what the instrument can do.
    let demos = DemoPlayer()
    /// Undo and redo of each part's sound.
    let history = EditHistory()
    /// The edits, parked while Compare plays the saved patch; nil when it does not.
    var comparedEdits: [Float]?
    /// True while values are set as a whole (undo, Compare), so they are not recorded as edits.
    @ObservationIgnored var isRestoringValues = false

    // Preset state, written by EngineController+Presets.swift (hence not
    // private(set), which would confine the setters to this file).
    var userPresets: [UserPreset]
    /// Name of the last loaded/saved preset.
    var presetName: String
    /// The loaded preset, if it still exists in the library.
    var loadedPreset: PresetReference?
    /// True while any (non-performance) parameter differs from the loaded preset.
    var isModified = false
    /// Values as loaded from the preset, by parameter index (nil: unknown, e.g.
    /// restored from an old session file).
    @ObservationIgnored var baseline: [Float]?
    /// The selected part's voicing as loaded (nil: unknown, so it is left out of `isModified`).
    @ObservationIgnored var baselineVoicing: PatchVoicing?
    /// Last `hk_status.preset_index` seen, to detect MIDI program changes.
    @ObservationIgnored var lastPresetIndex: Int32 = -1

    /// The page of parameter cards on show.
    var parameterPage = ParameterPage.sound

    /// Cards switched to their advanced view, by group name.
    var advancedGroups: Set<String> = []

    /// The four keyboard parts, indexed by `KeyboardPart.rawValue`.
    let parts = KeyboardPart.allCases.map { PartModel(part: $0) }
    /// The part shown in the parameter cards and targeted by the library. The
    /// preset fields above describe this part.
    var selectedPart = KeyboardPart.main
    /// Main/Coupled balance: 0 Main, 0.5 both, 1 Coupled.
    var morph: Float = 0.5
    /// True while Main holds a layered factory patch.
    @ObservationIgnored var playsLayeredFactoryPatch = false
    /// Preset state of the parts that are not selected.
    @ObservationIgnored var presetStates: [KeyboardPart: PartPresetState] = [:]
    /// Parts from the saved session, until the first engine takes them over.
    @ObservationIgnored var restoredPatches: [PartPatch] = []
    /// Seconds Morph takes to glide from end to end.
    var morphGlideTime: Double = 2
    /// The end the last glide went to, so the next one heads back.
    @ObservationIgnored var morphGlideEnd: Float = 0
    @ObservationIgnored var morphGlideTask: Task<Void, Never>?
    /// Keeps work on the non-Main parts in order and off the main thread.
    @ObservationIgnored let partQueue = DispatchQueue(label: "Hammerklavier.parts", qos: .userInitiated)
    /// Changes sent to parts other than Main, which go through `partQueue`: a re-read of a part is
    /// kept only if none was sent after it was asked for (`resyncSelectedPart`).
    @ObservationIgnored var partChangesSent = 0

    /// Groups currently showing the "rebuilding" shimmer.
    private(set) var rebuildingGroups: Set<String> = []

    /// The active instrument, from the mirrored "instrument" parameter (the
    /// same value the engine reports as `hk_status.instrument`, but updated in
    /// the same transaction as the other values of a preset load).
    var instrument: Instrument {
        instrumentParameter.flatMap { Instrument(rawValue: Int($0.value.rounded())) } ?? .acoustic
    }

    // MARK: Live state

    let status = EngineStatusModel()
    let meters = LevelMeterModel()
    let keyboard = KeyboardModel()
    let chordDisplay = ChordDisplayModel()
    let take = TakeModel()
    /// The take opened, as a score above the keys.
    let score = ScoreModel()
    /// The take the assistant is arranging.
    let arrangement = ArrangementModel()
    /// The colour theme the window is drawn in.
    let appearance = ThemeStore()
    /// The chat that designs sounds and sets up the band and Dream.
    let assistant = AssistantSession()
    let midi = MIDIStatusModel()
    /// The keyboard's velocity response, applied to hardware notes before any patch.
    let midiSettings = MIDISettingsModel()
    let computerKeyboard = ComputerKeyboard()
    let setLists: SetListModel
    let loop = LoopModel()
    let band = BandModel()
    let dream = DreamModel()
    let practice = PracticeModel()
    /// True while a Live cloud is holding what was played.
    private(set) var isFrozen = false
    /// The tempo control, shared by the whole patch.
    let tempo: ParameterState?
    @ObservationIgnored var tapTimes: [Date] = []
    /// The large, simple screen for playing live.
    var isStageViewOpen = false
    /// True while waiting for a MIDI message to use as the set's step control.
    private(set) var isLearningStep = false
    /// Macro positions by page name, 0...1. The centre is the patch as saved.
    var macroPositions: [String: [Float]] = [:]
    @ObservationIgnored var macroDrag: MacroDrag?
    /// The macro under the pointer or being dragged, whose controls are lit on the page.
    var litMacro: MacroSlot?
    /// The player's sliders and saved sets of them.
    var macroState = MacroSetState()
    /// Notes currently held with the mouse (drawn pressed immediately, before
    /// the engine reports them).
    private(set) var mouseNote: Int?
    /// Latest audio/MIDI problem to surface in the UI, if any.
    private(set) var problem: String?

    /// The engine currently producing sound (for the visualiser).
    @ObservationIgnored private(set) var currentEngine: EngineHandle?

    // MARK: Private

    @ObservationIgnored let store = PresetStore()
    /// The take being recorded, if any.
    @ObservationIgnored var takeRecorder: TakeRecorder?
    @ObservationIgnored let router = MIDIEventRouter()
    @ObservationIgnored private var audioHost: AudioHost?
    @ObservationIgnored private var midiInput: MIDIInput?
    @ObservationIgnored private var pollTask: Task<Void, Never>?
    @ObservationIgnored private var saveTask: Task<Void, Never>?
    @ObservationIgnored private var terminateObserver: NSObjectProtocol?
    @ObservationIgnored private var lastPoll = Date()
    @ObservationIgnored private var lastRebuildRequest = Date.distantPast
    @ObservationIgnored private var lastParamGeneration: UInt32?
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
        instrumentParameter = parameters.first { $0.descriptor.id == "instrument" }
        rotarySpeed = parameters.first { $0.descriptor.id == "rotary_speed" }
        tempo = parameters.first { $0.descriptor.id == "tempo" }
        let factory = FactoryPreset.loadAll()
        let user = store.loadUserPresets()
        factoryPresets = factory
        userPresets = user
        library = PresetLibrary(store: store)
        library.rebuild(factory: factory, user: user)
        setLists = SetListModel(store: store)

        presetName = session?.presetName ?? factoryPresets.first?.name ?? "Init"
        isModified = session?.isModified ?? false
        let kind = session?.presetKind ?? .factory
        let reference = PresetReference(kind: kind, name: presetName)
        loadedPreset = library.item(for: reference) != nil ? reference : nil
        if let saved = session?.baseline {
            baseline = parameters.map { parameter in
                saved[parameter.descriptor.id].map(parameter.descriptor.clamped) ?? parameter.descriptor.defaultValue
            }
            recomputeModified()
        }
        restoredPatches = session?.parts ?? []
        morph = session?.morph ?? morph
        morphGlideTime = session?.morphGlideTime ?? morphGlideTime
        macroState = store.loadMacroSets()
        if let positions = session?.macroPages { macroPositions = positions }
        if let formats = session?.takeFormats { take.formats = formats }
        browser.attach(self)
        voicing.attach(self)
        preview.attach(self)
        scroller.attach(self)
        assistant.attach(self)
        setLists.loadPatch = { [weak self] reference in self?.loadSetPatch(reference) }
        setLists.onSongChange = { [weak self] song in
            if let band = song.band { self?.band.restoreSettings(band) }
        }
        setLists.onStepControlChange = { [router] control in router.setStepControl(control) }
        router.setStepControl(setLists.step)
        midiSettings.attach(router)
        router.onStep = { [weak self] in Task { @MainActor in self?.stepSet(by: 1) } }
        router.onProgram = { [weak self] program in Task { @MainActor in self?.selectProgram(program) } }
    }

    /// The audio buffer in frames: shorter answers faster, longer is safer.
    var audioBufferFrames: UInt32 {
        get { audioHost?.bufferFrames ?? AudioHost.defaultBufferFrames }
        set { audioHost?.bufferFrames = newValue }
    }

    /// Chooses the output device by UID, or nil to follow the system's default.
    func setOutputDevice(_ uid: String?) {
        audioHost?.outputDeviceUID = uid
        status.outputDeviceUID = uid
    }

    /// Zeroes the counts behind the CPU meter.
    func resetAudioHealth() { currentEngine?.resetHealth() }

    /// Starts audio, MIDI, keyboard input and monitoring. Idempotent.
    func start() {
        guard !started else { return }
        started = true
        let background = DebugLaunchOptions.staysInBackground

        let host = AudioHost { [weak self] sampleRate in
            self?.engine(for: sampleRate)
        }
        audioHost = host
        host.onErrorChange = { [weak self] error in self?.problem = error }
        host.onOutputInfoChange = { [weak self] info in self?.status.output = info }
        host.onDevicesChange = { [weak self] devices in self?.status.outputDevices = devices }
        status.outputDevices = host.devices
        status.outputDeviceUID = host.outputDeviceUID
        host.isMuted = DebugLaunchOptions.isMuted
        host.start()

        if !background {
            let midiInput = MIDIInput(router: router) { [weak self] names in
                self?.midi.sourceNames = names
            }
            self.midiInput = midiInput
            midiInput.start()
            if let error = midiInput.lastError, problem == nil { problem = error }

            computerKeyboard.onNoteOn = { [weak self] note, velocity in
                self?.preview.stop(keeping: note)
                self?.currentEngine?.noteOn(note, velocity: velocity)
            }
            computerKeyboard.onNoteOff = { [weak self] note in self?.currentEngine?.noteOff(note) }
            computerKeyboard.onSustain = { [weak self] down in self?.setPedal(.sustain, down ? 1 : 0) }
            computerKeyboard.onMorphGlide = { [weak self] in self?.glideMorph() }
            computerKeyboard.onNavigate = { [weak self] move in self?.navigate(move) ?? false }
            computerKeyboard.onLoop = { [weak self] stops in
                if stops { self?.loopStop() } else { self?.loopNext() }
            }
            computerKeyboard.onTapTempo = { [weak self] in self?.tapTempo() }
            computerKeyboard.onFreeze = { [weak self] in self?.toggleFreeze() }
            computerKeyboard.onMorphNudge = { [weak self] amount in
                guard let self else { return }
                self.cancelMorphGlide()
                self.setMorph(self.morph + amount)
            }
            computerKeyboard.start()
        }

        terminateObserver = NotificationCenter.default.addObserver(
            forName: NSApplication.willTerminateNotification, object: nil, queue: .main
        ) { [weak self] _ in
            MainActor.assumeIsolated {
                self?.endCompare()  // the session keeps the edits, not the patch they are compared with
                self?.saveSessionNow()
                self?.audioHost?.stop()
            }
        }

        startPolling()
        applyDebugLaunchOptions()
    }

    /// Debug-only launch hooks (see `DebugLaunchOptions`); no-ops in release.
    private func applyDebugLaunchOptions() {
        if let name = DebugLaunchOptions.presetName,
           let item = library.item(for: PresetReference(kind: .factory, name: name)) {
            load(item)
        }
        if let part = DebugLaunchOptions.part { selectPart(part) }
        if let page = DebugLaunchOptions.page { parameterPage = page }
        if DebugLaunchOptions.startsDream { parameterPage = .dream }
        if DebugLaunchOptions.showsAdvanced { advancedGroups = Set(groups.map(\.name)) }
        if DebugLaunchOptions.opensLibrary { browser.open() }
        if DebugLaunchOptions.opensStageView { isStageViewOpen = true }
        if let mode = DebugLaunchOptions.voicing { openVoicingForDebug(mode) }
        if let reportPath = DebugLaunchOptions.auditReportPath {
            Task { @MainActor [weak self] in
                try? await Task.sleep(for: .seconds(1))  // audio needs a moment to start
                await self?.runControlAudit(reportPath: reportPath)
            }
        }
        if let seconds = DebugLaunchOptions.stressSeconds {
            Task { @MainActor [weak self] in
                try? await Task.sleep(for: .seconds(1))
                await self?.runStress(seconds: seconds)
            }
        }
        let notes = DebugLaunchOptions.notes
        let recordSeconds = DebugLaunchOptions.recordSeconds
        if !notes.isEmpty || recordSeconds != nil {
            Task { @MainActor [weak self] in
                try? await Task.sleep(for: .seconds(1))  // audio needs a moment to start
                if recordSeconds != nil {
                    self?.take.formats = TakeFormats(wav: true, aac: true, midi: true)
                    self?.toggleRecording()
                }
                for note in notes { self?.currentEngine?.noteOn(note, velocity: 0.7) }
                if let recordSeconds {
                    try? await Task.sleep(for: .seconds(recordSeconds))
                    for note in notes { self?.currentEngine?.noteOff(note) }
                    try? await Task.sleep(for: .seconds(0.3))
                    self?.toggleRecording()
                    try? await Task.sleep(for: .seconds(1))
                    self?.togglePlayback()  // proves the take loaded
                    try? await Task.sleep(for: .seconds(1))
                    if let engine = self?.currentEngine {
                        let player = engine.playerStatus()
                        FileHandle.standardError.write(Data(
                            "take: playing \(player.playing) at \(player.position_seconds) of \(player.length_seconds), voices \(engine.status().active_voices)\n".utf8))
                    }
                }
            }
        }
    }

    /// Arrow keys step the set wherever you are; Esc leaves the stage view.
    private func navigate(_ move: ComputerKeyboard.Move) -> Bool {
        switch move {
        case .next: stepSet(by: 1)
        case .previous: stepSet(by: -1)
        case .nextSong: stepSong(by: 1)
        case .previousSong: stepSong(by: -1)
        case .leave:
            guard isStageViewOpen else { return false }
            isStageViewOpen = false
        }
        return true
    }

    /// Freezes or releases every part that is playing a Live cloud.
    func toggleFreeze() {
        guard let engine = currentEngine,
              let source = parameters.first(where: { $0.descriptor.id == "particle_source" }),
              let freeze = parameters.first(where: { $0.descriptor.id == "particle_freeze" }) else { return }
        let liveSource: Float = 5
        let parts = KeyboardPart.allCases.filter { engine.parameter(source.descriptor.index, part: $0) == liveSource }
        guard !parts.isEmpty else { return }
        isFrozen.toggle()
        for part in parts { engine.setParameter(freeze.descriptor.index, isFrozen ? 1 : 0, part: part) }
        if parts.contains(selectedPart) { freeze.value = isFrozen ? 1 : 0 }
    }

    /// Waits for the next MIDI note or controller, and makes it the set's step control.
    func learnStepControl() {
        isLearningStep = true
        router.learnStepControl { [weak self] control in
            Task { @MainActor in
                guard let self else { return }
                self.isLearningStep = false
                var step = self.setLists.step
                step.note = control.note
                step.controller = control.controller
                self.setLists.setStep(step)
            }
        }
    }

    func cancelStepLearn() {
        isLearningStep = false
        router.cancelStepLearn()
    }

    /// The short line at the top of the stage view.
    var selectedPartHint: String { audioHost == nil ? "No audio" : (isModified ? "Edited patch" : "Saved patch") }

    /// Debug: plays dense chords on the real audio thread, then reports what happened and quits.
    private func runStress(seconds: Double) async {
        guard let engine = currentEngine else { return }
        engine.resetHealth()
        setPedal(.sustain, 1)
        var note = 21
        var highestPeak: Float = 0
        var sumLoad: Float = 0
        var samples: Float = 0
        let end = Date().addingTimeInterval(seconds)
        while Date() < end {
            for index in 0..<4 {
                engine.noteOn(21 + (note + index * 7) % 88, velocity: 0.7)
            }
            note = (note + 5) % 88
            try? await Task.sleep(for: .milliseconds(50))
            let status = engine.status()
            highestPeak = max(highestPeak, status.peak_load)
            sumLoad += status.cpu_load
            samples += 1
        }
        let status = engine.status()
        let output = self.status.output
        let report = String(format: "stress: %.0f s, average %.0f%%, slowest %.0f%%, missed %u, device overloads %u, shed %u, voices %d, threads %d, buffer %u frames, device latency %u frames, key to sound %.1f ms\n",
                            seconds, 100 * sumLoad / max(samples, 1), 100 * highestPeak, status.missed_deadlines,
                            status.device_overloads, status.shed_voices, status.active_voices, status.render_threads,
                            output.bufferFrames, output.deviceLatencyFrames, output.keyToSoundSeconds * 1000)
        FileHandle.standardError.write(Data(report.utf8))
        NSApp.terminate(nil)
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
        // Read these from the old engine before it is replaced.
        let mainValues = mainValues()
        let patches = currentPatches(includingOff: true)
        for parameter in parameters {
            handle.setParameter(parameter.descriptor.index, mainValues[parameter.descriptor.id] ?? parameter.value)
        }
        // A rate change happens while audio is restarting, so a short wait
        // for the parts here costs nothing that is not already interrupted.
        restore(patches, to: handle, synchronously: true)
        handle.setMorph(morph)
        midiSettings.apply(to: handle)
        // The new engine starts with its own generation counter and no preset
        // index; take both as the baseline so pushing our own values is not
        // mistaken for an external change.
        let snapshot = handle.status()
        lastParamGeneration = snapshot.param_generation
        lastPresetIndex = snapshot.preset_index
        currentEngine = handle
        router.setEngine(handle)
        syncLayoutsFromEngine()
        return handle
    }

    // MARK: - Parameters

    /// Sets a parameter from the UI.
    func setValue(_ value: Float, for parameter: ParameterState) {
        let clamped = parameter.descriptor.clamped(value)
        guard clamped != parameter.value else { return }
        recordEdit(of: parameter)
        parameter.value = clamped
        send(clamped, for: parameter)
        if parameter.descriptor.requiresRebuild {
            markRebuilding([parameter.descriptor.group])
        }
        if baseline == nil {
            if !isModified { isModified = true }
        } else {
            recomputeModified()
        }
        scheduleSave()
    }

    /// Sends a mirrored value to the part it belongs to.
    func send(_ value: Float, for parameter: ParameterState) {
        let part = parameter.descriptor.isShared ? KeyboardPart.main : selectedPart
        let index = parameter.descriptor.index
        sendToPart(part) { $0.setParameter(index, value, part: part) }
    }

    /// Restores a parameter's default value (double-click on a knob).
    func resetToDefault(_ parameter: ParameterState) {
        setValue(parameter.descriptor.defaultValue, for: parameter)
    }

    /// Re-reads every value from the engine after a bulk or external change.
    /// Returns true if any mirrored value changed. With `partValues` false, only what Main holds is
    /// read (the shared settings, and everything when Main is selected).
    @discardableResult
    func syncFromEngine(partValues: Bool = true) -> Bool {
        guard let engine = currentEngine else { return false }
        var changed = false
        for parameter in parameters {
            let part = parameter.descriptor.isShared ? KeyboardPart.main : selectedPart
            if part != .main, !partValues { continue }
            let value = engine.parameter(parameter.descriptor.index, part: part)
            if parameter.value != value {
                parameter.value = value
                changed = true
            }
        }
        // A saved patch may bring a tempo of its own; the player's tempo stays.
        if let tempo, tempo.value != band.tempo { mirrorTempo(band.tempo) }
        if voicing.isOpen { voicing.reload() }
        return changed
    }

    /// Called by the voicing panel after each change it sends to the engine.
    func voicingEdited() {
        endCompare()
        if baselineVoicing == nil {
            if !isModified { isModified = true }
        } else {
            recomputeModified()
        }
        scheduleSave()
    }

    /// Shows the shimmer on `groups` until the engine reports the rebuild done.
    func markRebuilding(_ names: some Sequence<String>) {
        lastRebuildRequest = Date()
        rebuildingGroups.formUnion(names)
    }

    // MARK: - Performance

    /// Starts a note from the on-screen keyboard.
    func noteOn(_ note: Int, velocity: Float) {
        preview.stop(keeping: note)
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
        preview.stop()
        band.stop()
        dream.stop()
        computerKeyboard.releaseAll()
        currentEngine?.allNotesOff()
    }

    /// Hands the band the running engine, which it sets up again if the engine is new.
    private func attachBand(to engine: EngineHandle) {
        let library = library
        let isNew = band.attach(engine, directory: store.directory) { name in
            library.items.first { $0.name == name }?.factoryIndex
        }
        band.onTempoChange = { [weak self] bpm in self?.mirrorTempo(bpm) }
        dream.onPlay = { [weak band] in band?.partsTaken() }
        dream.exportFolder = Self.takesDirectory
        mirrorTempo(band.tempo)
        if isNew, let voicing = DebugLaunchOptions.compVoicing {
            band.lesson.setVoicing(voicing)
            band.lesson.setYourTurn(DebugLaunchOptions.compYourTurn)
            band.lesson.setOn(true)
        }
        if isNew, let chord = DebugLaunchOptions.shownChord { band.show(chord: chord) }
        if isNew, let path = DebugLaunchOptions.takePath, let data = try? Data(contentsOf: URL(fileURLWithPath: path)) {
            load(takeData: data, name: URL(fileURLWithPath: path).deletingPathExtension().lastPathComponent)
            if !score.isShown { score.toggle() }
            if let (start, end) = DebugLaunchOptions.section {
                practice.setSection(start: start, end: end, length: engine.playerStatus().length_seconds)
                practice.setLoop(true)
            }
            if DebugLaunchOptions.playsTake { togglePlayback() }
        }
        if isNew, DebugLaunchOptions.startsBand { band.togglePlay() }
    }

    /// One tempo for everything in time: it is set on the band, which owns it, and mirrored to
    /// the patch's tempo for the arpeggiators, echoes and LFOs. Not a change to the sound, so it
    /// does not mark the patch modified.
    func setTempo(_ bpm: Float) { band.setTempo(bpm) }

    private func mirrorTempo(_ bpm: Float) {
        guard let tempo else { return }
        let clamped = tempo.descriptor.clamped(bpm)
        guard clamped != tempo.value else { return }
        tempo.value = clamped
        send(clamped, for: tempo)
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
        // Before the visibility check: the band goes round, and changes key or tempo, behind any window.
        if let engine = currentEngine {
            attachBand(to: engine)
            band.update(from: engine)
            if dream.attach(engine), DebugLaunchOptions.startsDream { dream.togglePlay() }
            dream.update(from: engine)
            practice.attach(engine)
        }
        guard NSApp.occlusionState.contains(.visible), let engine = currentEngine else { return }
        loop.update(from: engine.loopStatus())

        let snapshot = engine.status()
        status.update(from: snapshot, now: now)
        meters.update(peakLeft: snapshot.peak_left, peakRight: snapshot.peak_right, dt: dt)

        engine.readKeyStates(levels: &keyLevelBuffer, held: &keyHeldBuffer)
        keyboard.update(levels: keyLevelBuffer, held: keyHeldBuffer)
        chordDisplay.update(held: keyboard.held, sustain: snapshot.sustain_pedal > 0.5,
                            playing: dream.isPlaying ? dream.nowPlaying.chord : band.playingChord, now: now)

        midi.update(eventCount: router.eventCount, now: now)
        pollTakes(engine: engine)

        if snapshot.param_generation != lastParamGeneration || snapshot.preset_index != lastPresetIndex {
            lastParamGeneration = snapshot.param_generation
            engineParametersChanged(presetIndex: snapshot.preset_index)
        }

        // Keep the shimmer up for a minimum time so very fast rebuilds still
        // register visually, and so we don't clear it before the engine has
        // even noticed the change.
        if !rebuildingGroups.isEmpty, !snapshot.rebuilding, now.timeIntervalSince(lastRebuildRequest) > 0.35 {
            rebuildingGroups = []
        }
    }

    // MARK: - Persistence

    /// Debounces session writes so a knob drag produces one write, not hundreds.
    func scheduleSave() {
        saveTask?.cancel()
        saveTask = Task { @MainActor [weak self] in
            try? await Task.sleep(for: .milliseconds(600))
            // Not while Compare plays the saved patch: the edits are what to keep, and coming back
            // to them saves again.
            guard !Task.isCancelled, self?.isComparing == false else { return }
            self?.saveSessionNow()
        }
    }

    func saveSessionNow() {
        saveTask?.cancel()
        // The session file describes Main, whichever part is selected.
        let main = selectedPart == .main ? currentPresetState : presetStates[.main] ?? currentPresetState
        let baselineValues = main.baseline.map { values in
            Dictionary(uniqueKeysWithValues: zip(parameters, values).map { ($0.descriptor.id, $1) })
        }
        store.saveSession(SessionState(presetName: main.presetName, isModified: main.isModified,
                                       parameters: mainValues(),
                                       presetKind: main.loadedPreset?.kind,
                                       baseline: baselineValues,
                                       parts: currentPatches(includingOff: true), morph: morph,
                                       morphGlideTime: morphGlideTime,
                                       takeFormats: take.formats, macroPages: macroPositions))
    }

    /// Current values keyed by stable parameter id.
    func currentValues() -> [String: Float] {
        Dictionary(uniqueKeysWithValues: parameters.map { ($0.descriptor.id, $0.value) })
    }
}
