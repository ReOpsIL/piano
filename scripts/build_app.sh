#!/usr/bin/env bash
#
# Builds Hammerklavier in release mode and assembles a double-clickable,
# ad-hoc-signed macOS app bundle at build/Hammerklavier.app.
#
# Usage: scripts/build_app.sh
#   PACKAGE_DIR=/path/to/package  build a different SwiftPM package (default: repo root)
#   OUTPUT_DIR=/path/to/dir       where to put the .app (default: <repo>/build)
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
PACKAGE_DIR="${PACKAGE_DIR:-$REPO_ROOT}"
OUTPUT_DIR="${OUTPUT_DIR:-$REPO_ROOT/build}"
PRODUCT="Hammerklavier"
BUNDLE_ID="com.hammerklavier.app"
VERSION="1.0.0"

echo "==> Building $PRODUCT (release)"
swift build --package-path "$PACKAGE_DIR" -c release --product "$PRODUCT"
BIN_DIR="$(swift build --package-path "$PACKAGE_DIR" -c release --show-bin-path)"

APP="$OUTPUT_DIR/$PRODUCT.app"
echo "==> Assembling $APP"
rm -rf "$APP"
mkdir -p "$APP/Contents/MacOS" "$APP/Contents/Resources"
cp "$BIN_DIR/$PRODUCT" "$APP/Contents/MacOS/$PRODUCT"

# Copy SwiftPM resource bundles, if any target ever gains resources.
shopt -s nullglob
for bundle in "$BIN_DIR"/*.bundle; do
    cp -R "$bundle" "$APP/Contents/Resources/"
done
shopt -u nullglob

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
    <key>CFBundlePackageType</key>
    <string>APPL</string>
    <key>CFBundleShortVersionString</key>
    <string>$VERSION</string>
    <key>CFBundleVersion</key>
    <string>1</string>
    <key>LSMinimumSystemVersion</key>
    <string>14.0</string>
    <key>LSApplicationCategoryType</key>
    <string>public.app-category.music</string>
    <key>NSHighResolutionCapable</key>
    <true/>
    <key>NSPrincipalClass</key>
    <string>NSApplication</string>
</dict>
</plist>
PLIST

echo "==> Signing (ad hoc)"
codesign --force --deep --sign - --timestamp=none "$APP"
codesign --verify --strict "$APP"

echo "$APP"
