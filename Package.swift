// swift-tools-version: 6.0
//
// Hammerklavier — physical-modelling piano.
//
// Two targets:
//  * PianoEngine       — the portable C++20 synthesis engine (engine/), exposed
//                        to Swift through the plain-C header engine/include/hk_engine.h.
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
        .executableTarget(
            name: "Hammerklavier",
            dependencies: ["PianoEngine"],
            path: "app/Sources/Hammerklavier"
        ),
    ],
    cxxLanguageStandard: .cxx20
)
