#!/bin/zsh
# Screenshots of every section of Horizon, the world-music listening app, without touching a
# running copy of it.
#
# Each shot starts its own muted debug instance in the background (see HorizonLaunchOptions.swift)
# playing a dream, and the app draws its own window (or its open sheet, or the menu bar player)
# into a PNG at Retina size, so no screen-recording permission is needed and no other window is
# ever captured. The debug build's own settings (the "Horizon" defaults domain) are cleared before
# each shot, so one shot's choices do not leak into the next, and put back after.
#
#   scripts/horizon_screenshots.sh [OUT_DIR]      default build/screenshots/horizon; replaces the PNGs there
#   SHOTS="listen:relax:Yaman" scripts/horizon_screenshots.sh   only these, keeping the others
#
# A shot is section:session:mood[:scale]. Sections: listen (the main window), flow (it with the
# Flow view), timeline (it with the Flow timeline), choose and scale (those screens), menubar (the menu bar player).
set -euo pipefail
cd "${0:A:h}/.."
out="${1:-build/screenshots/horizon}"
mkdir -p "$out"
swift build --product Horizon 2>&1 | tail -1
app=.build/debug/Horizon
scratch=$(mktemp -d)
defaults export Horizon "$scratch/defaults.plist" 2>/dev/null || true
restore() {
  if [[ -s $scratch/defaults.plist ]]; then defaults import Horizon "$scratch/defaults.plist"; else defaults delete Horizon >/dev/null 2>&1 || true; fi
  rm -rf -- "${scratch:?}"
}
trap restore EXIT

default_shots=(
  # The main window in each session, with the session's first mood.
  "listen:focus:Drift" "listen:yoga:Keherwa Morning" "listen:relax:Yaman" "listen:meditate:Meditation" "listen:sleep:Sleep"
  # The main window in each tradition.
  "listen:meditate:Bhairav" "listen:relax:Hamsadhwani" "listen:focus:Rast" "listen:focus:Slendro"
  "listen:focus:Hirajoshi" "listen:relax:Highland"
  # The Flow view: a raga, a maqam with drums, a gamelan.
  "flow:relax:Yaman" "flow:yoga:Hijaz" "flow:relax:Pelog"
  # The Flow timeline: a raga, a maqam with drums, a gamelan.
  "timeline:relax:Yaman" "timeline:yoga:Hijaz" "timeline:relax:Pelog"
  # Choose, open on each tradition.
  "choose:focus:Drift" "choose:relax:Yaman" "choose:relax:Hamsadhwani" "choose:focus:Rast" "choose:focus:Slendro"
  "choose:focus:Hirajoshi" "choose:relax:Highland"
  # Scale: quarter tones, a raga, five-note scales, a gamelan tuning, and a chosen scale.
  "scale:focus:Rast" "scale:meditate:Sikah" "scale:relax:Yaman" "scale:sleep:Malkauns" "scale:focus:Slendro"
  "scale:relax:Pelog" "scale:focus:Drift:Blues"
  # The menu bar player.
  "menubar:relax:Yaman"
)
shots=("${(@s:;:)${SHOTS:-${(j:;:)default_shots}}}")

# A full run replaces the old pictures.
if [[ -z ${SHOTS:-} ]]; then rm -f -- "$out"/*.png(N); fi

for shot in $shots; do
  parts=("${(@s.:.)shot}")
  section=${parts[1]}; session=${parts[2]}; mood=${parts[3]}; scale=${parts[4]:-}
  name="${section}_${session}_${${mood// /-}:l}${scale:+_${scale:l}}"
  file="$out/$name.png"
  rm -f -- "$file"
  env=(HK_BACKGROUND=1 HK_FLOAT=1 HK_MUTE=1 HK_DREAM=1 HK_SESSION="$session" HK_MOOD="$mood"
       HK_SNAPSHOT="$PWD/$file" HK_SNAPSHOT_AFTER=16)
  [[ -n $scale ]] && env+=(HK_SCALE="$scale")
  case $section in
    flow) env+=(HK_FLOW=1) ;;
    timeline) env+=(HK_FLOW=timeline) ;;
    choose) env+=(HK_SHEET=choose HK_SNAPSHOT_AFTER=6) ;;
    scale) env+=(HK_SHEET=scale HK_SNAPSHOT_AFTER=12) ;;
    menubar) env+=(HK_SHEET=menubar) ;;
  esac
  defaults delete Horizon >/dev/null 2>&1 || true
  env $env "$app" >/dev/null 2>&1 &
  pid=$!
  for _ in {1..60}; do
    sleep 0.5
    [[ -s $file ]] && break
  done
  sleep 0.3  # let the file finish writing
  kill $pid 2>/dev/null; wait $pid 2>/dev/null || true
  if [[ -s $file ]]; then echo "$file"; else echo "no picture for $shot" >&2; fi
done
