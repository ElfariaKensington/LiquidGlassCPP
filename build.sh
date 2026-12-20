#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"

ARCH="$(uname -m)"
MAKE_BUNDLE=0
OUT_DIR="build"

while [[ $# -gt 0 ]]; do
    case "$1" in
        --arch)
            ARCH="$2"
            shift 2
            ;;
        --out)
            OUT_DIR="$2"
            shift 2
            ;;
        --bundle)
            MAKE_BUNDLE=1
            shift
            ;;
        *)
            echo "Unknown option: $1" >&2
            echo "Usage: $0 [--arch arm64|x86_64|universal] [--out <dir>] [--bundle]" >&2
            exit 1
            ;;
    esac
done

COMMON_FLAGS=(-std=c++20 -O2 -Wall -Wextra -Wno-unused-parameter -mmacosx-version-min=14.0)
FRAMEWORKS=(-framework Cocoa -framework Metal -framework QuartzCore -framework CoreText -framework CoreGraphics -framework UniformTypeIdentifiers -framework ImageIO -framework UserNotifications -framework LocalAuthentication -framework LocalAuthenticationEmbeddedUI -framework OpenDirectory)

build_single_arch() {
    local target_arch="$1"
    local dir="$2"
    mkdir -p "$dir"

    clang++ "${COMMON_FLAGS[@]}" -arch "$target_arch" -fobjc-arc -c src/renderer_metal.mm -o "$dir/renderer_metal.o"
    clang++ "${COMMON_FLAGS[@]}" -arch "$target_arch" -fobjc-arc -c src/platform_macos.mm -o "$dir/platform_macos.o"
    ar rcs "$dir/libLiquidGlass.a" "$dir/renderer_metal.o" "$dir/platform_macos.o"
    rm -f "$dir/renderer_metal.o" "$dir/platform_macos.o"

    clang++ "${COMMON_FLAGS[@]}" -arch "$target_arch" -fobjc-arc \
        demo/main.cpp demo/demo_core.cpp demo/demo_gallery.cpp demo/demo_labs.cpp \
        "$dir/libLiquidGlass.a" "${FRAMEWORKS[@]}" \
        -o "$dir/LiquidGlassDemo"

    cp src/shaders.metal "$dir/shaders.metal"
}

mkdir -p "$OUT_DIR"

if [[ "$ARCH" == "universal" ]]; then
    build_single_arch arm64  "$OUT_DIR/arm64"
    build_single_arch x86_64 "$OUT_DIR/x86_64"
    lipo -create "$OUT_DIR/arm64/libLiquidGlass.a"  "$OUT_DIR/x86_64/libLiquidGlass.a"  -output "$OUT_DIR/libLiquidGlass.a"
    lipo -create "$OUT_DIR/arm64/LiquidGlassDemo"   "$OUT_DIR/x86_64/LiquidGlassDemo"   -output "$OUT_DIR/LiquidGlassDemo"
    cp src/shaders.metal "$OUT_DIR/shaders.metal"
    rm -rf "$OUT_DIR/arm64" "$OUT_DIR/x86_64"
elif [[ "$ARCH" == "arm64" || "$ARCH" == "x86_64" ]]; then
    build_single_arch "$ARCH" "$OUT_DIR"
else
    echo "Unsupported architecture: $ARCH (expected arm64, x86_64, or universal)" >&2
    exit 1
fi

if [[ "$MAKE_BUNDLE" -eq 1 ]]; then
    APP_DIR="$OUT_DIR/LiquidGlassDemo.app"
    rm -rf "$APP_DIR"
    mkdir -p "$APP_DIR/Contents/MacOS" "$APP_DIR/Contents/Resources"
    cp "$OUT_DIR/LiquidGlassDemo" "$APP_DIR/Contents/MacOS/LiquidGlassDemo"
    cp src/shaders.metal "$APP_DIR/Contents/Resources/shaders.metal"
    cat > "$APP_DIR/Contents/Info.plist" <<'PLIST'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
    <key>CFBundleDevelopmentRegion</key>
    <string>en</string>
    <key>CFBundleExecutable</key>
    <string>LiquidGlassDemo</string>
    <key>CFBundleIdentifier</key>
    <string>com.liquidglasscpp.demo</string>
    <key>CFBundleInfoDictionaryVersion</key>
    <string>6.0</string>
    <key>CFBundleName</key>
    <string>LiquidGlassDemo</string>
    <key>CFBundlePackageType</key>
    <string>APPL</string>
    <key>CFBundleShortVersionString</key>
    <string>1.0.0</string>
    <key>CFBundleVersion</key>
    <string>1</string>
    <key>LSMinimumSystemVersion</key>
    <string>14.0</string>
    <key>NSHighResolutionCapable</key>
    <true/>
</dict>
</plist>
PLIST
    codesign --force --deep --sign - "$APP_DIR"
fi

echo "Built $OUT_DIR/libLiquidGlass.a and $OUT_DIR/LiquidGlassDemo ($ARCH) successfully!"
