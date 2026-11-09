#!/usr/bin/env bash
#
# Builds everything (C++ engine, tools and tests with CMake; SwiftUI app with SwiftPM),
# assembles build/Hammerklavier.app and launches it in the foreground.
#
# Usage: scripts/run.sh [options]
#   --test        also run the engine test suite (hk_tests) before launching
#   --debug       build the C++ tools/tests in Debug instead of Release (the app is always release)
#   --clean       remove previous build outputs first (CMake build dir and SwiftPM .build)
#   --no-launch   build only, do not start the app
#   --console     run the app binary attached to this terminal (shows its log output)
#
# OPENROUTER_API_KEY, if exported, is passed on to the app for the assistant.
#   -h, --help    show this help
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="$REPO_ROOT/build"
APP="$BUILD_DIR/Hammerklavier.app"
BUNDLE_ID="com.hammerklavier.app"

RUN_TESTS=0
CONFIG="Release"
CLEAN=0
LAUNCH=1
CONSOLE=0

usage() { sed -n '3,12p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//'; }

for arg in "$@"; do
    case "$arg" in
        --test) RUN_TESTS=1 ;;
        --debug) CONFIG="Debug" ;;
        --clean) CLEAN=1 ;;
        --no-launch) LAUNCH=0 ;;
        --console) CONSOLE=1 ;;
        -h|--help) usage; exit 0 ;;
        *) echo "unknown option: $arg" >&2; usage; exit 2 ;;
    esac
done

step() { printf '\n\033[1;33m==> %s\033[0m\n' "$*"; }
fail() { printf '\033[1;31merror:\033[0m %s\n' "$*" >&2; exit 1; }

# --- Prerequisites --------------------------------------------------------------------------
command -v cmake >/dev/null || fail "cmake not found (brew install cmake)"
command -v swift >/dev/null || fail "swift not found (install Xcode or the Command Line Tools)"
JOBS="$(sysctl -n hw.ncpu 2>/dev/null || echo 8)"

cd "$REPO_ROOT"

if [[ $CLEAN -eq 1 ]]; then
    step "Cleaning previous builds"
    rm -rf "$BUILD_DIR" "$REPO_ROOT/.build"
fi

# --- C++ engine, tools and tests (CMake) ------------------------------------------------------
step "Configuring C++ engine ($CONFIG)"
cmake -S "$REPO_ROOT" -B "$BUILD_DIR" -DCMAKE_BUILD_TYPE="$CONFIG" >/dev/null

step "Building C++ engine, hk_render, hk_bench, hk_tests"
cmake --build "$BUILD_DIR" -j "$JOBS"

if [[ $RUN_TESTS -eq 1 ]]; then
    step "Running engine tests"
    "$BUILD_DIR/engine/hk_tests"
fi

# --- SwiftUI app (SwiftPM) + app bundle --------------------------------------------------------
step "Building the macOS app"
"$REPO_ROOT/scripts/build_app.sh"

[[ $LAUNCH -eq 1 ]] || { step "Done (not launched): $APP"; exit 0; }

# --- Launch ----------------------------------------------------------------------------------
# Quit a running copy first so the freshly built one is what comes up.
if pgrep -x Hammerklavier >/dev/null; then
    step "Quitting the running Hammerklavier"
    osascript -e "tell application id \"$BUNDLE_ID\" to quit" >/dev/null 2>&1 || true
    for _ in $(seq 1 50); do pgrep -x Hammerklavier >/dev/null || break; sleep 0.1; done
    pkill -x Hammerklavier 2>/dev/null || true
fi

if [[ $CONSOLE -eq 1 ]]; then
    step "Running Hammerklavier in this terminal (Ctrl-C to quit)"
    exec "$APP/Contents/MacOS/Hammerklavier"
fi

step "Launching Hammerklavier"
# An app started with `open` does not see this shell's variables: pass on the assistant's key.
OPEN_ENV=()
if [[ -n "${OPENROUTER_API_KEY:-}" ]]; then OPEN_ENV=(--env "OPENROUTER_API_KEY=$OPENROUTER_API_KEY"); fi
open ${OPEN_ENV[@]+"${OPEN_ENV[@]}"} "$APP"
# Bring it to the front (open usually does; this also covers an already-registered instance).
osascript -e "tell application id \"$BUNDLE_ID\" to activate" >/dev/null 2>&1 || true
echo "Running: $APP"
