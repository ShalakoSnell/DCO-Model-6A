// swift-tools-version:5.9
import PackageDescription

let package = Package(
    name: "DCOModel6A",
    platforms: [.macOS(.v13)],
    products: [
        .executable(name: "DCOModel6A", targets: ["DCOModel6A"]),
        .executable(name: "measure-rig", targets: ["MeasureRig"]),
    ],
    targets: [
        // The C++ sound engine (same code that will run on the Raspberry Pi), exposed through a C header.
        .target(
            name: "SynthCore",
            path: "Sources/SynthCore",
            publicHeadersPath: "include"
        ),
        // The Mac test app: SwiftUI panel + keyboard, CoreAudio output, CoreMIDI input.
        .executableTarget(
            name: "DCOModel6A",
            dependencies: ["SynthCore"],
            path: "Sources/DCOModel6A",
            linkerSettings: [
                .linkedFramework("AVFoundation"),
                .linkedFramework("CoreMIDI"),
                .linkedFramework("AudioToolbox"),
            ]
        ),
        // Measurement rig: drives a real Juno-106 over MIDI SysEx and records it.
        .executableTarget(
            name: "MeasureRig",
            path: "Sources/MeasureRig",
            linkerSettings: [
                .linkedFramework("AVFoundation"),
                .linkedFramework("CoreMIDI"),
                .linkedFramework("CoreAudio"),
            ]
        ),
    ],
    cxxLanguageStandard: .cxx17
)
