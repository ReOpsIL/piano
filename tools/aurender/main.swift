// aurender: plays test notes through an installed Audio Unit instrument and writes the result to a
// WAV file. It is how a reference instrument with no command line of its own, such as a Kontakt
// library, gets the same treatment as `Pianoteq --headless` in docs/CALIBRATION.md.
//
//   aurender list
//   aurender setup  --name "Kontakt 8" --state noire.plist     # opens the plug-in's window to set it up
//   aurender render --state noire.plist --out out.wav --notes 21,24 --velocity 76 --hold 6 --gap 2
//
// It reads nothing from the instrument's files. It only plays it, as a host would. Use it with
// instruments you are licensed for, and keep what it writes out of the repository.
import AVFoundation
import AppKit
import AudioToolbox
import CoreAudioKit

func fail(_ message: String) -> Never {
    FileHandle.standardError.write(Data("aurender: \(message)\n".utf8))
    exit(1)
}

/// Leaves without running exit handlers: Kontakt's own crash during them is not worth reporting.
func finish() -> Never {
    fflush(stdout)
    _exit(0)
}

func option(_ name: String) -> String? {
    let arguments = CommandLine.arguments
    guard let index = arguments.firstIndex(of: "--\(name)"), index + 1 < arguments.count else { return nil }
    return arguments[index + 1]
}

func instruments() -> [AVAudioUnitComponent] {
    var description = AudioComponentDescription()
    description.componentType = kAudioUnitType_MusicDevice
    return AVAudioUnitComponentManager.shared().components(matching: description)
}

func load(_ description: AudioComponentDescription) -> AVAudioUnit {
    var loaded: AVAudioUnit?
    var problem: Error?
    AVAudioUnit.instantiate(with: description, options: []) { unit, error in
        loaded = unit
        problem = error
    }
    let limit = Date().addingTimeInterval(60)
    while loaded == nil, problem == nil, Date() < limit {
        RunLoop.main.run(until: Date().addingTimeInterval(0.05))
    }
    guard let loaded else { fail("could not load the plug-in: \(problem.map(String.init(describing:)) ?? "timed out")") }
    return loaded
}

/// What `setup` saves: which plug-in, and everything it wants restored.
struct SavedState {
    let description: AudioComponentDescription
    let state: [String: Any]

    func write(to path: String) {
        let plist: [String: Any] = [
            "type": description.componentType, "subtype": description.componentSubType,
            "manufacturer": description.componentManufacturer, "state": state,
        ]
        guard let data = try? PropertyListSerialization.data(fromPropertyList: plist, format: .binary, options: 0),
              (try? data.write(to: URL(fileURLWithPath: path))) != nil else { fail("could not write \(path)") }
    }

    static func read(from path: String) -> SavedState {
        guard let data = try? Data(contentsOf: URL(fileURLWithPath: path)),
              let plist = try? PropertyListSerialization.propertyList(from: data, format: nil) as? [String: Any],
              let type = plist["type"] as? UInt32, let subtype = plist["subtype"] as? UInt32,
              let manufacturer = plist["manufacturer"] as? UInt32, let state = plist["state"] as? [String: Any]
        else { fail("could not read \(path)") }
        var description = AudioComponentDescription()
        description.componentType = type
        description.componentSubType = subtype
        description.componentManufacturer = manufacturer
        return SavedState(description: description, state: state)
    }
}

// MARK: - setup

/// The plug-in's own window, from its v3 view controller or its older Cocoa view.
func pluginView(_ unit: AVAudioUnit, ready: @escaping (NSView?) -> Void) {
    if let view = cocoaView(unit.audioUnit) {
        ready(view)
        return
    }
    unit.auAudioUnit.requestViewController { controller in ready(controller?.view) }
}

func cocoaView(_ audioUnit: AudioUnit) -> NSView? {
    var size: UInt32 = 0
    var writable: DarwinBoolean = false
    guard AudioUnitGetPropertyInfo(audioUnit, kAudioUnitProperty_CocoaUI, kAudioUnitScope_Global, 0, &size, &writable) == noErr,
          size >= UInt32(MemoryLayout<AudioUnitCocoaViewInfo>.size) else { return nil }
    let raw = UnsafeMutableRawPointer.allocate(byteCount: Int(size), alignment: MemoryLayout<AudioUnitCocoaViewInfo>.alignment)
    defer { raw.deallocate() }
    guard AudioUnitGetProperty(audioUnit, kAudioUnitProperty_CocoaUI, kAudioUnitScope_Global, 0, raw, &size) == noErr else { return nil }
    let info = raw.assumingMemoryBound(to: AudioUnitCocoaViewInfo.self).pointee
    let location = info.mCocoaAUViewBundleLocation.takeRetainedValue() as URL
    let className = info.mCocoaAUViewClass.takeRetainedValue() as String
    guard let bundle = Bundle(url: location), bundle.load(),
          let factoryClass = bundle.classNamed(className) as? NSObject.Type else { return nil }
    // AUCocoaUIBase is not visible to Swift, so call its one method by name.
    let factory = factoryClass.init()
    let selector = NSSelectorFromString("uiViewForAudioUnit:withSize:")
    guard factory.responds(to: selector) else { return nil }
    typealias MakeView = @convention(c) (AnyObject, Selector, AudioUnit, NSSize) -> NSView?
    let make = unsafeBitCast(factory.method(for: selector), to: MakeView.self)
    return make(factory, selector, audioUnit, NSSize(width: 900, height: 640))
}

final class SetupDelegate: NSObject, NSApplicationDelegate {
    let unit: AVAudioUnit
    let component: AudioComponentDescription
    let path: String
    let engine = AVAudioEngine()
    var window: NSWindow?

    init(unit: AVAudioUnit, component: AudioComponentDescription, path: String) {
        self.unit = unit
        self.component = component
        self.path = path
    }

    func applicationDidFinishLaunching(_ notification: Notification) {
        engine.attach(unit)
        engine.connect(unit, to: engine.mainMixerNode, format: nil)
        try? engine.start()
        pluginView(unit) { [self] view in
            guard let view else { fail("this plug-in offers no window") }
            let bar: CGFloat = 44
            let size = view.frame.size
            let content = NSView(frame: NSRect(x: 0, y: 0, width: max(size.width, 480), height: size.height + bar))
            view.frame.origin = NSPoint(x: 0, y: bar)
            content.addSubview(view)
            let save = NSButton(title: "Save and Quit", target: self, action: #selector(saveAndQuit))
            save.keyEquivalent = "\r"
            save.frame = NSRect(x: 12, y: 8, width: 140, height: 28)
            content.addSubview(save)
            let window = NSWindow(contentRect: content.frame, styleMask: [.titled, .closable, .miniaturizable, .resizable],
                                  backing: .buffered, defer: false)
            window.title = "aurender setup: \(path)"
            window.contentView = content
            window.center()
            window.makeKeyAndOrderFront(nil)
            self.window = window
            NSApp.activate(ignoringOtherApps: true)
        }
    }

    @objc func saveAndQuit() {
        guard let state = unit.auAudioUnit.fullState else { fail("the plug-in gave no state") }
        SavedState(description: component, state: state).write(to: path)
        print("saved \(path)")
        finish()
    }
}

// MARK: - render

struct NoteEvent {
    let frame: Int
    let bytes: [UInt8]
}

func noteEvents(notes: [UInt8], velocity: UInt8, hold: Double, gap: Double, rate: Double, start: Double) -> [NoteEvent] {
    var events: [NoteEvent] = []
    var time = start
    for note in notes {
        events.append(NoteEvent(frame: Int(time * rate), bytes: [0x90, note, velocity]))
        events.append(NoteEvent(frame: Int((time + hold) * rate), bytes: [0x80, note, 64]))
        time += hold + gap
    }
    return events
}

func render(saved: SavedState) {
    let rate = Double(option("rate") ?? "") ?? 48000
    let hold = Double(option("hold") ?? "") ?? 6
    let gap = Double(option("gap") ?? "") ?? 2
    let settle = Double(option("settle") ?? "") ?? 20
    let velocity = UInt8(option("velocity") ?? "") ?? 76
    let paced = CommandLine.arguments.contains("--realtime")
    let notes = (option("notes") ?? "").split(separator: ",").compactMap { UInt8($0) }
    guard let out = option("out"), !notes.isEmpty else { fail("render needs --out and --notes") }

    let unit = load(saved.description)
    unit.auAudioUnit.fullState = saved.state

    let engine = AVAudioEngine()
    guard let format = AVAudioFormat(standardFormatWithSampleRate: rate, channels: 2) else { fail("bad format") }
    let blockFrames: AVAudioFrameCount = 256
    do {
        try engine.enableManualRenderingMode(.offline, format: format, maximumFrameCount: blockFrames)
    } catch { fail("could not set offline rendering: \(error)") }
    engine.attach(unit)
    engine.connect(unit, to: engine.mainMixerNode, format: format)
    engine.connect(engine.mainMixerNode, to: engine.outputNode, format: format)
    do { try engine.start() } catch { fail("could not start: \(error)") }

    guard let send = unit.auAudioUnit.scheduleMIDIEventBlock else { fail("the plug-in takes no MIDI events") }
    guard let buffer = AVAudioPCMBuffer(pcmFormat: format, frameCapacity: blockFrames) else { fail("no buffer") }

    // Let it load and stream its samples. A library this size takes a while, so give it real time.
    let settleEnd = Date().addingTimeInterval(settle)
    while Date() < settleEnd {
        _ = try? engine.renderOffline(blockFrames, to: buffer)
        RunLoop.main.run(until: Date().addingTimeInterval(Double(blockFrames) / rate))
    }

    let settings: [String: Any] = [AVFormatIDKey: kAudioFormatLinearPCM, AVSampleRateKey: rate, AVNumberOfChannelsKey: 2,
                                   AVLinearPCMBitDepthKey: 32, AVLinearPCMIsFloatKey: true, AVLinearPCMIsBigEndianKey: false]
    var file = try? AVAudioFile(forWriting: URL(fileURLWithPath: out), settings: settings,
                                commonFormat: .pcmFormatFloat32, interleaved: false)
    guard file != nil else { fail("could not open \(out)") }

    let events = noteEvents(notes: notes, velocity: velocity, hold: hold, gap: gap, rate: rate, start: 0)
    let totalFrames = Int((Double(notes.count) * (hold + gap)) * rate)
    if let program = UInt8(option("program") ?? "") {  // a General MIDI instrument, for players that have them
        let bytes: [UInt8] = [0xC0, program]
        bytes.withUnsafeBufferPointer { send(AUEventSampleTimeImmediate, 0, 2, $0.baseAddress!) }
        _ = try? engine.renderOffline(blockFrames, to: buffer)
    }
    var next = 0, position = 0
    let began = Date()
    var peak: Float = 0
    while position < totalFrames {
        let frames = min(Int(blockFrames), totalFrames - position)
        while next < events.count, events[next].frame < position + frames {
            let offset = max(0, events[next].frame - position)
            events[next].bytes.withUnsafeBufferPointer { bytes in
                send(AUEventSampleTimeImmediate + AUEventSampleTime(offset), 0, 3, bytes.baseAddress!)
            }
            next += 1
        }
        guard (try? engine.renderOffline(AVAudioFrameCount(frames), to: buffer)) == .success else { fail("render failed") }
        do { try file?.write(from: buffer) } catch { fail("could not write: \(error)") }
        if let left = buffer.floatChannelData?[0] {
            for n in 0..<Int(buffer.frameLength) { peak = max(peak, abs(left[n])) }
        }
        position += frames
        if paced {
            let due = began.addingTimeInterval(Double(position) / rate)
            let wait = due.timeIntervalSinceNow
            if wait > 0 { Thread.sleep(forTimeInterval: wait) }
        }
    }
    file = nil  // writes the header: nothing later would, because finish() skips clean-up
    print(String(format: "wrote %@: %.1f s in %.1f s, peak %.1f dBFS", out, Double(totalFrames) / rate,
                 -began.timeIntervalSinceNow, 20 * log10(max(peak, 1e-9))))
    finish()
}

// MARK: - main

switch CommandLine.arguments.dropFirst().first {
case "list":
    for component in instruments() { print("\(component.manufacturerName): \(component.name)") }
case "setup":
    guard let name = option("name"), let path = option("state") else { fail("setup needs --name and --state") }
    guard let component = instruments().first(where: { $0.name.localizedCaseInsensitiveContains(name) }) else { fail("no instrument called \(name)") }
    let application = NSApplication.shared
    application.setActivationPolicy(.regular)
    let unit = load(component.audioComponentDescription)
    let delegate = SetupDelegate(unit: unit, component: component.audioComponentDescription, path: path)
    application.delegate = delegate
    application.run()
case "render":
    if let name = option("name") {  // no saved state: the plug-in's defaults
        guard let component = instruments().first(where: { $0.name.localizedCaseInsensitiveContains(name) }) else { fail("no instrument called \(name)") }
        render(saved: SavedState(description: component.audioComponentDescription, state: [:]))
    } else if let path = option("state") {
        render(saved: SavedState.read(from: path))
    } else {
        fail("render needs --state or --name")
    }
default:
    fail("usage: aurender list | setup --name N --state F | render --state F --out F --notes 60,62 [--velocity 76 --hold 6 --gap 2 --settle 20 --realtime]")
}
