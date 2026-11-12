import CoreAudio
import Foundation

/// An output device the player can choose, named as macOS names it.
package struct AudioDeviceInfo: Identifiable, Hashable, Sendable {
    /// Core Audio's ID, valid until the device goes away.
    package let id: AudioDeviceID
    /// The persistent identifier: the same interface has the same UID after a restart or a replug,
    /// so it is what the choice is saved as.
    package let uid: String
    package let name: String
    /// Output channels across all of its streams.
    package let outputChannels: Int
}

/// Lists the output devices and watches for them coming and going.
///
/// A player who chose an interface wants it back as soon as it is plugged in again, without a
/// trip to a menu, so the host listens for the device list changing.
package enum AudioDevices {
    /// Every device with at least two output channels, in the order macOS lists them.
    package static func outputs() -> [AudioDeviceInfo] {
        var address = AudioObjectPropertyAddress(mSelector: kAudioHardwarePropertyDevices,
                                                 mScope: kAudioObjectPropertyScopeGlobal,
                                                 mElement: kAudioObjectPropertyElementMain)
        var size: UInt32 = 0
        let system = AudioObjectID(kAudioObjectSystemObject)
        guard AudioObjectGetPropertyDataSize(system, &address, 0, nil, &size) == noErr, size > 0 else { return [] }
        var ids = [AudioDeviceID](repeating: 0, count: Int(size) / MemoryLayout<AudioDeviceID>.size)
        guard AudioObjectGetPropertyData(system, &address, 0, nil, &size, &ids) == noErr else { return [] }
        return ids.compactMap { id in
            let channels = outputChannelCount(of: id)
            guard channels >= 2, let uid = string(kAudioDevicePropertyDeviceUID, of: id) else { return nil }
            let name = string(kAudioObjectPropertyName, of: id) ?? "Audio Device"
            return AudioDeviceInfo(id: id, uid: uid, name: name, outputChannels: channels)
        }
    }

    /// The device with this UID, if it is connected now.
    package static func device(uid: String) -> AudioDeviceInfo? {
        outputs().first { $0.uid == uid }
    }

    /// The device macOS sends sound to by default.
    package static func defaultOutput() -> AudioDeviceID? {
        var address = AudioObjectPropertyAddress(mSelector: kAudioHardwarePropertyDefaultOutputDevice,
                                                 mScope: kAudioObjectPropertyScopeGlobal,
                                                 mElement: kAudioObjectPropertyElementMain)
        var device = AudioDeviceID(0)
        var size = UInt32(MemoryLayout<AudioDeviceID>.size)
        guard AudioObjectGetPropertyData(AudioObjectID(kAudioObjectSystemObject), &address, 0, nil, &size,
                                         &device) == noErr, device != kAudioObjectUnknown else { return nil }
        return device
    }

    /// The device's name, for the meter's panel.
    package static func name(of device: AudioDeviceID) -> String? {
        string(kAudioObjectPropertyName, of: device)
    }

    /// Calls `changed` on the main actor whenever a device is added or removed. Returns the
    /// listener, to pass to `stopWatching`.
    package static func watch(_ changed: @escaping @MainActor () -> Void) -> AudioObjectPropertyListenerBlock? {
        var address = devicesAddress
        let block: AudioObjectPropertyListenerBlock = { _, _ in
            Task { @MainActor in changed() }
        }
        guard AudioObjectAddPropertyListenerBlock(AudioObjectID(kAudioObjectSystemObject), &address,
                                                  listenerQueue, block) == noErr else { return nil }
        return block
    }

    package static func stopWatching(_ block: @escaping AudioObjectPropertyListenerBlock) {
        var address = devicesAddress
        AudioObjectRemovePropertyListenerBlock(AudioObjectID(kAudioObjectSystemObject), &address,
                                               listenerQueue, block)
    }

    // MARK: Private

    private static let listenerQueue = DispatchQueue(label: "Hammerklavier.AudioDevices", qos: .utility)
    private static var devicesAddress: AudioObjectPropertyAddress {
        AudioObjectPropertyAddress(mSelector: kAudioHardwarePropertyDevices,
                                   mScope: kAudioObjectPropertyScopeGlobal,
                                   mElement: kAudioObjectPropertyElementMain)
    }

    private static func outputChannelCount(of device: AudioDeviceID) -> Int {
        var address = AudioObjectPropertyAddress(mSelector: kAudioDevicePropertyStreamConfiguration,
                                                 mScope: kAudioObjectPropertyScopeOutput,
                                                 mElement: kAudioObjectPropertyElementMain)
        var size: UInt32 = 0
        guard AudioObjectGetPropertyDataSize(device, &address, 0, nil, &size) == noErr, size > 0 else { return 0 }
        let raw = UnsafeMutableRawPointer.allocate(byteCount: Int(size), alignment: MemoryLayout<AudioBufferList>.alignment)
        defer { raw.deallocate() }
        guard AudioObjectGetPropertyData(device, &address, 0, nil, &size, raw) == noErr else { return 0 }
        let list = UnsafeMutableAudioBufferListPointer(raw.assumingMemoryBound(to: AudioBufferList.self))
        return list.reduce(0) { $0 + Int($1.mNumberChannels) }
    }

    private static func string(_ selector: AudioObjectPropertySelector, of device: AudioDeviceID) -> String? {
        var address = AudioObjectPropertyAddress(mSelector: selector, mScope: kAudioObjectPropertyScopeGlobal,
                                                 mElement: kAudioObjectPropertyElementMain)
        var value: Unmanaged<CFString>?
        var size = UInt32(MemoryLayout<Unmanaged<CFString>?>.size)
        guard AudioObjectGetPropertyData(device, &address, 0, nil, &size, &value) == noErr,
              let string = value?.takeRetainedValue() else { return nil }
        return string as String
    }
}
