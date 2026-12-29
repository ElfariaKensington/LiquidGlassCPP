// swift-tools-version: 5.9
import PackageDescription

let package = Package(
    name: "LiquidGlassCPP",
    platforms: [.macOS(.v13), .iOS("27.0")],
    products: [.library(name: "LiquidGlassMetal", targets: ["LiquidGlassMetal"])],
    targets: [
        .target(
            name: "LiquidGlassMetal", path: "src",
            sources: ["renderer_metal.mm", "platform_ios.mm", "ios_native.mm"],
            resources: [.copy("shaders.metal")],
            publicHeadersPath: ".",
            linkerSettings: [
                .linkedFramework("AppKit", .when(platforms: [.macOS])),
                .linkedFramework("UIKit", .when(platforms: [.iOS])),
                .linkedFramework("Symbols", .when(platforms: [.iOS])),
                .linkedFramework("Foundation"), .linkedFramework("CoreGraphics"),
                .linkedFramework("Metal"), .linkedFramework("QuartzCore"),
                .linkedFramework("CoreText"), .linkedFramework("ImageIO"), .linkedFramework("UniformTypeIdentifiers")
            ])
    ],
    cxxLanguageStandard: .cxx20
)
