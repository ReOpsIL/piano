import Foundation
import Observation
import Voicing

/// The voicing panel's state: which key and quantity are being worked on, the reach of an edit,
/// and the selected part's voicing as the engine holds it.
///
/// The engine is the voicing's home (it travels with the part's parameters, and a factory preset
/// clears it), so this model keeps only a copy to draw, re-read after loads (`reload`). Edits go
/// to the engine at once, through the controller's part queue like the knobs, and are undone here,
/// a gesture to a step, while the panel is open. Bypass plays the part unvoiced for comparison;
/// the voicing is kept aside meanwhile and is what a save writes.
@MainActor
@Observable
final class VoicingModel {
    static let quantities = EngineHandle.voicingQuantities

    var isOpen = false {
        didSet {
            guard isOpen != oldValue else { return }
            if isOpen {
                reload()
            } else {
                endBypass()
            }
        }
    }

    /// The key being voiced (0 = A0), kept on the keyboard.
    var selectedKey: Int {
        get { key }
        set {
            let clamped = min(max(newValue, 0), VoicingCurve.keyCount - 1)
            guard clamped != key else { return }
            key = clamped
            refreshPhysics()
        }
    }
    private var key = 39
    /// The quantity drawn as a curve.
    var selectedQuantityID = "level"
    /// How many keys on either side of the edited key share an edit (0 = that key alone).
    var reach = 4
    /// Selects each key as it is played.
    var followsPlaying = true
    /// Velocity of the Play button: pianissimo, mezzo-forte, fortissimo.
    var playVelocity: Float = 0.6
    /// Which page of the panel is showing: the keys, or the whole piano's calibration.
    var page: Page = .keys

    enum Page: Hashable { case keys, calibration }

    /// The selected part's voicing as drawn (the kept-aside one while bypassed).
    private(set) var curves = PatchVoicing()
    /// The part `curves` belongs to.
    private(set) var part = KeyboardPart.main
    /// True while the part plays without its voicing.
    var isBypassed: Bool { bypassed != nil }
    /// The selected key's physics, worked out off the main thread after each change.
    private(set) var physics: KeyPhysics?

    @ObservationIgnored private weak var controller: EngineController?
    @ObservationIgnored private var bypassed: PatchVoicing?
    @ObservationIgnored private var undoSteps: [KeyboardPart: [PatchVoicing]] = [:]
    @ObservationIgnored private var redoSteps: [KeyboardPart: [PatchVoicing]] = [:]
    @ObservationIgnored private var lastEdit = Date.distantPast
    @ObservationIgnored private var physicsTask: Task<Void, Never>?
    @ObservationIgnored private var playTask: Task<Void, Never>?
    /// Edits closer together than this are one step of undo (a drag).
    private static let gestureGap: TimeInterval = 0.6
    private static let undoMemory = 100

    func attach(_ controller: EngineController) {
        self.controller = controller
    }

    var selectedQuantity: VoicingQuantity? {
        Self.quantities.first { $0.id == selectedQuantityID }
    }

    /// The quantities by group, in the engine's order.
    var groups: [(name: String, quantities: [VoicingQuantity])] {
        var result: [(name: String, quantities: [VoicingQuantity])] = []
        for quantity in Self.quantities {
            if let last = result.indices.last, result[last].name == quantity.group {
                result[last].quantities.append(quantity)
            } else {
                result.append((quantity.group, [quantity]))
            }
        }
        return result
    }

    /// True if the selected part plays an acoustic piano, the only instrument with keys to voice.
    var isAvailable: Bool { controller?.instrument == .acoustic }

    func toggle() { isOpen.toggle() }

    /// True while ⌘Z belongs to the key voicing: the panel is open on its keys. On the calibration
    /// page the knobs are ordinary parameters, undone with the rest of the sound.
    var ownsUndo: Bool { isOpen && page == .keys }

    // MARK: Reading

    func amounts(_ quantity: VoicingQuantity) -> [Float] { curves.amounts(for: quantity.id) }

    func amount(_ quantity: VoicingQuantity, key: Int? = nil) -> Float {
        let k = key ?? selectedKey
        return (0..<VoicingCurve.keyCount).contains(k) ? amounts(quantity)[k] : 0
    }

    /// True if any quantity changes the key.
    func isVoiced(key: Int) -> Bool {
        curves.curves.values.contains { $0[key] != 0 }
    }

    /// The voicing a save of `part` should keep: what the engine holds, or what bypass set aside.
    func patchVoicing(of part: KeyboardPart) -> PatchVoicing? {
        if part == self.part, let bypassed { return bypassed.isNeutral ? nil : bypassed }
        guard let engine = controller?.currentEngine else { return nil }
        let voicing = engine.patchVoicing(part: part)
        return voicing.isNeutral ? nil : voicing
    }

    /// Re-reads the selected part's voicing from the engine (after a load, a part change, an undo).
    func reload() {
        guard let controller else { return }
        if controller.selectedPart != part {
            endBypass()
            part = controller.selectedPart
        }
        guard !isBypassed, let engine = controller.currentEngine else { return }
        let fresh = engine.patchVoicing(part: part)
        if fresh != curves { curves = fresh }
        refreshPhysics()
    }

    // MARK: Editing

    /// Sets `quantity` at `key` (the selected key by default) to `amount`, moving the keys within
    /// the reach with it.
    func set(_ quantity: VoicingQuantity, to amount: Float, key: Int? = nil) {
        let k = key ?? selectedKey
        change(quantity) { VoicingCurve.edit($0, key: k, to: amount, reach: reach) }
    }

    /// Puts `quantity` back to neutral at the selected key, and its neighbours within the reach.
    func resetKey(_ quantity: VoicingQuantity) {
        change(quantity) { VoicingCurve.reset($0, key: selectedKey, reach: reach) }
    }

    /// Puts every quantity back to neutral at the selected key, and its neighbours within the reach.
    func resetKeyEverywhere() {
        record()
        for quantity in Self.quantities {
            curves.set(VoicingCurve.reset(amounts(quantity), key: selectedKey, reach: reach), for: quantity.id)
        }
        sendAll()
    }

    /// Evens out a whole curve.
    func smooth(_ quantity: VoicingQuantity) {
        change(quantity) { VoicingCurve.smoothed($0, passes: 2) }
    }

    /// Flattens one curve.
    func resetCurve(_ quantity: VoicingQuantity) {
        change(quantity) { _ in VoicingCurve.neutral }
    }

    /// Removes the whole voicing of the part.
    func resetAll() {
        guard !curves.isNeutral else { return }
        record()
        curves = PatchVoicing()
        sendAll()
    }

    /// Ends a drag, so the next change is a step of its own.
    func endGesture() { lastEdit = .distantPast }

    private func change(_ quantity: VoicingQuantity, _ transform: ([Float]) -> [Float]) {
        let before = amounts(quantity)
        let after = VoicingCurve.normalized(transform(before))
        guard after != before else { return }
        record()
        curves.set(after, for: quantity.id)
        send(quantity, after)
    }

    // MARK: Undo

    var canUndo: Bool { !(undoSteps[part] ?? []).isEmpty }
    var canRedo: Bool { !(redoSteps[part] ?? []).isEmpty }

    func undo() {
        guard var steps = undoSteps[part], let previous = steps.popLast() else { return }
        undoSteps[part] = steps
        redoSteps[part, default: []].append(curves)
        curves = previous
        lastEdit = .distantPast
        sendAll()
    }

    func redo() {
        guard var steps = redoSteps[part], let next = steps.popLast() else { return }
        redoSteps[part] = steps
        undoSteps[part, default: []].append(curves)
        curves = next
        lastEdit = .distantPast
        sendAll()
    }

    /// Keeps the voicing before a change, unless the change continues the last gesture.
    private func record() {
        endBypass()
        let now = Date()
        defer { lastEdit = now }
        guard now.timeIntervalSince(lastEdit) > Self.gestureGap || !canUndo else { return }
        var steps = undoSteps[part] ?? []
        steps.append(curves)
        if steps.count > Self.undoMemory { steps.removeFirst(steps.count - Self.undoMemory) }
        undoSteps[part] = steps
        redoSteps[part] = []
    }

    // MARK: Bypass

    /// Plays the part without its voicing, or with it again.
    func toggleBypass() {
        if isBypassed {
            endBypass()
        } else {
            bypassed = curves
            sendToEngine(nil)
        }
    }

    private func endBypass() {
        guard let kept = bypassed else { return }
        bypassed = nil
        sendToEngine(kept)
    }

    // MARK: Playing

    /// Plays the selected key, as a voicer strikes the note they are working on.
    func playSelectedKey() {
        guard let engine = controller?.currentEngine else { return }
        let note = selectedKey + VoicingCurve.firstMIDINote
        playTask?.cancel()
        engine.noteOff(note)
        engine.noteOn(note, velocity: playVelocity)
        playTask = Task { @MainActor [weak engine] in
            try? await Task.sleep(for: .seconds(1.6))
            guard !Task.isCancelled else { return }
            engine?.noteOff(note)
        }
    }

    /// Follows the keys as they are played: the newest key held becomes the selected one.
    func keysChanged(from old: [Bool], to new: [Bool]) {
        guard followsPlaying, isOpen else { return }
        for key in new.indices where key < old.count && new[key] && !old[key] {
            selectedKey = key
            return
        }
    }

    // MARK: Engine

    private func send(_ quantity: VoicingQuantity, _ amounts: [Float]) {
        let part = part
        controller?.sendToPart(part) { $0.setVoicing(quantity.index, amounts, part: part) }
        changed()
    }

    private func sendAll() {
        sendToEngine(curves)
        changed()
    }

    private func sendToEngine(_ voicing: PatchVoicing?) {
        let part = part
        controller?.sendToPart(part) { $0.setPatchVoicing(voicing, part: part) }
        refreshPhysics()
    }

    private func changed() {
        controller?.voicingEdited()
        refreshPhysics()
    }

    /// Works out the selected key's physics again, after the edits have reached the engine.
    private func refreshPhysics() {
        guard isOpen, let controller, let engine = controller.currentEngine else { return }
        let key = selectedKey
        let part = part
        physicsTask?.cancel()
        physicsTask = Task { @MainActor [weak self] in
            try? await Task.sleep(for: .milliseconds(120))
            guard !Task.isCancelled else { return }
            await controller.partQueueDrained()
            let physics = await Task.detached(priority: .userInitiated) { engine.describeKey(key, part: part) }.value
            guard !Task.isCancelled, let self, self.selectedKey == key, self.part == part else { return }
            self.physics = physics
        }
    }
}

extension EngineController {
    /// HK_VOICING: opens the panel; "demo" voices a few keys so its curves show, "calibration"
    /// shows the calibration page.
    func openVoicingForDebug(_ mode: String) {
        voicing.isOpen = true
        if mode == "calibration" { voicing.page = .calibration }
        guard mode == "demo", let level = VoicingModel.quantities.first(where: { $0.id == "level" }),
              let hardness = VoicingModel.quantities.first(where: { $0.id == "hardness" }) else { return }
        voicing.reach = 6
        voicing.set(hardness, to: -0.4, key: 51)
        voicing.set(hardness, to: 0.3, key: 20)
        voicing.reach = 0
        voicing.set(level, to: 0.25, key: 39)
        voicing.selectedQuantityID = "hardness"
        voicing.selectedKey = 51
    }
}
