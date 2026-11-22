// swift-tools-version: 6.0
//
// Hammerklavier — physical-modelling piano.
//
// The targets:
//  * PianoEngine       — the portable C++20 synthesis engine (engine/), exposed
//                        to Swift through the plain-C header engine/include/hk_engine.h.
//  * ChordTheory       — chord naming, pure Swift (app/Sources/ChordTheory).
//  * Notation          — a MIDI file's notes as a score, pure Swift (app/Sources/Notation).
//  * Fretboard         — tunings, fingerings for a line and grips for a chord on a guitar or
//                        bass, pure Swift (app/Sources/Fretboard).
//  * Accordion        — the treble buttons of a button accordion (C-system, B-system, diatonic)
//                        and the Mac keys that play them, pure Swift (app/Sources/Accordion).
//  * Voicing          — a piano's per-key voicing: curves over the 88 keys, edits that blend into
//                        the neighbours, pure Swift (app/Sources/Voicing).
//  * Arranger          — music as tracks of notes in beats: the assistant's note text, chord
//                        symbols, MusicXML reading, changes (key, rhythm, hands, comping) and MIDI
//                        writing, pure Swift (app/Sources/Arranger).
//  * AssistantKit      — the assistant's connection to models through OpenRouter, Foundation only
//                        (app/Sources/AssistantKit).
//  * DreamKit          — what the two apps share: the engine wrapper, the audio host, the Dream
//                        player, the theme and the controls (app/Sources/DreamKit).
//  * Hammerklavier     — the SwiftUI macOS front end (app/Sources/Hammerklavier).
//  * Horizon           — the world-music listening app built on Dream (app/Sources/Horizon).
//
// The same engine sources are also built by CMake (engine tests, offline
// renderer, benchmark). Keep both build descriptions in sync when adding
// source directories.
import PackageDescription

let package = Package(
    name: "Hammerklavier",
    platforms: [.macOS(.v14)],
    products: [
        .executable(name: "Hammerklavier", targets: ["Hammerklavier"]),
        .executable(name: "Horizon", targets: ["Horizon"]),
    ],
    targets: [
        .target(
            name: "PianoEngine",
            path: "engine",
            exclude: ["tests", "tools", "CMakeLists.txt"],
            sources: ["src"],
            publicHeadersPath: "include",
            cxxSettings: [
                .headerSearchPath("src"),
                .unsafeFlags(["-O3", "-fno-math-errno", "-ffp-contract=fast"], .when(configuration: .release)),
            ]
        ),
        // Music theory with no dependencies, so its tests build in seconds.
        .target(
            name: "ChordTheory",
            path: "app/Sources/ChordTheory"
        ),
        // A MIDI file's notes as a score, laid out for drawing, with no dependencies but chord naming.
        .target(
            name: "Notation",
            dependencies: ["ChordTheory"],
            path: "app/Sources/Notation"
        ),
        .testTarget(
            name: "NotationTests",
            dependencies: ["Notation"],
            path: "app/Tests/NotationTests"
        ),
        // Where a guitarist plays a line or grips a chord, with no dependencies but chord naming.
        .target(
            name: "Fretboard",
            dependencies: ["ChordTheory"],
            path: "app/Sources/Fretboard"
        ),
        .testTarget(
            name: "FretboardTests",
            dependencies: ["Fretboard"],
            path: "app/Tests/FretboardTests"
        ),
        // A button accordion's treble side and the Mac keys under it, with no dependencies.
        .target(
            name: "Accordion",
            path: "app/Sources/Accordion"
        ),
        .testTarget(
            name: "AccordionTests",
            dependencies: ["Accordion"],
            path: "app/Tests/AccordionTests"
        ),
        // A piano's per-key voicing: curves over the keys and edits that blend in, with no dependencies.
        .target(
            name: "Voicing",
            path: "app/Sources/Voicing"
        ),
        .testTarget(
            name: "VoicingTests",
            dependencies: ["Voicing"],
            path: "app/Tests/VoicingTests"
        ),
        // Takes the assistant arranges, with no dependencies but chord naming.
        .target(
            name: "Arranger",
            dependencies: ["ChordTheory"],
            path: "app/Sources/Arranger"
        ),
        .testTarget(
            name: "ArrangerTests",
            dependencies: ["Arranger"],
            path: "app/Tests/ArrangerTests"
        ),
        // The assistant's model client, with no app dependencies, so its tests build in seconds.
        .target(
            name: "AssistantKit",
            path: "app/Sources/AssistantKit"
        ),
        .testTarget(
            name: "AssistantKitTests",
            dependencies: ["AssistantKit"],
            path: "app/Tests/AssistantKitTests"
        ),
        // What Hammerklavier and Horizon share: the engine wrapper, the audio host, the Dream player,
        // the theme and the controls. `package` access, so only this package's apps see it.
        .target(
            name: "DreamKit",
            dependencies: ["PianoEngine", "ChordTheory"],
            path: "app/Sources/DreamKit"
        ),
        .testTarget(
            name: "HammerklavierTests",
            dependencies: ["Hammerklavier"],
            path: "app/Tests/HammerklavierTests"
        ),
        // Every control of Horizon, through the calls its views make, heard in rendered audio.
        .testTarget(
            name: "HorizonTests",
            dependencies: ["Horizon", "DreamKit", "PianoEngine"],
            path: "app/Tests/HorizonTests"
        ),
        .testTarget(
            name: "ChordTheoryTests",
            dependencies: ["ChordTheory"],
            path: "app/Tests/ChordTheoryTests"
        ),
        .executableTarget(
            name: "Hammerklavier",
            dependencies: ["PianoEngine", "ChordTheory", "Notation", "Arranger", "AssistantKit", "Fretboard", "Accordion", "Voicing", "DreamKit"],
            path: "app/Sources/Hammerklavier",
            resources: [.copy("Resources/Demos"), .copy("Resources/Fonts")]
        ),
        // Horizon, the world-music listening app: the Dream player on its own (docs/world-dream-app.md).
        .executableTarget(
            name: "Horizon",
            dependencies: ["PianoEngine", "DreamKit"],
            path: "app/Sources/Horizon"
        ),
    ],
    cxxLanguageStandard: .cxx20
)
