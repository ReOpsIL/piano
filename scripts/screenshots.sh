#!/bin/zsh
# Screenshots of every page, one patch per instrument, without touching a running copy of the app.
#
# Each shot starts its own muted debug instance in the background (see DebugLaunchOptions.swift),
# with a scratch settings folder, captures its window by process id and quits it.
#
#   scripts/screenshots.sh [OUT_DIR]          default build/screenshots
#   SHOTS="Tine Stage:ep:sound,arp" scripts/screenshots.sh   only these
set -euo pipefail
cd "${0:A:h}/.."
out="${1:-build/screenshots}"
mkdir -p "$out"
swift build 2>&1 | tail -1
app=.build/debug/Hammerklavier
scratch=$(mktemp -d)
trap 'rm -rf -- "${scratch:?}"' EXIT

# The window of one process, by id: another copy of the app may be open.
cat > "$scratch/window.swift" <<'EOF'
import CoreGraphics
let pid = Int(CommandLine.arguments[1])!
let list = CGWindowListCopyWindowInfo([.optionOnScreenOnly], kCGNullWindowID) as? [[String: Any]] ?? []
// HK_FLOAT puts the window on a floating layer, so any layer will do; the largest is the window.
let mine = list.filter { ($0["kCGWindowOwnerPID"] as? Int) == pid }
let area = { (w: [String: Any]) -> Double in
    let b = w["kCGWindowBounds"] as? [String: Double] ?? [:]
    return (b["Width"] ?? 0) * (b["Height"] ?? 0)
}
for w in mine.sorted(by: { area($0) > area($1) }) where area(w) > 10_000 {
    print(w["kCGWindowNumber"]!); break
}
EOF
swiftc -O -o "$scratch/window" "$scratch/window.swift" 2>/dev/null

# preset : name : pages ("library" and "stage" open those instead of a page)
default_shots=(
  "Concert Grand:piano:macros,sound,body,arp,effects,ambience,band,keyboard,library,stage"
  "Tine Stage:ep:sound"
  "Jazz Percussion:organ:sound,arp"
  "Warm Pad:synth:sound,mod"
  "Stardust:particles:sound"
  "Vibraphone:modal:sound"
  "Spanish Cedar:guitar:sound"
  "Upright Walking:bass:sound"
  "Big Room Kit:drums:sound,keyboard"
)
shots=("${(@s:;:)${SHOTS:-${(j:;:)default_shots}}}")

for shot in $shots; do
  preset=${shot%%:*}; rest=${shot#*:}; name=${rest%%:*}; pages=${rest#*:}
  for page in ${(s:,:)pages}; do
    env=(HK_BACKGROUND=1 HK_FLOAT=1 HK_MUTE=1 HK_SUPPORT_DIR="$scratch/support" HK_PRESET="$preset")
    case $page in
      library) env+=(HK_OPEN_LIBRARY=1) ;;
      stage) env+=(HK_STAGE=1) ;;
      *) env+=(HK_PAGE=$page) ;;
    esac
    env $env "$app" >/dev/null 2>&1 &
    pid=$!
    id=""
    for _ in {1..20}; do
      sleep 0.5
      id=$("$scratch/window" $pid)
      [[ -n $id ]] && break
    done
    sleep 2.5  # the preset loads and the page settles once audio runs
    if [[ -n $id ]]; then
      screencapture -x -o -l "$id" "$out/${name}_${page}.png"
      echo "$out/${name}_${page}.png"
    else
      echo "no window for $name $page" >&2
    fi
    kill $pid 2>/dev/null; wait $pid 2>/dev/null || true
  done
done
