/// Decodes Universal MIDI Packets (UMP) into classic MIDI 1.0 byte messages.
///
/// We open the CoreMIDI port with the MIDI 1.0 protocol, so CoreMIDI delivers
/// channel voice messages as UMP *message type 0x2* ("MIDI 1.0 Channel
/// Voice"), each a single 32-bit word laid out as:
///
///     bits 31-28  message type (0x2)
///     bits 27-24  group (ignored: the piano listens on all groups)
///     bits 23-16  status byte  (0x80-0xEF: 0x8n note off, 0x9n note on, 0xBn CC, ...)
///     bits 15-8   data byte 1
///     bits  7-0   data byte 2 (unused for 0xCn program change / 0xDn channel pressure)
///
/// Everything else (utility, system, SysEx, MIDI 2.0 packets) is skipped. To
/// skip correctly we must know each message's length, which UMP encodes in the
/// message type (see `wordCount(forMessageType:)`), so a single packet can
/// contain several messages of mixed types.
enum UMPParser {
    /// A decoded MIDI 1.0 channel message (1-3 bytes, stored inline so decoding
    /// never allocates).
    struct Message: Equatable, Sendable {
        var bytes: (UInt8, UInt8, UInt8)
        var count: Int

        static func == (a: Message, b: Message) -> Bool {
            a.count == b.count && a.bytes == b.bytes
        }
    }

    /// Number of 32-bit words in a UMP message, by message type (UMP spec §2.1.4).
    static func wordCount(forMessageType type: UInt32) -> Int {
        switch type {
        case 0x0, 0x1, 0x2, 0x6, 0x7: 1
        case 0x3, 0x4, 0x8, 0x9, 0xA: 2
        case 0xB, 0xC: 3
        default: 4 // 0x5, 0xD, 0xE, 0xF
        }
    }

    /// Decodes a single type-0x2 word. Returns nil for other message types or
    /// malformed status bytes.
    static func decodeMIDI1ChannelVoice(_ word: UInt32) -> Message? {
        guard word >> 28 == 0x2 else { return nil }
        let status = UInt8(truncatingIfNeeded: word >> 16)
        guard (0x80...0xEF).contains(status) else { return nil }
        let data1 = UInt8(truncatingIfNeeded: word >> 8) & 0x7F
        let data2 = UInt8(truncatingIfNeeded: word) & 0x7F
        // Program change (0xCn) and channel pressure (0xDn) carry one data byte.
        let kind = status & 0xF0
        let count = (kind == 0xC0 || kind == 0xD0) ? 2 : 3
        return Message(bytes: (status, data1, data2), count: count)
    }

    /// Walks a buffer of UMP words and calls `body` for each MIDI 1.0 channel
    /// voice message found. Truncated trailing messages are ignored.
    static func forEachChannelMessage(in words: UnsafeBufferPointer<UInt32>, _ body: (Message) -> Void) {
        var i = 0
        while i < words.count {
            let word = words[i]
            let length = wordCount(forMessageType: word >> 28)
            guard i + length <= words.count else { return }
            if let message = decodeMIDI1ChannelVoice(word) { body(message) }
            i += length
        }
    }
}
