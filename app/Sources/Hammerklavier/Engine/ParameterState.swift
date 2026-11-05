import Observation

/// The live value of one parameter, observed individually.
///
/// Each parameter gets its own observable object (rather than one big
/// `[Float]` on the controller) so that dragging one knob invalidates only
/// that knob's view instead of all ~30 of them.
@MainActor
@Observable
final class ParameterState: Identifiable {
    let descriptor: ParameterDescriptor
    /// Current value as mirrored from / sent to the engine.
    var value: Float

    nonisolated var id: String { descriptor.id }

    init(descriptor: ParameterDescriptor, value: Float) {
        self.descriptor = descriptor
        self.value = value
    }
}

/// A named display group of parameters ("Hammer", "Drawbars", ...), in the
/// engine's display order, with the instruments it applies to.
struct ParameterGroup: Identifiable {
    let name: String
    /// Instruments the group is relevant to (`1 << hk_instrument` bits).
    let instruments: UInt32
    let parameters: [ParameterState]

    var id: String { name }

    /// True if any parameter in the group triggers a model rebuild.
    var hasRebuildParameters: Bool {
        parameters.contains { $0.descriptor.requiresRebuild }
    }

    /// Parameters of this group shown for `instrument` (excluding `excluded` ids).
    @MainActor
    func visibleParameters(for instrument: Instrument, excluding excluded: Set<String> = [],
                           showsAdvanced: Bool = true) -> [ParameterState] {
        parameters.filter { parameter in
            parameter.descriptor.isVisible(for: instrument) && !excluded.contains(parameter.descriptor.id)
                && (showsAdvanced || !parameter.descriptor.isAdvanced)
        }
    }

    /// True if the group has controls that are hidden until its card is advanced.
    @MainActor
    func hasAdvancedParameters(for instrument: Instrument) -> Bool {
        parameters.contains { $0.descriptor.isAdvanced && $0.descriptor.isVisible(for: instrument) }
    }

    /// Groups parameters by `descriptor.group` in the order of `hk_group_get_info`.
    ///
    /// Groups the engine table does not list (or an engine without a group
    /// table) are appended in first-appearance order and apply to the
    /// instruments of their parameters, so nothing silently disappears.
    @MainActor
    static func make(from parameters: [ParameterState]) -> [ParameterGroup] {
        var order: [String] = []
        var masks: [String: UInt32] = [:]
        for info in EngineHandle.groupInfos() {
            let name = EngineHandle.string(info.name)
            guard !name.isEmpty, masks[name] == nil else { continue }
            order.append(name)
            masks[name] = info.instruments == 0 ? .allInstruments : info.instruments
        }

        var members: [String: [ParameterState]] = [:]
        for parameter in parameters {
            let group = parameter.descriptor.group.isEmpty ? "General" : parameter.descriptor.group
            if masks[group] == nil {
                order.append(group)
                masks[group] = 0
            }
            members[group, default: []].append(parameter)
        }
        return order.compactMap { name in
            guard let list = members[name], !list.isEmpty else { return nil }
            var mask = masks[name] ?? 0
            if mask == 0 { mask = list.reduce(0) { $0 | $1.descriptor.instruments } }
            return ParameterGroup(name: name, instruments: mask, parameters: list)
        }
    }
}
