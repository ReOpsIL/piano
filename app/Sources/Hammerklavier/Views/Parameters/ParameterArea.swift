import SwiftUI

/// All parameter cards, generated from the engine's parameter and group
/// tables and filtered for the active instrument.
///
/// Groups appear in `hk_group_get_info` order. A group (or parameter) is shown
/// only if its instrument mask contains the active instrument and it is not
/// hidden; the header-mounted master volume is excluded, and a group left
/// empty by the filtering disappears. Switching instruments (usually by
/// loading a preset) animates cards in and out and slides the rest into place.
struct ParameterArea: View {
    @Environment(EngineController.self) private var controller

    /// Parameters that live in the header instead of a card.
    static let headerParameterIDs: Set<String> = ["volume"]

    var body: some View {
        let instrument = controller.instrument
        let cards = controller.groups.compactMap { group -> (String, [ParameterState])? in
            guard instrument.isIncluded(in: group.instruments) else { return nil }
            let visible = group.visibleParameters(for: instrument, excluding: Self.headerParameterIDs)
            return visible.isEmpty ? nil : (group.name, visible)
        }
        CardFlowLayout(spacing: 12) {
            ForEach(cards, id: \.0) { name, parameters in
                ParameterCard(name: name, parameters: parameters)
                    .transition(.opacity.combined(with: .scale(scale: 0.97)))
            }
        }
        .animation(.spring(response: 0.45, dampingFraction: 0.88), value: instrument)
    }
}
