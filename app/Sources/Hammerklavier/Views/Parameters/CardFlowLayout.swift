import SwiftUI

/// Lays parameter cards out in rows like text, and stretches a row that is
/// nearly full to the full width.
///
/// A plain adaptive grid would give every card the same width, but the cards
/// hold different numbers of controls. Here each card gets its ideal width,
/// rows are filled greedily, and the leftover space in a row is shared out in
/// proportion to the cards' ideal widths, so knob spacing stays consistent
/// across a row. A row with much room to spare stretches only a little and
/// starts at the left: one knob in a card the width of the window reads as an
/// empty card, not as a roomy one.
struct CardFlowLayout: Layout {
    var spacing: CGFloat = 12
    /// How much wider than its ideal width a card may grow.
    var maxStretch: CGFloat = 1.3

    private struct Row {
        var indices: [Int] = []
        var idealWidth: CGFloat = 0
    }

    func sizeThatFits(proposal: ProposedViewSize, subviews: Subviews, cache: inout ()) -> CGSize {
        let width = proposal.width ?? subviews.reduce(0) { $0 + $1.sizeThatFits(.unspecified).width }
        let rows = makeRows(width: width, subviews: subviews)
        let height = rows.reduce(0) { $0 + rowHeight($1, width: width, subviews: subviews) }
            + spacing * CGFloat(max(rows.count - 1, 0))
        return CGSize(width: width, height: height)
    }

    func placeSubviews(in bounds: CGRect, proposal: ProposedViewSize, subviews: Subviews, cache: inout ()) {
        var y = bounds.minY
        for row in makeRows(width: bounds.width, subviews: subviews) {
            let height = rowHeight(row, width: bounds.width, subviews: subviews)
            var x = bounds.minX
            for (index, width) in zip(row.indices, widths(of: row, in: bounds.width, subviews: subviews)) {
                subviews[index].place(at: CGPoint(x: x, y: y), anchor: .topLeading,
                                      proposal: ProposedViewSize(width: width, height: height))
                x += width + spacing
            }
            y += height + spacing
        }
    }

    /// The width each card of a row gets: its ideal share of the row, stretched at most
    /// `maxStretch`, and never more than the whole row (a card wider than the window wraps).
    private func widths(of row: Row, in width: CGFloat, subviews: Subviews) -> [CGFloat] {
        let gaps = spacing * CGFloat(row.indices.count - 1)
        let room = max(width - gaps, 0)
        let fill = row.idealWidth > 0 ? room / row.idealWidth : 1
        let stretch = min(fill, maxStretch)
        return row.indices.map { min(subviews[$0].sizeThatFits(.unspecified).width * stretch, room) }
    }

    /// A row is as tall as its tallest card at the width it is given.
    private func rowHeight(_ row: Row, width: CGFloat, subviews: Subviews) -> CGFloat {
        zip(row.indices, widths(of: row, in: width, subviews: subviews)).map { index, cardWidth in
            subviews[index].sizeThatFits(ProposedViewSize(width: cardWidth, height: nil)).height
        }.max() ?? 0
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
        }
        if !current.indices.isEmpty { rows.append(current) }
        return rows
    }
}
