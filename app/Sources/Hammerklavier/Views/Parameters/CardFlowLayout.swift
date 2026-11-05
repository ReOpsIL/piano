import SwiftUI

/// Lays parameter cards out in rows like text, then stretches each row to the
/// full width.
///
/// A plain adaptive grid would give every card the same width, but the cards
/// hold different numbers of knobs (2...5). Here each card gets its ideal width,
/// rows are filled greedily, and the leftover space in a row is shared out in
/// proportion to the cards' ideal widths — so knob spacing stays consistent
/// across a row and every row ends flush with the window edge.
struct CardFlowLayout: Layout {
    var spacing: CGFloat = 12

    private struct Row {
        var indices: [Int] = []
        var idealWidth: CGFloat = 0
        var height: CGFloat = 0
    }

    func sizeThatFits(proposal: ProposedViewSize, subviews: Subviews, cache: inout ()) -> CGSize {
        let width = proposal.width ?? subviews.reduce(0) { $0 + $1.sizeThatFits(.unspecified).width }
        let rows = makeRows(width: width, subviews: subviews)
        let height = rows.reduce(0) { $0 + $1.height } + spacing * CGFloat(max(rows.count - 1, 0))
        return CGSize(width: width, height: height)
    }

    func placeSubviews(in bounds: CGRect, proposal: ProposedViewSize, subviews: Subviews, cache: inout ()) {
        var y = bounds.minY
        for row in makeRows(width: bounds.width, subviews: subviews) {
            let gaps = spacing * CGFloat(row.indices.count - 1)
            let stretch = row.idealWidth > 0 ? max(bounds.width - gaps, 0) / row.idealWidth : 1
            var x = bounds.minX
            for index in row.indices {
                let ideal = subviews[index].sizeThatFits(.unspecified).width
                let width = ideal * stretch
                subviews[index].place(at: CGPoint(x: x, y: y), anchor: .topLeading,
                                      proposal: ProposedViewSize(width: width, height: row.height))
                x += width + spacing
            }
            y += row.height + spacing
        }
    }

    /// Greedy row packing by ideal width.
    private func makeRows(width: CGFloat, subviews: Subviews) -> [Row] {
        var rows: [Row] = []
        var current = Row()
        for (index, subview) in subviews.enumerated() {
            let size = subview.sizeThatFits(.unspecified)
            let needed = current.indices.isEmpty ? size.width : current.idealWidth + spacing + size.width
            if needed > width, !current.indices.isEmpty {
                rows.append(current)
                current = Row()
            }
            current.indices.append(index)
            current.idealWidth += size.width
            current.height = max(current.height, size.height)
        }
        if !current.indices.isEmpty { rows.append(current) }
        return rows
    }
}
