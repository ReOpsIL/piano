import SwiftUI

/// One raised card per parameter group: engraved title, optional rebuild
/// shimmer, and a row of knobs.
struct ParameterCard: View {
    let group: ParameterGroup
    /// Parameter ids shown elsewhere (e.g. "volume" in the header).
    var excluded: Set<String> = []

    @Environment(EngineController.self) private var controller

    private var visible: [ParameterState] {
        group.parameters.filter { !excluded.contains($0.descriptor.id) }
    }

    var body: some View {
        VStack(alignment: .leading, spacing: 12) {
            HStack(spacing: 8) {
                Text(group.name.lowercased())
                    .groupLabelStyle()
                if controller.rebuildingGroups.contains(group.name) {
                    RebuildShimmer()
                        .transition(.opacity)
                }
                Spacer(minLength: 0)
            }
            .frame(height: 14)
            .animation(.easeInOut(duration: 0.25), value: controller.rebuildingGroups.contains(group.name))

            HStack(alignment: .top, spacing: 4) {
                ForEach(visible) { parameter in
                    Knob(parameter: parameter)
                        .frame(width: 66)
                }
            }
            .frame(maxWidth: .infinity)
        }
        .padding(.horizontal, 12)
        .padding(.top, 12)
        .padding(.bottom, 10)
        .raisedPanel()
    }
}
