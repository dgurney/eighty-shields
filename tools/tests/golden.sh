#!/usr/bin/env bash
# Golden-master check: replays a scripted session over the benchmark save in
# deterministic mode and prints game-state hashes. Identical builds give
# identical hashes; a change in game behaviour (e.g. after a recompiler fix,
# or when a recompiled function is replaced by hand-written code) changes
# them. Hashes cover guest memory (including rendered DIB sections), so they
# are only comparable between runs on the same machine and library versions,
# and of the same release (Steam and GOG lay out memory differently).
#
#   tools/tests/golden.sh [build dir] > hashes.txt
#   diff baseline.txt hashes.txt
#
# Needs CIV3_DIR (the Civ3 Complete install the build was made from). Nothing in the install is
# modified: the save and all of the game's writes live in a temporary overlay.
set -euo pipefail

build=${1:-build}
: "${CIV3_DIR:?set CIV3_DIR to the Civilization III Complete install}"
repo=$(cd "$(dirname "$0")/../.." && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

# The overlay's own conquests.ini keeps the install's preferences out of the
# run, and its "Latest Save" opens the Load dialog in a folder that holds only
# this save, so the install's saves don't affect the hashes either.
mkdir -p "$work/overlay/Conquests/Saves/Golden"
cp "$repo/benchmark_civ3complete.SAV" "$work/overlay/Conquests/Saves/Golden/golden.SAV"
printf '[Conquests]\r\nLatest Save=C:\\Civ3\\Conquests\\Saves\\Golden\\golden\r\n' \
	>"$work/overlay/Conquests/conquests.ini"

# Main menu -> Load Game -> OK (on the preselected save) -> dismiss the
# summary, then end the turn and sample the state while the AI moves.
# Coordinates are for the 1024x768 headless screen.
script="2000 click 287 425;2500 click 287 425;4500 click 622 557"
script+=";9000 hash;9000 click 726 232;11000 key shift+RETURN"
script+=";12000 hash;20000 hash;30000 hash;30500 quit"

if ! SDL_VIDEO_DRIVER=offscreen SDL_AUDIO_DRIVER=dummy CIV3R_DETERMINISTIC=1 \
	CIV3R_OVERLAY="$work/overlay" CIV3R_SCRIPT="$script" CIV3_DIR="$CIV3_DIR" \
	"$build/Civ3Remaster" >"$work/log" 2>&1; then
	tail -20 "$work/log" >&2
	echo "golden.sh: the game failed" >&2
	exit 1
fi
hashes=$(grep -o 'state hash [0-9a-f]*' "$work/log" || true)
if [[ $(wc -l <<<"$hashes") -ne 4 ]]; then
	tail -20 "$work/log" >&2
	echo "golden.sh: expected 4 state hashes" >&2
	exit 1
fi
echo "$hashes"
