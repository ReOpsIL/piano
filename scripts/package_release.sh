#!/usr/bin/env bash
#
# Packages Hammerklavier (or Horizon, the world-music listening app) for download (itch.io or
# anywhere else): builds the app, then wraps it in a disk image with an Applications shortcut,
# and optionally an installer package. With a Developer ID it also notarizes, so players can open
# it with a double-click; without one, the disk image carries instructions for opening an app
# from an unidentified developer.
#
# Usage: scripts/package_release.sh [options] [VERSION]
#   VERSION                 e.g. 1.0.0 (default: 1.0.0)
#   --product NAME          Hammerklavier or Horizon (default: $PRODUCT, else Hammerklavier);
#                           scripts/package_horizon.sh is the same with Horizon
#   --universal             build for Apple silicon and Intel (default: this Mac's architecture)
#   --pkg                   also make an installer package that puts the app in /Applications
#   --push USER/GAME        upload the disk image to itch.io with butler, on the "mac" channel
#   --skip-build            package the existing build/PRODUCT.app as it is
#
# Signing and notarization (optional, needs a paid Apple Developer account):
#   SIGN_IDENTITY="Developer ID Application: Name (TEAMID)"
#   INSTALLER_IDENTITY="Developer ID Installer: Name (TEAMID)"     (for --pkg)
#   NOTARY_PROFILE=hammerklavier    a keychain profile made once with
#       xcrun notarytool store-credentials hammerklavier --apple-id you@example.com --team-id TEAMID
#
# Output: build/release/PRODUCT-VERSION-macOS.dmg (and .pkg)
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
PRODUCT="${PRODUCT:-Hammerklavier}"
VERSION="1.0.0"
ARCHS="$(uname -m)"
MAKE_PKG=0
PUSH_TARGET=""
SKIP_BUILD=0

while [[ $# -gt 0 ]]; do
    case "$1" in
        --product) PRODUCT="${2:?--product needs Hammerklavier or Horizon}"; shift ;;
        --universal) ARCHS="arm64 x86_64" ;;
        --pkg) MAKE_PKG=1 ;;
        --push) PUSH_TARGET="${2:?--push needs USER/GAME}"; shift ;;
        --skip-build) SKIP_BUILD=1 ;;
        -h|--help) sed -n '2,24p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
        -*) echo "Unknown option: $1" >&2; exit 2 ;;
        *) VERSION="$1" ;;
    esac
    shift
done

case "$PRODUCT" in
    Hammerklavier)
        USING="Playing: plug in a MIDI keyboard, or use the computer keyboard."
        ;;
    Horizon)
        USING="Listening: choose a session (Focus, Yoga, Relax, Meditate or Sleep) and press Play.
Horizon also lives in the menu bar, so the music carries on with its window closed."
        ;;
    *) echo "Unknown product: $PRODUCT (Hammerklavier or Horizon)" >&2; exit 2 ;;
esac

SIGN_IDENTITY="${SIGN_IDENTITY:--}"
INSTALLER_IDENTITY="${INSTALLER_IDENTITY:-}"
NOTARY_PROFILE="${NOTARY_PROFILE:-}"
if [[ -n "$NOTARY_PROFILE" && "$SIGN_IDENTITY" == "-" ]]; then
    echo "NOTARY_PROFILE needs SIGN_IDENTITY: Apple notarizes only Developer ID signed apps." >&2
    exit 2
fi
if [[ -n "$PUSH_TARGET" ]] && ! command -v butler >/dev/null; then
    echo "--push needs butler: https://itch.io/docs/butler/ (then run 'butler login' once)." >&2
    exit 2
fi

APP="$REPO_ROOT/build/$PRODUCT.app"
RELEASE_DIR="$REPO_ROOT/build/release"
BASENAME="$PRODUCT-$VERSION-macOS"
DMG="$RELEASE_DIR/$BASENAME.dmg"
PKG="$RELEASE_DIR/$BASENAME.pkg"
mkdir -p "$RELEASE_DIR"

# --- The app ----------------------------------------------------------------------------------
if [[ "$SKIP_BUILD" == 0 ]]; then
    PRODUCT="$PRODUCT" VERSION="$VERSION" ARCHS="$ARCHS" SIGN_IDENTITY="$SIGN_IDENTITY" \
        "$REPO_ROOT/scripts/build_app.sh"
fi
[[ -d "$APP" ]] || { echo "No app at $APP: run without --skip-build." >&2; exit 1; }
BUNDLE_ID="$(defaults read "$APP/Contents/Info.plist" CFBundleIdentifier)"
echo "==> Packaging $(defaults read "$APP/Contents/Info.plist" CFBundleShortVersionString)" \
     "for $(lipo -archs "$APP/Contents/MacOS/$PRODUCT")"

notarize() {
    local file="$1"
    echo "==> Notarizing $(basename "$file") (usually a few minutes)"
    xcrun notarytool submit "$file" --keychain-profile "$NOTARY_PROFILE" --wait
    xcrun stapler staple "$file"
}

# --- Disk image -------------------------------------------------------------------------------
STAGE="$(mktemp -d)"
trap 'rm -rf "$STAGE"' EXIT
VOLUME="$STAGE/$PRODUCT"
mkdir -p "$VOLUME"
ditto "$APP" "$VOLUME/$PRODUCT.app"
ln -s /Applications "$VOLUME/Applications"
cp "$REPO_ROOT/LICENSE" "$VOLUME/License.txt"

if [[ -z "$NOTARY_PROFILE" ]]; then
    cat > "$VOLUME/Read Me First.txt" <<TEXT
Installing $PRODUCT
${PRODUCT//?/=}===========

1. Drag $PRODUCT into the Applications folder.
2. Open Applications and double-click $PRODUCT.

The first time, macOS says it cannot check $PRODUCT for malicious software, because the
app is not registered with Apple. To open it anyway:

   macOS 15 (Sequoia) and later:
     Click Done. Open System Settings > Privacy & Security, scroll down to the message about
     $PRODUCT, click "Open Anyway", and confirm with your password.

   macOS 14 (Sonoma):
     Control-click (or right-click) $PRODUCT in Applications, choose Open, then Open.

You only need to do this once. $PRODUCT needs macOS 14 or later.

$USING
Sound goes to your Mac's current output; choose a different one in System Settings > Sound.
TEXT
else
    cat > "$VOLUME/Read Me First.txt" <<TEXT
Installing $PRODUCT
${PRODUCT//?/=}===========

Drag $PRODUCT into the Applications folder, then double-click it there.
$PRODUCT needs macOS 14 or later.

$USING
TEXT
fi

echo "==> Making $DMG"
rm -f "$DMG"
hdiutil create -volname "$PRODUCT $VERSION" -srcfolder "$VOLUME" -fs HFS+ \
    -format ULFO -ov "$DMG" >/dev/null
if [[ "$SIGN_IDENTITY" != "-" ]]; then
    codesign --force --sign "$SIGN_IDENTITY" --timestamp "$DMG"
fi
[[ -n "$NOTARY_PROFILE" ]] && notarize "$DMG"
hdiutil verify "$DMG" >/dev/null 2>&1

# --- Installer package (optional) -------------------------------------------------------------
if [[ "$MAKE_PKG" == 1 ]]; then
    echo "==> Making $PKG"
    PKG_ROOT="$STAGE/pkgroot"
    mkdir -p "$PKG_ROOT"
    ditto "$APP" "$PKG_ROOT/$PRODUCT.app"
    # Not relocatable: always install into /Applications, even if a copy exists elsewhere.
    pkgbuild --analyze --root "$PKG_ROOT" "$STAGE/components.plist" >/dev/null
    plutil -replace 0.BundleIsRelocatable -bool NO "$STAGE/components.plist"
    pkgbuild --root "$PKG_ROOT" --component-plist "$STAGE/components.plist" \
        --identifier "$BUNDLE_ID.pkg" --version "$VERSION" \
        --install-location /Applications "$STAGE/component.pkg" >/dev/null
    SIGN_ARGS=()
    [[ -n "$INSTALLER_IDENTITY" ]] && SIGN_ARGS=(--sign "$INSTALLER_IDENTITY" --timestamp)
    rm -f "$PKG"
    productbuild --package "$STAGE/component.pkg" ${SIGN_ARGS[@]+"${SIGN_ARGS[@]}"} "$PKG" >/dev/null
    [[ -n "$NOTARY_PROFILE" && -n "$INSTALLER_IDENTITY" ]] && notarize "$PKG"
fi

# --- Upload (optional) ------------------------------------------------------------------------
if [[ -n "$PUSH_TARGET" ]]; then
    echo "==> Pushing to itch.io: $PUSH_TARGET:mac"
    butler push "$DMG" "$PUSH_TARGET:mac" --userversion "$VERSION"
fi

echo
echo "Done:"
OUTPUTS=("$DMG")
[[ "$MAKE_PKG" == 1 ]] && OUTPUTS+=("$PKG")
for output in "${OUTPUTS[@]}"; do
    echo "  $(du -h "$output" | cut -f1)  $output"
done
if [[ -z "$NOTARY_PROFILE" ]]; then
    echo
    echo "Not notarized: players see a Gatekeeper warning the first time (the disk image's"
    echo "'Read Me First.txt' explains how to open it). Say so on the itch.io page too."
fi
