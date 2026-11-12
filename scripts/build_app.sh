#!/usr/bin/env bash
#
# Builds Hammerklavier (or Horizon) in release mode and assembles a double-clickable,
# signed macOS app bundle at build/Hammerklavier.app (or build/Horizon.app).
#
# Usage: scripts/build_app.sh
#   PRODUCT=Horizon               the world-music listening app instead (default: Hammerklavier)
#   CONFIG=debug                  a debug build, whose HK_ switches work (default: release)
#   PACKAGE_DIR=/path/to/package  build a different SwiftPM package (default: repo root)
#   OUTPUT_DIR=/path/to/dir       where to put the .app (default: <repo>/build)
#   VERSION=1.2.0                 version shown in Finder and About (default: 1.0.0)
#   BUILD_NUMBER=42               build number (default: the number of commits)
#   ARCHS="arm64 x86_64"          architectures to build (default: this Mac's, e.g. arm64)
#   SIGN_IDENTITY="Developer ID Application: Name (TEAMID)"
#                                 sign for distribution, with the hardened runtime and a secure
#                                 timestamp, as notarization requires (default: "-", ad hoc)
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
PACKAGE_DIR="${PACKAGE_DIR:-$REPO_ROOT}"
OUTPUT_DIR="${OUTPUT_DIR:-$REPO_ROOT/build}"
PRODUCT="${PRODUCT:-Hammerklavier}"
case "$PRODUCT" in
    Hammerklavier) BUNDLE_ID="com.hammerklavier.app" ;;
    Horizon) BUNDLE_ID="com.hammerklavier.horizon" ;;
    *) echo "unknown product: $PRODUCT" >&2; exit 2 ;;
esac
CONFIG="${CONFIG:-release}"
VERSION="${VERSION:-1.0.0}"
BUILD_NUMBER="${BUILD_NUMBER:-$(git -C "$REPO_ROOT" rev-list --count HEAD 2>/dev/null || echo 1)}"
ARCHS="${ARCHS:-$(uname -m)}"
SIGN_IDENTITY="${SIGN_IDENTITY:--}"

ARCH_FLAGS=()
for arch in $ARCHS; do ARCH_FLAGS+=(--arch "$arch"); done

echo "==> Building $PRODUCT $VERSION ($BUILD_NUMBER) for $ARCHS ($CONFIG)"
swift build --package-path "$PACKAGE_DIR" -c "$CONFIG" --product "$PRODUCT" "${ARCH_FLAGS[@]}"
BIN_DIR="$(swift build --package-path "$PACKAGE_DIR" -c "$CONFIG" "${ARCH_FLAGS[@]}" --show-bin-path)"

APP="$OUTPUT_DIR/$PRODUCT.app"
echo "==> Assembling $APP"
rm -rf "$APP"
mkdir -p "$APP/Contents/MacOS" "$APP/Contents/Resources"
cp "$BIN_DIR/$PRODUCT" "$APP/Contents/MacOS/$PRODUCT"

# The linker leaves a debug map in the symbol table: the path of every source and object file on
# this Mac, and every function name. Keep the symbols beside the app (for reading crash reports),
# never inside it, and strip the shipped binary.
echo "==> Stripping (symbols kept in $PRODUCT.app.dSYM)"
rm -rf "$OUTPUT_DIR/$PRODUCT.app.dSYM"
dsymutil "$APP/Contents/MacOS/$PRODUCT" -o "$OUTPUT_DIR/$PRODUCT.app.dSYM"
strip "$APP/Contents/MacOS/$PRODUCT"
# Stripping breaks the linker's signature, and macOS kills an unsigned binary on Apple silicon:
# sign it again before running it below for the icon (the whole bundle is signed at the end).
codesign --force --sign - --timestamp=none "$APP/Contents/MacOS/$PRODUCT"

# SwiftPM resource bundles (the demos). DemoPlayer looks for them in Contents/Resources.
shopt -s nullglob
for bundle in "$BIN_DIR"/*.bundle; do
    cp -R "$bundle" "$APP/Contents/Resources/"
done
shopt -u nullglob

# The icon is drawn in code (AppIcon.swift); the app writes it out so Finder sees it too.
echo "==> Making the icon"
ICON_WORK="$(mktemp -d)"
trap 'rm -rf "$ICON_WORK"' EXIT
"$APP/Contents/MacOS/$PRODUCT" --write-icon "$ICON_WORK/icon.png"
ICONSET="$ICON_WORK/$PRODUCT.iconset"
mkdir -p "$ICONSET"
for size in 16 32 128 256 512; do
    sips -z "$size" "$size" "$ICON_WORK/icon.png" --out "$ICONSET/icon_${size}x${size}.png" >/dev/null
    double=$((size * 2))
    sips -z "$double" "$double" "$ICON_WORK/icon.png" --out "$ICONSET/icon_${size}x${size}@2x.png" >/dev/null
done
iconutil -c icns "$ICONSET" -o "$APP/Contents/Resources/$PRODUCT.icns"

cat > "$APP/Contents/Info.plist" <<PLIST
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
    <key>CFBundleDevelopmentRegion</key>
    <string>en</string>
    <key>CFBundleExecutable</key>
    <string>$PRODUCT</string>
    <key>CFBundleIdentifier</key>
    <string>$BUNDLE_ID</string>
    <key>CFBundleInfoDictionaryVersion</key>
    <string>6.0</string>
    <key>CFBundleName</key>
    <string>$PRODUCT</string>
    <key>CFBundleDisplayName</key>
    <string>$PRODUCT</string>
    <key>CFBundleIconFile</key>
    <string>$PRODUCT</string>
    <key>CFBundlePackageType</key>
    <string>APPL</string>
    <key>CFBundleShortVersionString</key>
    <string>$VERSION</string>
    <key>CFBundleVersion</key>
    <string>$BUILD_NUMBER</string>
    <key>LSMinimumSystemVersion</key>
    <string>14.0</string>
    <key>LSApplicationCategoryType</key>
    <string>public.app-category.music</string>
    <key>NSHighResolutionCapable</key>
    <true/>
    <key>NSPrincipalClass</key>
    <string>NSApplication</string>
    <key>NSHumanReadableCopyright</key>
    <string>Copyright © 2026 Dov Caspi. MIT License.</string>
</dict>
</plist>
PLIST

# The bundle holds one executable and no nested code, so it is signed as a whole (no --deep).
if [[ "$SIGN_IDENTITY" == "-" ]]; then
    echo "==> Signing (ad hoc)"
    codesign --force --sign - --timestamp=none "$APP"
else
    echo "==> Signing as $SIGN_IDENTITY (hardened runtime)"
    codesign --force --sign "$SIGN_IDENTITY" --options runtime --timestamp "$APP"
fi
codesign --verify --strict --verbose=1 "$APP"

echo "$APP"
