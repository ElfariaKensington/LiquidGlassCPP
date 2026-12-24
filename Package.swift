// swift-tools-version: 5.9
import PackageDescription

let package = Package(
    name: "LiquidGlassCPP",
    platforms: [.macOS(.v13)],
    products: [.library(name: "LiquidGlassMetal", targets: ["LiquidGlassMetal"])],
    targets: [
        .target(
            name: "LiquidGlassMetal", path: "src",
            sources: ["renderer_metal.mm"],
            resources: [.copy("shaders.metal")],
            publicHeadersPath: ".",
            linkerSettings: [
                .linkedFramework("AppKit"), .linkedFramework("Metal"), .linkedFramework("QuartzCore"),
                .linkedFramework("CoreText"), .linkedFramework("ImageIO"), .linkedFramework("UniformTypeIdentifiers")
            ])
    ],
    cxxLanguageStandard: .cxx20
)
