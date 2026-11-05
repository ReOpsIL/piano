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

/// A named display group of parameters ("Hammer", "Strings", ...), in the
/// order the engine's table lists them.
struct ParameterGroup: Identifiable {
    let name: String
    let parameters: [ParameterState]

    var id: String { name }

    /// True if any parameter in the group triggers a model rebuild.
    var hasRebuildParameters: Bool {
        parameters.contains { $0.descriptor.requiresRebuild }
    }

    /// Groups parameters by `descriptor.group`, preserving first-appearance order.
    @MainActor
    static func make(from parameters: [ParameterState]) -> [ParameterGroup] {
        var order: [String] = []
        var members: [String: [ParameterState]] = [:]
        for parameter in parameters {
            let group = parameter.descriptor.group.isEmpty ? "General" : parameter.descriptor.group
            if members[group] == nil { order.append(group) }
            members[group, default: []].append(parameter)
        }
        return order.map { ParameterGroup(name: $0, parameters: members[$0] ?? []) }
    }
}
