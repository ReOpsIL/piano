import AppKit
import Foundation

/// Walks every control through the same calls the UI makes and checks the engine received them.
///
/// `hk_param_audit` proves the engine reacts to a value. This proves the value gets there from the
/// app, on the right part: it covers the Swift half, which engine tests cannot see. It runs with
/// `HK_AUDIT=/path/report.txt` in debug builds (see `scripts/audit_controls.sh`).
extension EngineController {
    /// One sound per instrument, and the instrument each should show.
    private static let auditSounds: [(preset: String, instrument: Instrument)] = [
        ("Concert Grand", .acoustic), ("Tine Stage", .electric), ("Gospel", .organ),
        ("Unison Lead", .synth), ("Vibraphone", .modal), ("Frozen Bells", .particles), ("Spanish Cedar", .guitar), ("Studio Kit", .drums),
    ]

    func runControlAudit(reportPath: String) async {
        var lines: [String] = []
        var checks = 0
        var failures = 0
        func check(_ condition: Bool, _ message: @autoclosure () -> String) {
            checks += 1
            if !condition {
                failures += 1
                lines.append("FAIL  \(message())")
            }
        }

        guard let engine = currentEngine else {
            try? "FAIL  no engine\n".write(toFile: reportPath, atomically: true, encoding: .utf8)
            exit(1)
        }

        for part in [KeyboardPart.main, .coupled] {
            selectPart(part)
            for sound in Self.auditSounds {
                guard let item = library.item(for: PresetReference(kind: .factory, name: sound.preset)) else {
                    check(false, "\(sound.preset) is not in the library")
                    continue
                }
                load(item, recordsRecent: false)
                await waitForSound(sound.preset)
                await partQueueDrained()
                check(instrument == sound.instrument, "\(part.title): \(sound.preset) shows \(instrument.title)")

                for group in groups where sound.instrument.isIncluded(in: group.instruments) {
                    let visible = group.visibleParameters(for: sound.instrument)
                    for parameter in visible {
                        await checkControl(parameter, on: part, instrument: sound.instrument, engine: engine, check: check)
                    }
                }
                // Every parameter of this instrument must be on some card.
                let shown = Set(groups.flatMap { $0.visibleParameters(for: sound.instrument) }.map(\.descriptor.id))
                for parameter in parameters where parameter.descriptor.isVisible(for: sound.instrument) {
                    check(shown.contains(parameter.descriptor.id),
                          "\(parameter.descriptor.id) has no card on \(sound.instrument.title)")
                }
            }
        }

        // The part settings and Morph.
        for part in [KeyboardPart.main, .lower, .coupled, .pedal] {
            if part != .main {
                updateLayout(part) { $0.enabled = true }
                await partQueueDrained()
            }
            let original = model(of: part).layout
            updateLayout(part) {
                $0.levelDb = -7
                $0.pan = 0.25
                $0.transpose = 5
                $0.velocityLow = 11
                $0.velocityHigh = 111
                $0.receivePedals.toggle()
                if part != .main { $0.lowNotePriority.toggle() }
            }
            await partQueueDrained()
            let sent = model(of: part).layout
            check(engine.partLayout(part) == sent, "\(part.title): the part settings did not reach the engine")
            updateLayout(part) { $0 = original }
            await partQueueDrained()
        }
        setMorph(0.2)
        check(abs(engine.morph - 0.2) < 0.0001, "Morph did not reach the engine")
        setMorph(0.5)

        lines.append("\(checks) checks, \(failures) failed")
        try? (lines.joined(separator: "\n") + "\n").write(toFile: reportPath, atomically: true, encoding: .utf8)
        exit(failures == 0 ? 0 : 1)
    }

    private func waitForSound(_ name: String) async {
        for _ in 0..<500 where presetName != name {
            try? await Task.sleep(for: .milliseconds(10))
        }
    }

    private func checkControl(_ parameter: ParameterState, on part: KeyboardPart, instrument: Instrument,
                              engine: EngineHandle, check: (Bool, @autoclosure () -> String) -> Void) async {
        let descriptor = parameter.descriptor
        let label = "\(part.title) \(instrument.title) \(descriptor.id)"
        let owner = descriptor.isShared ? KeyboardPart.main : part
        let other = owner == .main ? KeyboardPart.coupled : KeyboardPart.main
        let original = parameter.value
        let untouched = engine.parameter(descriptor.index, part: other)
        let target = abs(original - descriptor.maxValue) > 1e-6 ? descriptor.maxValue : descriptor.minValue

        apply(target, to: parameter)
        await partQueueDrained()

        let received = engine.parameter(descriptor.index, part: owner)
        check(abs(received - target) < 0.001 * max(1, abs(target)), "\(label): sent \(target), engine has \(received)")
        check(parameter.value == target, "\(label): the control shows \(parameter.value), not \(target)")
        if !descriptor.isShared {
            let leaked = engine.parameter(descriptor.index, part: other)
            check(leaked == untouched, "\(label): leaked into \(other.title)")
        }

        apply(original, to: parameter)
        await partQueueDrained()
    }

    /// Sets a control the way the app does. The tempo has no knob: it is the band's, set through
    /// `setTempo`, and a knob-style change would be put back by the band at the next re-read.
    private func apply(_ value: Float, to parameter: ParameterState) {
        if parameter.descriptor.id == "tempo" {
            setTempo(value)
        } else {
            setValue(value, for: parameter)
        }
    }
}
