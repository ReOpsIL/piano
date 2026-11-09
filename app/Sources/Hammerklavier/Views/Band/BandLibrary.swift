import AppKit
import SwiftUI
import UniformTypeIdentifiers

/// The chart picker: click to open the library, or scroll over it to step through.
struct BandLibraryButton: View {
    let band: BandModel

    @State private var isOpen = false
    @State private var steps = ScrollSteps()

    var body: some View {
        VStack(alignment: .leading, spacing: 3) {
            Text("Chords")
                .font(Typography.caption)
                .foregroundStyle(Palette.textTertiary)
            Button { isOpen.toggle() } label: {
                BandCapsule(text: band.chart?.name ?? "Your chart", width: 200, symbol: "books.vertical")
            }
            .buttonStyle(.plain)
            .focusEffectDisabled()
            .popover(isPresented: $isOpen, arrowEdge: .bottom) {
                BandLibraryList(band: band, isOpen: $isOpen)
            }
        }
        .onHover(perform: hover)
        .onDisappear { hover(false) }
        .help("Open the chart library. Scroll here to step through it.")
        .accessibilityLabel("Chords")
        .accessibilityValue(band.chart?.name ?? "Your chart")
    }

    private func hover(_ inside: Bool) {
        let id = "band-chords"
        guard inside else {
            ScrollWheelMonitor.shared.deactivate(id)
            return
        }
        steps.reset()
        let steps = steps, band = band
        ScrollWheelMonitor.shared.activate(id) { delta, precise in
            let count = steps.take(delta, precise: precise)
            guard count != 0 else { return }
            let items = band.charts
            let position = band.chart.flatMap { items.firstIndex(of: $0) } ?? 0
            let next = min(max(position + count, 0), items.count - 1)
            if next != position { band.choose(chart: items[next]) }
        }
    }
}

/// Every chart, by family, with a search field and the player's own at the end.
private struct BandLibraryList: View {
    let band: BandModel
    @Binding var isOpen: Bool

    @State private var search = ""
    @State private var family: String?

    private var families: [String] {
        var names: [String] = []
        for item in band.charts where !names.contains(item.family) { names.append(item.family) }
        if !names.contains(BandChartItem.userFamily) { names.append(BandChartItem.userFamily) }
        return names
    }

    private var shown: [BandChartItem] {
        let words = search.lowercased().split(separator: " ").map(String.init)
        return band.charts.filter { item in
            guard family == nil || item.family == family else { return false }
            let text = "\(item.name) \(item.family) \(item.chart)".lowercased()
            return words.allSatisfy { text.contains($0) }
        }
    }

    var body: some View {
        VStack(alignment: .leading, spacing: 8) {
            TextField("Search charts, or chords like Dm7", text: $search)
                .textFieldStyle(.plain)
                .font(.system(size: 13))
                .foregroundStyle(Palette.textPrimary)
                .padding(.horizontal, 10)
                .frame(height: 28)
                .recessedWell(cornerRadius: 8)
            HStack(alignment: .top, spacing: 10) {
                VStack(alignment: .leading, spacing: 2) {
                    familyRow("All", value: nil)
                    ForEach(families, id: \.self) { familyRow($0, value: $0) }
                    Spacer(minLength: 0)
                }
                .frame(width: 130)
                ScrollView {
                    LazyVStack(alignment: .leading, spacing: 1) {
                        ForEach(shown) { row($0) }
                        if shown.isEmpty {
                            Text(family == BandChartItem.userFamily
                                 ? "Your own charts live here, and stay on this Mac. Use Edit chords to add one, or import a text file."
                                 : "Nothing matches that.")
                                .font(.system(size: 12))
                                .foregroundStyle(Palette.textSecondary)
                                .padding(10)
                        }
                    }
                }
            }
            HStack {
                Button("Import Charts…", action: importCharts)
                    .buttonStyle(.plain)
                    .font(.system(size: 11))
                    .foregroundStyle(Palette.accent)
                    .help("A text file: each chart's title on a line, its chords below, and a blank line between charts.")
                Text(band.importMessage ?? "\(band.charts.count) charts, in any key")
                    .font(.system(size: 11))
                    .foregroundStyle(Palette.textTertiary)
                Spacer()
            }
        }
        .padding(12)
        .frame(width: 620, height: 420)
        .background(Palette.surfaceBottom)
    }

    private func familyRow(_ title: String, value: String?) -> some View {
        Button { family = value } label: {
            Text(title)
                .font(.system(size: 12, weight: family == value ? .semibold : .regular))
                .foregroundStyle(family == value ? Palette.accentHot : Palette.textSecondary)
                .frame(maxWidth: .infinity, alignment: .leading)
                .padding(.vertical, 3)
                .contentShape(Rectangle())
        }
        .buttonStyle(.plain)
    }

    private func row(_ item: BandChartItem) -> some View {
        let isCurrent = band.chart == item
        return HStack(spacing: 8) {
            Button {
                band.choose(chart: item)
            } label: {
                VStack(alignment: .leading, spacing: 1) {
                    Text(item.name)
                        .font(.system(size: 12, weight: .semibold))
                        .foregroundStyle(isCurrent ? Palette.accentHot : Palette.textPrimary)
                    Text(item.chart)
                        .font(.system(size: 10))
                        .foregroundStyle(Palette.textTertiary)
                        .lineLimit(1)
                }
                .frame(maxWidth: .infinity, alignment: .leading)
                .padding(.horizontal, 8)
                .padding(.vertical, 4)
                .contentShape(Rectangle())
            }
            .buttonStyle(.plain)
            if item.isUser {
                Button { band.delete(item) } label: {
                    Image(systemName: "trash").font(.system(size: 10)).foregroundStyle(Palette.textTertiary)
                }
                .buttonStyle(.plain)
                .help("Delete \(item.name)")
            }
        }
        .background(RoundedRectangle(cornerRadius: 5).fill(isCurrent ? Palette.ink.opacity(0.05) : .clear))
    }

    private func importCharts() {
        let panel = NSOpenPanel()
        panel.allowedContentTypes = [.plainText]
        panel.message = "Choose a text file of charts. They stay on this Mac."
        guard panel.runModal() == .OK, let url = panel.url else { return }
        band.importCharts(from: url)
        family = BandChartItem.userFamily
    }
}
