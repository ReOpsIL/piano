import SwiftUI

/// All parameter cards, generated from the engine's parameter table.
/// The header-mounted master volume is excluded from its group's card, and a
/// group left empty by that exclusion is hidden.
struct ParameterArea: View {
    @Environment(EngineController.self) private var controller

    /// Parameters that live in the header instead of a card.
    static let headerParameterIDs: Set<String> = ["volume"]

    var body: some View {
        CardFlowLayout(spacing: 12) {
            ForEach(controller.groups) { group in
                if group.parameters.contains(where: { !Self.headerParameterIDs.contains($0.descriptor.id) }) {
                    ParameterCard(group: group, excluded: Self.headerParameterIDs)
                }
            }
        }
    }
}
