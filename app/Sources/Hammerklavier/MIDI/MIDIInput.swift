import CoreMIDI
import Foundation

/// Connects to every MIDI source on the system and routes their channel
/// messages to the engine.
///
/// ## Threads
/// * The receive block runs on a CoreMIDI-owned high-priority thread. It
///   decodes UMP words into MIDI 1.0 bytes and calls `hk_engine_send_midi`
///   (thread-safe per the engine contract) via `MIDIEventRouter` — the main
///   actor is never involved on the hot path, so a busy UI cannot delay notes.
/// * The client's notify block (device plugged/unplugged) hops to the main
///   actor, which re-enumerates sources and publishes their names.
@MainActor
final class MIDIInput {
    private var client = MIDIClientRef()
    private var port = MIDIPortRef()
    private var connected: [MIDIEndpointRef] = []
    private let router: MIDIEventRouter
    private let onSourcesChanged: ([String]) -> Void

    /// Description of the last CoreMIDI setup error, if any.
    private(set) var lastError: String?

    /// - Parameters:
    ///   - router: Receives decoded messages on the CoreMIDI thread.
    ///   - onSourcesChanged: Called on the main actor with the connected source names.
    init(router: MIDIEventRouter, onSourcesChanged: @escaping ([String]) -> Void) {
        self.router = router
        self.onSourcesChanged = onSourcesChanged
    }

    /// Creates the client and port and connects all current sources.
    func start() {
        guard client == 0 else { return }

        var newClient = MIDIClientRef()
        let clientStatus = MIDIClientCreateWithBlock("Hammerklavier" as CFString, &newClient,
                                                     Self.makeNotifyBlock(owner: self))
        guard clientStatus == noErr else {
            lastError = "MIDI client error \(clientStatus)"
            return
        }
        client = newClient

        var newPort = MIDIPortRef()
        let portStatus = MIDIInputPortCreateWithProtocol(client, "Hammerklavier Input" as CFString,
                                                         ._1_0, &newPort,
                                                         Self.makeReceiveBlock(router: router))
        guard portStatus == noErr else {
            lastError = "MIDI port error \(portStatus)"
            return
        }
        port = newPort
        refreshSources()
    }

    /// Re-enumerates sources: disconnects everything we were connected to and
    /// connects all sources that exist now. Disconnect-then-connect is simpler
    /// than diffing and cannot double-connect a source (which would duplicate notes).
    func refreshSources() {
        guard port != 0 else { return }
        for source in connected {
            MIDIPortDisconnectSource(port, source)
        }
        connected.removeAll()

        var names: [String] = []
        for index in 0..<MIDIGetNumberOfSources() {
            let source = MIDIGetSource(index)
            guard source != 0, MIDIPortConnectSource(port, source, nil) == noErr else { continue }
            connected.append(source)
            names.append(Self.displayName(of: source))
        }
        onSourcesChanged(names)
    }

    /// The user-visible name of an endpoint ("Digital Piano", "IAC Bus 1", ...).
    private static func displayName(of endpoint: MIDIEndpointRef) -> String {
        var unmanaged: Unmanaged<CFString>?
        guard MIDIObjectGetStringProperty(endpoint, kMIDIPropertyDisplayName, &unmanaged) == noErr,
              let name = unmanaged?.takeRetainedValue()
        else { return "MIDI Source" }
        return name as String
    }

    // MARK: - Blocks (nonisolated so they carry no main-actor isolation)

    /// Builds the receive block. Runs on CoreMIDI's thread.
    ///
    /// Each `MIDIEventPacket` holds up to 64 words; we copy the fixed-size
    /// word tuple to the stack (256 bytes, no heap) and hand the valid prefix
    /// to the parser.
    nonisolated private static func makeReceiveBlock(router: MIDIEventRouter) -> MIDIReceiveBlock {
        return { eventList, _ in
            for packetPointer in eventList.unsafeSequence() {
                var words = packetPointer.pointee.words
                let wordCount = min(Int(packetPointer.pointee.wordCount), 64)
                withUnsafeBytes(of: &words) { raw in
                    let buffer = UnsafeBufferPointer(start: raw.baseAddress?.assumingMemoryBound(to: UInt32.self),
                                                     count: wordCount)
                    UMPParser.forEachChannelMessage(in: buffer) { router.deliver($0) }
                }
            }
        }
    }

    /// Builds the notify block. CoreMIDI may call it on any thread, so we hop
    /// to the main actor before touching state.
    nonisolated private static func makeNotifyBlock(owner: MIDIInput) -> MIDINotifyBlock {
        return { [weak owner] notification in
            switch notification.pointee.messageID {
            case .msgSetupChanged, .msgObjectAdded, .msgObjectRemoved:
                Task { @MainActor in owner?.refreshSources() }
            default:
                break
            }
        }
    }
}
