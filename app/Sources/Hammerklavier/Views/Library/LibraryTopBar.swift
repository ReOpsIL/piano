import SwiftUI

/// Search well, instrument filter chips and the close button.
struct LibraryTopBar: View {
    @Environment(EngineController.self) private var controller

    var body: some View {
        @Bindable var browser = controller.browser
        HStack(spacing: 16) {
            searchWell(query: $browser.query)
            Spacer(minLength: 8)
            InstrumentFilterChips(selection: $browser.instrumentFilter)
            closeButton
        }
        .padding(.horizontal, 16)
        .frame(height: 60)
    }

    private func searchWell(query: Binding<String>) -> some View {
        let browser = controller.browser
        return HStack(spacing: 8) {
            Image(systemName: "magnifyingglass")
                .font(.system(size: 12, weight: .semibold))
                .foregroundStyle(query.wrappedValue.isEmpty ? Palette.textTertiary : Palette.accent)
            LibrarySearchField(text: query,
                               placeholder: "Search presets, sounds, styles…",
                               focusRequest: browser.searchFocusRequest,
                               registerFocuser: { browser.focusSearchField = $0 })
                .frame(height: 20)
            if !query.wrappedValue.isEmpty {
                Button {
                    query.wrappedValue = ""
                    browser.requestSearchFocus()
                } label: {
                    Image(systemName: "xmark.circle.fill")
                        .font(.system(size: 12))
                        .foregroundStyle(Palette.textTertiary)
                }
                .buttonStyle(.plain)
                .focusEffectDisabled()
                .help("Clear search")
            } else {
                KeyHint("⌘F")
            }
        }
        .padding(.horizontal, 12)
        .frame(width: 360, height: 34)
        .background(Capsule().fill(Palette.well.shadow(.inner(color: .black.opacity(0.85), radius: 3, y: 1))))
        .overlay(Capsule().strokeBorder(query.wrappedValue.isEmpty ? Color.white.opacity(0.06) : Palette.accent.opacity(0.35),
                                        lineWidth: 1))
    }

    private var closeButton: some View {
        Button {
            controller.browser.close()
        } label: {
            Image(systemName: "xmark")
                .font(.system(size: 10, weight: .bold))
                .foregroundStyle(Palette.textSecondary)
                .frame(width: 26, height: 26)
                .background(Circle().fill(Color.white.opacity(0.05)))
                .overlay(Circle().strokeBorder(Palette.hairline, lineWidth: 1))
                .contentShape(Circle())
        }
        .buttonStyle(.plain)
        .focusEffectDisabled()
        .help("Close (Esc)")
    }
}

/// All and one chip per instrument, with a highlight that slides between them.
/// Eight names do not fit beside the search field, so a chip shows its glyph,
/// and its name only while it is chosen; the pointer shows the rest.
struct InstrumentFilterChips: View {
    @Binding var selection: Instrument?
    @Namespace private var highlight

    var body: some View {
        HStack(spacing: 2) {
            chip(nil, title: "All", symbol: nil)
            ForEach(Instrument.allCases) { instrument in
                chip(instrument, title: instrument.title, symbol: instrument.symbol)
            }
        }
        .padding(3)
        .background(Capsule().fill(Palette.well))
        .overlay(Capsule().strokeBorder(Color.white.opacity(0.05), lineWidth: 1))
        .animation(.spring(response: 0.3, dampingFraction: 0.82), value: selection)
    }

    private func chip(_ value: Instrument?, title: String, symbol: String?) -> some View {
        let isOn = selection == value
        return Button {
            selection = value
        } label: {
            HStack(spacing: 5) {
                if let symbol {
                    Image(systemName: symbol).font(.system(size: 10, weight: .bold))
                }
                if symbol == nil || isOn {
                    Text(title).font(.system(size: 11, weight: .semibold))
                        .lineLimit(1)
                        .fixedSize()
                }
            }
            .foregroundStyle(isOn ? Palette.accentHot : Palette.textSecondary)
            .padding(.horizontal, symbol == nil || isOn ? 11 : 9)
            .frame(height: 26)
            .background {
                if isOn {
                    Capsule()
                        .fill(Color.white.opacity(0.07))
                        .overlay(Capsule().strokeBorder(Palette.accent.opacity(0.45), lineWidth: 1))
                        .matchedGeometryEffect(id: "chip", in: highlight)
                }
            }
            .contentShape(Capsule())
        }
        .buttonStyle(.plain)
        .focusEffectDisabled()
        .help(value == nil ? "Every instrument" : "Only \(title)")
        .accessibilityLabel(title)
        .accessibilityAddTraits(isOn ? .isSelected : [])
    }
}

/// A tiny key-cap hint ("⌘F", "↩").
struct KeyHint: View {
    let label: String
    init(_ label: String) { self.label = label }

    var body: some View {
        Text(label)
            .font(.system(size: 9.5, weight: .semibold, design: .rounded))
            .foregroundStyle(Palette.textTertiary)
            .padding(.horizontal, 5)
            .padding(.vertical, 1.5)
            .background(RoundedRectangle(cornerRadius: 4, style: .continuous).fill(Color.white.opacity(0.05)))
            .overlay(RoundedRectangle(cornerRadius: 4, style: .continuous).strokeBorder(Color.white.opacity(0.08), lineWidth: 0.5))
            .fixedSize()
    }
}
