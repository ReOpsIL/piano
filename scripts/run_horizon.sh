#!/usr/bin/env bash
#
# Builds Horizon, the world-music listening app (docs/world-dream-app.md), as an app bundle at
# build/Horizon.app (with its icon) and opens it. It plays in its window and from the sun icon in
# the menu bar.
#
# Usage: scripts/run_horizon.sh [options]
#   --debug       build the debug configuration (the engine runs much slower; release is the default)
#   --clean       remove the SwiftPM build first
#   --no-launch   build only, do not start the app
#   --console     run attached to this terminal and show its log (Ctrl-C quits)
#   -h, --help    show this help
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
CONFIG="release"
CLEAN=0
LAUNCH=1
CONSOLE=0

usage() { sed -n '3,12p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//'; }

for arg in "$@"; do
    case "$arg" in
        --debug) CONFIG="debug" ;;
        --clean) CLEAN=1 ;;
        --no-launch) LAUNCH=0 ;;
        --console) CONSOLE=1 ;;
        -h|--help) usage; exit 0 ;;
        *) echo "unknown option: $arg" >&2; usage; exit 2 ;;
    esac
done

step() { printf '\n\033[1;33m==> %s\033[0m\n' "$*"; }
fail() { printf '\033[1;31merror:\033[0m %s\n' "$*" >&2; exit 1; }

command -v swift >/dev/null || fail "swift not found (install Xcode or the Command Line Tools)"
cd "$REPO_ROOT"

if [[ $CLEAN -eq 1 ]]; then
    step "Cleaning the SwiftPM build"
    rm -rf "$REPO_ROOT/.build"
fi

step "Building Horizon.app ($CONFIG)"
APP="$(PRODUCT=Horizon CONFIG="$CONFIG" "$REPO_ROOT/scripts/build_app.sh" | tail -1)"
[[ -d "$APP" ]] || fail "no app bundle at $APP"

[[ $LAUNCH -eq 1 ]] || { step "Done (not launched): $APP"; exit 0; }

# Quit a running copy first so the freshly built one is what comes up.
if pgrep -x Horizon >/dev/null; then
    step "Quitting the running Horizon"
    osascript -e 'tell application id "com.hammerklavier.horizon" to quit' >/dev/null 2>&1 || pkill -x Horizon || true
    for _ in $(seq 1 50); do pgrep -x Horizon >/dev/null || break; sleep 0.1; done
fi

if [[ $CONSOLE -eq 1 ]]; then
    step "Running Horizon (Ctrl-C quits)"
    exec "$APP/Contents/MacOS/Horizon"
fi

step "Opening $APP"
open "$APP"
