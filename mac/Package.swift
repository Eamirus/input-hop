// swift-tools-version:5.9
import PackageDescription

let package = Package(
    name: "InputHop",
    platforms: [.macOS(.v13)],
    targets: [
        .target(name: "InputHopCore"),
        .executableTarget(name: "InputHop", dependencies: ["InputHopCore"]),
        // Tests as a plain program: XCTest needs the full Xcode, this needs only the Command Line Tools.
        .executableTarget(name: "InputHopChecks", dependencies: ["InputHopCore"]),
    ]
)
