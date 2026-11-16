#!/bin/zsh
# Screenshots of every page, one patch per instrument, without touching a running copy of the app.
#
# Each shot starts its own muted debug instance in the background (see DebugLaunchOptions.swift),
# with a scratch settings folder, and the app draws its own window into a PNG (HK_SNAPSHOT) at
# Retina size, so no screen-recording permission is needed and no other window is ever captured.
# The debug build's own settings (the "Hammerklavier" defaults domain, not the installed app's)
# are cleared before each shot, so one shot's switches do not leak into the next, and put back after.
#
#   scripts/screenshots.sh [OUT_DIR]          default build/screenshots; replaces the PNGs there
#   SHOTS="Tine Stage:ep:sound,arp" scripts/screenshots.sh   only these, keeping the others
set -euo pipefail
cd "${0:A:h}/.."
out="${1:-build/screenshots}"
mkdir -p "$out"
swift build 2>&1 | tail -1
app=.build/debug/Hammerklavier
scratch=$(mktemp -d)
defaults export Hammerklavier "$scratch/defaults.plist" 2>/dev/null || true
restore() {
  if [[ -s $scratch/defaults.plist ]]; then defaults import Hammerklavier "$scratch/defaults.plist"; fi
  rm -rf -- "${scratch:?}"
}
trap restore EXIT

# A public-domain piece for the score: Bach's Prelude in C, as notated.
python3 -P tools/analysis/make_demo.py "$scratch/Prelude in C.mid" --written >/dev/null

# preset : name : pages. Besides the parameter pages: "library" and "stage" open those, "lesson"
# plays the band with a comping lesson, "chords" shows a chord of the chart on the keys, "dream"
# plays a dream, "score" plays the Prelude with its score, and "largescore" in large print.
# "acc-c3" shows a button accordion in place of the keys (HK_KEYPAD: c3, c5, b3,
# b5, gc), "-light" on the Ivory theme and "-pull" with the melodeon's bellows pulled.
default_shots=(
  "Concert Grand:piano:sound,body,arp,effects,ambience,band,keyboard,library,stage,score,largescore"
  "Tine Stage:ep:sound"
  "Jazz Percussion:organ:sound,arp"
  "Warm Pad:synth:sound,mod"
  "Stardust:particles:sound"
  "Vibraphone:modal:sound"
  "Spanish Cedar:guitar:sound"
  "Upright Walking:bass:sound"
  "Big Room Kit:drums:sound,keyboard"
  "Concert Grand:band:lesson,chords,dream"
  "French Musette:accordion:acc-c3,acc-c5-light,acc-b3,acc-b5,acc-gc,acc-gc-pull-light"
)
shots=("${(@s:;:)${SHOTS:-${(j:;:)default_shots}}}")

# A full run replaces the old pictures.
if [[ -z ${SHOTS:-} ]]; then rm -f -- "$out"/*.png; fi

for shot in $shots; do
  preset=${shot%%:*}; rest=${shot#*:}; name=${rest%%:*}; pages=${rest#*:}
  for page in ${(s:,:)pages}; do
    file="$out/${name}_${page}.png"
    rm -f -- "$file"
    env=(HK_BACKGROUND=1 HK_FLOAT=1 HK_MUTE=1 HK_SUPPORT_DIR="$scratch/support" HK_PRESET="$preset"
         HK_SNAPSHOT="$PWD/$file" HK_SNAPSHOT_AFTER=4)
    case $page in
      library) env+=(HK_OPEN_LIBRARY=1) ;;
      stage) env+=(HK_STAGE=1) ;;
      lesson) env+=(HK_PAGE=band HK_BAND=1 HK_COMP=rootless HK_SNAPSHOT_AFTER=11) ;;
      chords) env+=(HK_PAGE=band HK_CHORD=4) ;;
      dream) env+=(HK_DREAM=1 HK_SNAPSHOT_AFTER=10) ;;
      score) env+=(HK_PAGE=keyboard HK_TAKE="$scratch/Prelude in C.mid" HK_PLAYTAKE=1 HK_SNAPSHOT_AFTER=9) ;;
      largescore) env+=(HK_PAGE=keyboard HK_TAKE="$scratch/Prelude in C.mid" HK_PLAYTAKE=1 HK_SNAPSHOT_AFTER=9
                        HK_SCORE_SCALE=3 HK_SCORE_CONTRAST=1 HK_WINDOW=1440x1000) ;;
      acc-*) spec=${page#acc-}
             env+=(HK_KEYPAD=${spec%%-*})
             if [[ $spec == *-light* ]]; then env+=(HK_THEME=ivory); fi
             if [[ $spec == *-pull* ]]; then env+=(HK_BELLOWS=pull); fi ;;
      *) env+=(HK_PAGE=$page) ;;
    esac
    defaults delete Hammerklavier >/dev/null 2>&1 || true
    env $env "$app" >/dev/null 2>&1 &
    pid=$!
    for _ in {1..60}; do
      sleep 0.5
      [[ -s $file ]] && break
    done
    sleep 0.3  # let the file finish writing
    kill $pid 2>/dev/null; wait $pid 2>/dev/null || true
    if [[ -s $file ]]; then echo "$file"; else echo "no picture for $name $page" >&2; fi
  done
done
