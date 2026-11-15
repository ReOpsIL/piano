#!/bin/bash
# Checks that every control does something a listener can hear, not merely something.
#
# audit_controls.sh proves each control reaches the engine (an exact null means it does not). This
# judges what it does by ear, with a listener model: level, spectrum, envelope, width, spectrogram,
# pitch and modulation, each against a threshold of "just audible". On each instrument's reference
# sound, each control is swept over nine points of its range (every option of a choice), and is
# flagged as
#   dead          nothing changes at all
#   inaudible     the samples change, but nobody would hear it
#   subtle        the most it ever does is barely audible
#   dead-zone     half or more of its travel sounds the same
#   same-options  two of its options sound the same
# With --presets N it also tries each control at its ends on N factory sounds per instrument, and
# lists the ones that do nothing in most of them (masked) for no reason a prerequisite explains.
#
# Writes build/audibility.{json,csv,txt,html} and, for flagged controls, the two renders each
# verdict is about in build/audibility_wav/, to check by ear. The sweep takes about ten minutes;
# --presets 4 adds about as much again. Exits non-zero if a control is dead or inaudible.
#
#   scripts/audit_audibility.sh [--presets N|all] [--filter text] [--open]
set -u
cd "$(dirname "$0")/.."

presets=0
filter=""
open_page=0
while [ $# -gt 0 ]; do
    case "$1" in
        --presets) presets="$2"; shift 2 ;;
        --filter) filter="$2"; shift 2 ;;
        --open) open_page=1; shift ;;
        -h|--help) sed -n '2,23p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
        *) echo "unknown option: $1" >&2; exit 2 ;;
    esac
done

echo "== Building"
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release >/dev/null
cmake --build build -j8 --target hk_audibility | tail -1

rm -rf build/audibility_wav
mkdir -p build/audibility_wav
args=(--json build/audibility.json --csv build/audibility.csv --wav build/audibility_wav)
[ "$presets" != "0" ] && args+=(--presets "$presets")
[ -n "$filter" ] && args+=(--filter "$filter")

echo; echo "== Listening"
./build/engine/hk_audibility "${args[@]}" | tee build/audibility.txt
status=${PIPESTATUS[0]}

echo; echo "== Report"
python3 -P tools/analysis/audibility_report.py build/audibility.json --out build/audibility.html
[ "$open_page" -eq 1 ] && open build/audibility.html
exit "$status"
