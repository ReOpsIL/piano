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
//  * Arranger          — music as tracks of notes in beats: the assistant's note text, chord
//                        symbols, MusicXML reading, changes (key, rhythm, hands, comping) and MIDI
//                        writing, pure Swift (app/Sources/Arranger).
//  * AssistantKit      — the assistant's connection to models through OpenRouter, Foundation only
//                        (app/Sources/AssistantKit).
//  * Hammerklavier     — the SwiftUI macOS front end (app/Sources/Hammerklavier).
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
        .testTarget(
            name: "HammerklavierTests",
            dependencies: ["Hammerklavier"],
            path: "app/Tests/HammerklavierTests"
        ),
        .testTarget(
            name: "ChordTheoryTests",
            dependencies: ["ChordTheory"],
            path: "app/Tests/ChordTheoryTests"
        ),
        .executableTarget(
            name: "Hammerklavier",
            dependencies: ["PianoEngine", "ChordTheory", "Notation", "Arranger", "AssistantKit", "Fretboard"],
            path: "app/Sources/Hammerklavier",
            resources: [.copy("Resources/Demos"), .copy("Resources/Fonts")]
        ),
    ],
    cxxLanguageStandard: .cxx20
)
