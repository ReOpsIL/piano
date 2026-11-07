import SwiftUI

/// Where the knobs and the sliders' connection handles are on the page, so a connection can be
/// dragged from a slider to a knob and drawn as a line. Lives with the page of cards.
@MainActor @Observable
final class MacroCanvas {
    /// The coordinate space of the page area, which the knobs, handles and lines share.
    static let space = "macroCanvas"

    /// Each knob's dial, by parameter id.
    var knobFrames: [String: CGRect] = [:]
    /// The centre of each slider's connection handle.
    var handles: [MacroSlot: CGPoint] = [:]
    /// A connection being dragged out of a slider, and where the pointer is.
    var drag: (slot: MacroSlot, point: CGPoint)?
    /// The knob under the pointer that the dragged connection would join.
    var dropTarget: String?
    /// The slider whose connection ring is under the pointer: its lines are drawn.
    var shownLinks: MacroSlot?

    /// How many copies of each knob are on screen. A page that may scroll is laid out twice, and
    /// the copy that is not shown must not take away the frame of the one that is.
    @ObservationIgnored private var knobCopies: [String: Int] = [:]

    func knobAppeared(_ id: String) { knobCopies[id, default: 0] += 1 }

    func knobDisappeared(_ id: String) {
        let left = (knobCopies[id] ?? 1) - 1
        knobCopies[id] = left > 0 ? left : nil
        if left <= 0 { knobFrames[id] = nil }
    }

    /// The knob a dragged connection is over, if it may connect to it.
    func knob(at point: CGPoint, accepting: (String) -> Bool) -> String? {
        knobFrames.first { $0.value.insetBy(dx: -8, dy: -8).contains(point) && accepting($0.key) }?.key
    }
}

/// The four sliders of one page, as a slim strip above its cards: a menu of saved sets, then the
/// sliders. Each slider's small ring drags out a connection to a knob below, and hovering the ring
/// draws its connections. Hovering or moving the slider lights its knobs.
struct MacroStrip: View {
    let page: ParameterPage
    /// False on the stage view: the sliders play, but connect and rename nothing.
    var isEditable = true
    var trackHeight: CGFloat = 14

    @Environment(EngineController.self) private var controller

    var body: some View {
        let macros = controller.macros(on: page)
        HStack(alignment: .center, spacing: 16) {
            if isEditable {
                MacroSetMenu()
            } else {
                // "Effects & Room" is "effects" here, "Mod & Voices" "mod".
                Text((page.rawValue.components(separatedBy: " &").first ?? page.rawValue).lowercased())
                    .groupLabelStyle()
                    .lineLimit(1)
                    .frame(width: 110, alignment: .leading)
            }
            ForEach(macros.indices, id: \.self) { index in
                MacroFader(slot: MacroSlot(page: page, index: index), definition: macros[index],
                           trackHeight: trackHeight, isEditable: isEditable)
            }
        }
        .padding(.horizontal, 12)
        .padding(.vertical, 8)
        .raisedPanel()
    }
}

/// The lines from a slider to its knobs, drawn over the page while the pointer is on the slider's
/// connection ring or a new connection is being dragged out of it.
struct MacroLinkLines: View {
    let page: ParameterPage
    @Environment(EngineController.self) private var controller
    @Environment(MacroCanvas.self) private var canvas

    var body: some View {
        Canvas { context, _ in
            if let drag = canvas.drag, drag.slot.page == page, let start = canvas.handles[drag.slot] {
                draw(slot: drag.slot, from: start, in: &context)
                let end = canvas.dropTarget.flatMap { canvas.knobFrames[$0] }.map(Self.anchor) ?? drag.point
                var path = Path()
                path.move(to: start)
                path.addQuadCurve(to: end, control: CGPoint(x: start.x, y: end.y))
                context.stroke(path, with: .color(Palette.accentHot),
                               style: StrokeStyle(lineWidth: 1.5, lineCap: .round, dash: [4, 4]))
                context.fill(Path(ellipseIn: CGRect(x: end.x - 3, y: end.y - 3, width: 6, height: 6)),
                             with: .color(Palette.accentHot))
            } else if let slot = canvas.shownLinks, slot.page == page, let start = canvas.handles[slot] {
                draw(slot: slot, from: start, in: &context)
            }
        }
        .allowsHitTesting(false)
    }

    /// The slider's existing connections, as soft curves from its handle to the top of each knob.
    private func draw(slot: MacroSlot, from start: CGPoint, in context: inout GraphicsContext) {
        for target in controller.macros(on: slot.page)[slot.index].targets {
            guard let frame = canvas.knobFrames[target.id] else { continue }
            let end = Self.anchor(frame)
            var path = Path()
            path.move(to: start)
            path.addQuadCurve(to: end, control: CGPoint(x: start.x, y: end.y))
            context.stroke(path, with: .color(Palette.accent.opacity(0.55)),
                           style: StrokeStyle(lineWidth: 1.2, lineCap: .round))
            context.fill(Path(ellipseIn: CGRect(x: end.x - 2.5, y: end.y - 2.5, width: 5, height: 5)),
                         with: .color(Palette.accent))
        }
    }

    /// Where a line meets a knob: just above its dial.
    private static func anchor(_ frame: CGRect) -> CGPoint {
        CGPoint(x: frame.midX, y: frame.minY - 4)
    }
}

/// The saved sets of sliders for this instrument: choose one, save the sliders as one, or go back.
private struct MacroSetMenu: View {
    @Environment(EngineController.self) private var controller
    @State private var isNaming = false
    @State private var newName = ""

    var body: some View {
        let active = controller.activeMacroSetName
        let isEdited = controller.isMacroSetEdited
        Menu {
            Button {
                controller.loadMacroSet(nil)
            } label: {
                if active == nil { Label("Default", systemImage: "checkmark") } else { Text("Default") }
            }
            ForEach(controller.macroSets) { set in
                Button {
                    controller.loadMacroSet(set.name)
                } label: {
                    if active == set.name { Label(set.name, systemImage: "checkmark") } else { Text(set.name) }
                }
            }
            Divider()
            if let active, isEdited {
                Button("Save “\(active)”") { controller.saveMacroSet(named: active) }
            }
            Button("Save Sliders As…") {
                newName = active ?? ""
                isNaming = true
            }
            if isEdited {
                Button("Revert to “\(active ?? "Default")”") { controller.loadMacroSet(active) }
            }
            if let active {
                Divider()
                Button("Delete “\(active)”", role: .destructive) { controller.deleteMacroSet(active) }
            }
        } label: {
            VStack(alignment: .leading, spacing: 2) {
                Text("macros")
                    .groupLabelStyle()
                HStack(spacing: 3) {
                    Text(active ?? "Default")
                        .lineLimit(1)
                    if isEdited {
                        Text("edited").foregroundStyle(Palette.textTertiary)
                    }
                    Image(systemName: "chevron.down")
                        .font(.system(size: 7, weight: .bold))
                }
                .font(Typography.caption)
                .foregroundStyle(Palette.textSecondary)
            }
            .frame(width: 110, alignment: .leading)
            .contentShape(Rectangle())
        }
        .menuStyle(.button)
        .buttonStyle(.plain)
        .menuIndicator(.hidden)
        .fixedSize()
        .help("Sets of sliders: their names, the knobs they move and where they stand. A set works on every patch of this instrument.")
        .alert("Save the sliders as", isPresented: $isNaming) {
            TextField("Name", text: $newName)
            Button("Save") { controller.saveMacroSet(named: newName) }
            Button("Cancel", role: .cancel) {}
        } message: {
            Text("The names, the connections and where each slider stands, for every \(controller.instrument.title.lowercased()) patch.")
        }
    }
}

/// One macro: drag along it, scroll over it, and double-click to return to the patch as saved.
/// Its name opens the editor, and the ring beside it drags out a connection to a knob.
private struct MacroFader: View {
    let slot: MacroSlot
    let definition: MacroDefinition
    let trackHeight: CGFloat
    let isEditable: Bool

    @Environment(EngineController.self) private var controller
    @Environment(MacroCanvas.self) private var canvas: MacroCanvas?
    @State private var isDragging = false
    @State private var isHovering = false
    @State private var isEditing = false
    @State private var isNameHovering = false
    @State private var steps = ScrollSteps()

    /// Travel of one wheel notch: twenty notches from one end to the other.
    private static let scrollStep: Float = 0.05

    var body: some View {
        let position = controller.macroPosition(slot)
        let isMoved = abs(position - 0.5) > 0.004
        let isLit = isHovering || isDragging || controller.litMacro == slot
        let isEmpty = definition.targets.isEmpty
        VStack(alignment: .leading, spacing: 4) {
            HStack(alignment: .firstTextBaseline, spacing: 6) {
                name(isMoved: isMoved, isLit: isLit, isEmpty: isEmpty)
                Spacer(minLength: 4)
                // How far from the patch as saved, which is the centre.
                Text(isEmpty ? "" : isMoved ? Self.offset(position) : "as saved")
                    .font(Typography.knobValue)
                    .foregroundStyle(isMoved ? Palette.accent : Palette.textTertiary)
                    .lineLimit(1)
                    .fixedSize()
                if isEditable {
                    ConnectionHandle(slot: slot, isLit: isLit || isEmpty)
                        .alignmentGuide(.firstTextBaseline) { $0[VerticalAlignment.center] + 3 }
                }
            }
            track(position: position)
                .opacity(isEmpty ? 0.45 : 1)
        }
        .frame(maxWidth: .infinity, alignment: .leading)
        .help(helpText(isEmpty: isEmpty))
        .accessibilityElement(children: .contain)
        .accessibilityLabel(definition.name)
        .accessibilityValue("\(Int((position - 0.5) * 200)) percent")
        .accessibilityAdjustableAction { direction in
            controller.moveMacro(slot, to: position + (direction == .increment ? 0.05 : -0.05))
        }
    }

    @ViewBuilder
    private func name(isMoved: Bool, isLit: Bool, isEmpty: Bool) -> some View {
        let label = Text(definition.name.lowercased())
            .groupLabelStyle()
            .foregroundStyle(isEmpty ? Palette.textTertiary : isMoved || isLit ? Palette.accentHot : Palette.textSecondary)
            .lineLimit(1)
        if isEditable {
            // A small tag: the name, how many knobs it moves, and a chevron, so it reads as
            // something that opens. Outlined faintly at rest, brighter under the pointer.
            let count = definition.targets.count
            let isOpen = isNameHovering || isEditing
            Button { isEditing = true } label: {
                HStack(spacing: 5) {
                    label
                    HStack(spacing: 2) {
                        Image(systemName: "link")
                            .font(.system(size: 8, weight: .semibold))
                        Text("\(count)")
                            .font(Typography.caption)
                            .monospacedDigit()
                    }
                    .foregroundStyle(count > 0 ? Palette.accent.opacity(0.85) : Palette.textTertiary)
                    Image(systemName: "chevron.down")
                        .font(.system(size: 7, weight: .bold))
                        .foregroundStyle(isOpen ? Palette.accent : Palette.textTertiary)
                }
                .padding(.horizontal, 6)
                .padding(.vertical, 2)
                .background(Capsule().fill(isOpen ? Palette.well : Color.clear))
                .overlay(Capsule().strokeBorder(isOpen ? Palette.accent.opacity(0.45) : Palette.hairline, lineWidth: 1))
                .contentShape(Capsule())
                .padding(.leading, -6)  // the name stays lined up with the track below
            }
            .buttonStyle(.plain)
            .focusEffectDisabled()
            .onHover { isNameHovering = $0 }
            .animation(.easeOut(duration: 0.12), value: isOpen)
            .popover(isPresented: $isEditing, arrowEdge: .bottom) {
                MacroEditor(slot: slot)
                    .environment(controller)
            }
            .help(count == 0 ? "Rename this slider. Drag the ring to a knob to connect it."
                  : "Rename this slider, or set how far it moves its \(count == 1 ? "knob" : "\(count) knobs") and disconnect them.")
            .accessibilityLabel("Edit \(definition.name), \(count) \(count == 1 ? "knob" : "knobs") connected")
        } else {
            label
        }
    }

    private func helpText(isEmpty: Bool) -> String {
        guard isEditable else { return "\(definition.help) Double-click to return to the patch as saved." }
        if isEmpty { return "Drag the ring to a knob below to connect it. Click the name to rename the slider." }
        let lead = definition.help.isEmpty ? "" : definition.help + " "
        return lead + "Drag the ring to another knob to connect it, click the name to rename or tune it, double-click to return to the patch as saved."
    }

    private func track(position: Float) -> some View {
        GeometryReader { geometry in
            let width = geometry.size.width
            let x = CGFloat(position) * width
            let radius = min(6, trackHeight / 2.5)
            ZStack(alignment: .leading) {
                RoundedRectangle(cornerRadius: radius, style: .continuous)
                    .fill(Palette.well)
                    .overlay(RoundedRectangle(cornerRadius: radius, style: .continuous).strokeBorder(Palette.rimLight, lineWidth: 1))
                // Quarter marks, and the centre a little stronger: the saved patch.
                ForEach([0.25, 0.5, 0.75], id: \.self) { mark in
                    Rectangle()
                        .fill(mark == 0.5 ? Palette.textTertiary : Palette.hairline)
                        .frame(width: 1, height: mark == 0.5 ? trackHeight * 0.6 : trackHeight * 0.35)
                        .offset(x: width * mark)
                }
                Rectangle()
                    .fill(LinearGradient(colors: [Palette.accentDeep.opacity(0.5), Palette.accent.opacity(0.45)],
                                         startPoint: x < width / 2 ? .trailing : .leading,
                                         endPoint: x < width / 2 ? .leading : .trailing))
                    .frame(width: abs(x - width / 2))
                    .padding(.vertical, 1)
                    .offset(x: min(x, width / 2))
                Capsule()
                    .fill(Palette.accentHot)
                    .frame(width: 5)
                    .padding(.vertical, trackHeight > 20 ? 4 : 2)
                    .glow(radius: 6, opacity: isDragging ? 0.9 : 0.5)
                    .offset(x: max(0, min(width - 5, x - 2.5)))
            }
            .contentShape(Rectangle())
            .gesture(
                DragGesture(minimumDistance: 0)
                    .onChanged { value in
                        if !isDragging {
                            isDragging = true
                            controller.litMacro = slot
                            controller.beginMacro(slot)
                        }
                        controller.setMacro(slot, to: Float(value.location.x / width))
                    }
                    .onEnded { _ in
                        isDragging = false
                        controller.endMacro()
                        if !isHovering, controller.litMacro == slot { controller.litMacro = nil }
                    }
            )
            .simultaneousGesture(TapGesture(count: 2).onEnded { controller.resetMacro(slot) })
        }
        .frame(height: trackHeight)
        .blocksWindowDrag()
        .onHover(perform: hover)
        .onDisappear { hover(false) }
    }

    /// Lights the controls the macro moves, and lets the wheel move it, up and right raising it.
    private func hover(_ inside: Bool) {
        isHovering = inside
        let id = "macro-\(slot.page.rawValue)-\(slot.index)"
        guard inside else {
            ScrollWheelMonitor.shared.deactivate(id)
            if !isDragging, controller.litMacro == slot { controller.litMacro = nil }
            return
        }
        controller.litMacro = slot
        steps.reset()
        let steps = steps, controller = controller, slot = slot
        ScrollWheelMonitor.shared.activate(id) { delta, precise in
            let count = steps.take(delta, precise: precise)
            guard count != 0 else { return }
            controller.moveMacro(slot, to: controller.macroPosition(slot) - Float(count) * Self.scrollStep)
        }
    }

    /// The offset from the saved patch, -100 to +100.
    static func offset(_ position: Float) -> String {
        let value = Int(((position - 0.5) * 200).rounded())
        return value > 0 ? "+\(value)" : "\(value)".replacingOccurrences(of: "-", with: "−")
    }
}

/// The small ring a connection is dragged out of. Dropped on a knob of the same page, it connects
/// that knob to the slider; dropped anywhere else, nothing changes.
private struct ConnectionHandle: View {
    let slot: MacroSlot
    let isLit: Bool

    @Environment(EngineController.self) private var controller
    @Environment(MacroCanvas.self) private var canvas: MacroCanvas?
    @State private var isHovering = false

    var body: some View {
        let isDragging = canvas?.drag?.slot == slot
        Circle()
            .strokeBorder(isHovering || isDragging ? Palette.accentHot : isLit ? Palette.accent : Palette.textTertiary,
                          lineWidth: 1.5)
            .background(Circle().fill(isDragging ? Palette.accent.opacity(0.35) : Color.clear))
            .frame(width: 10, height: 10)
            .padding(3)
            .contentShape(Circle())
            .onHover(perform: hover)
            .onDisappear { hover(false) }
            .onGeometryChange(for: CGPoint.self) { proxy in
                let frame = proxy.frame(in: .named(MacroCanvas.space))
                return CGPoint(x: frame.midX, y: frame.midY)
            } action: { centre in
                canvas?.handles[slot] = centre
            }
            .gesture(
                DragGesture(minimumDistance: 2, coordinateSpace: .named(MacroCanvas.space))
                    .onChanged { value in
                        guard let canvas else { return }
                        canvas.drag = (slot, value.location)
                        canvas.dropTarget = canvas.knob(at: value.location) { controller.canConnect($0, on: slot.page) }
                    }
                    .onEnded { _ in
                        guard let canvas else { return }
                        if let target = canvas.dropTarget { controller.connectMacro(slot, to: target) }
                        canvas.drag = nil
                        canvas.dropTarget = nil
                    }
            )
            .blocksWindowDrag()
            .help("Drag to a knob on this page to connect it to the slider.")
            .accessibilityHidden(true)
    }

    /// Shows the slider's lines and lights its knobs while the pointer is on the ring.
    private func hover(_ inside: Bool) {
        isHovering = inside
        if inside {
            canvas?.shownLinks = slot
            controller.litMacro = slot
        } else {
            if canvas?.shownLinks == slot { canvas?.shownLinks = nil }
            if controller.litMacro == slot { controller.litMacro = nil }
        }
    }
}

/// A slider's name and its connections: how far, and which way, it moves each knob.
private struct MacroEditor: View {
    let slot: MacroSlot
    @Environment(EngineController.self) private var controller
    @Environment(\.dismiss) private var dismiss
    @State private var name = ""

    var body: some View {
        let definition = controller.macros(on: slot.page)[slot.index]
        VStack(alignment: .leading, spacing: 12) {
            TextField("Name", text: $name)
                .textFieldStyle(.roundedBorder)
                .onSubmit { controller.renameMacro(slot, to: name) }
            if definition.targets.isEmpty {
                Text("Drag the ring beside the slider's name to a knob on this page to connect it.")
                    .font(.system(size: 11))
                    .foregroundStyle(Palette.textSecondary)
                    .fixedSize(horizontal: false, vertical: true)
            } else {
                VStack(alignment: .leading, spacing: 8) {
                    ForEach(definition.targets, id: \.id) { target in
                        row(target)
                    }
                }
                Text("Each knob moves up or down from the patch by up to this share of its range. Drag the ring to another knob to add it.")
                    .font(.system(size: 11))
                    .foregroundStyle(Palette.textTertiary)
                    .fixedSize(horizontal: false, vertical: true)
            }
            HStack {
                Button("Clear", role: .destructive) { controller.clearMacro(slot) }
                    .disabled(definition.targets.isEmpty)
                Spacer()
                Button("Done") {
                    controller.renameMacro(slot, to: name)
                    dismiss()
                }
                    .keyboardShortcut(.defaultAction)
            }
        }
        .padding(14)
        .frame(width: 300)
        .onAppear { name = definition.name }
        .onDisappear { controller.renameMacro(slot, to: name) }
    }

    private func row(_ target: MacroTarget) -> some View {
        let parameter = controller.parameters.first { $0.descriptor.id == target.id }
        let amount = Binding(get: { target.amount },
                             set: { controller.setMacroAmount(slot, of: target.id, to: ($0 * 20).rounded() / 20) })
        return HStack(spacing: 8) {
            VStack(alignment: .leading, spacing: 1) {
                Text(parameter?.descriptor.name ?? target.id)
                    .font(.system(size: 12, weight: .medium))
                Text(parameter?.descriptor.group ?? "")
                    .font(Typography.caption)
                    .foregroundStyle(Palette.textTertiary)
            }
            .frame(width: 92, alignment: .leading)
            Slider(value: amount, in: -1...1)
                .controlSize(.small)
            Text(Self.percent(target.amount))
                .font(Typography.knobValue)
                .monospacedDigit()
                .frame(width: 40, alignment: .trailing)
            Button {
                controller.disconnectMacro(slot, from: target.id)
            } label: {
                Image(systemName: "xmark.circle.fill")
                    .foregroundStyle(Palette.textTertiary)
            }
            .buttonStyle(.plain)
            .help("Disconnect \(parameter?.descriptor.name ?? target.id)")
        }
    }

    private static func percent(_ amount: Double) -> String {
        let value = Int((amount * 100).rounded())
        return value > 0 ? "+\(value)%" : "\(value)%".replacingOccurrences(of: "-", with: "−")
    }
}
