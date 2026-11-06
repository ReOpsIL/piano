#!/bin/bash
# Checks that every control does its job, without anyone turning a knob.
#
#   1. Engine: each parameter on each instrument, at its low, middle and high values or every
#      option, on Main and on Coupled. The value must read back and the sound must change.
#   2. App: each control through the same calls a knob makes, on Main and on Coupled. The value must
#      reach the engine, on the right part, and no other.
#
# Takes about three minutes. Exits non-zero if anything fails. WARN means a control works but part
# of its range does nothing in the test phrase, for example Polyphony above the notes it plays.
# Reports go in build/. Run this after adding or rewiring parameters.
set -u
cd "$(dirname "$0")/.."

echo "== Building"
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release >/dev/null
cmake --build build -j8 --target hk_param_audit | tail -1
swift build 2>&1 | grep -E 'error:|Compiling Hammerklavier|Build complete' | tail -1

status=0

echo; echo "== Engine: Main"
./build/engine/hk_param_audit --report build/control_audit_main.csv 2>/dev/null || status=1

echo; echo "== Engine: Coupled part"
./build/engine/hk_param_audit --part coupled --report build/control_audit_coupled.csv 2>/dev/null || status=1

echo; echo "== App: controls reach the engine"
scratch=$(mktemp -d)
HK_SUPPORT_DIR="$scratch" HK_BACKGROUND=1 HK_AUDIT=build/control_audit_app.txt .build/debug/Hammerklavier >/dev/null 2>&1 &
app=$!
for _ in $(seq 1 180); do
    kill -0 "$app" 2>/dev/null || break
    sleep 1
done
if kill -0 "$app" 2>/dev/null; then
    kill "$app" 2>/dev/null
    echo "FAIL  the app audit did not finish"
    status=1
else
    wait "$app" || status=1
    cat build/control_audit_app.txt 2>/dev/null || { echo "FAIL  no report"; status=1; }
fi
rm -rf "$scratch"

echo
[ "$status" -eq 0 ] && echo "All controls pass." || echo "Some controls FAILED: see above."
exit "$status"
