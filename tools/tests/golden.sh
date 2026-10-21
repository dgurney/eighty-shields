#!/usr/bin/env bash
# Golden-master check: replays scripted sessions over two saved games in
# deterministic mode and prints game-state hashes, and a hash of the game the
# game saves itself at the end of each session's AI turn. Identical builds give
# identical output; a change in game behaviour (e.g. after a recompiler fix, or
# when a recompiled function is replaced by hand-written code) changes it.
# The state hashes cover guest memory (including rendered DIB sections), so
# they are only comparable between runs on the same machine and library
# versions, and of the same release (Steam and GOG lay out memory
# differently). A saved game is the game's state without most of that, so a
# function that allocates or lays out memory differently while the game
# behaves the same changes the state hashes but not the save. It is not free of
# memory noise either: some records carry memory the game never initialised
# (docs/re/saves.md, "What varies"), and the releases' saves differ there.
#
#   tools/tests/golden.sh [build dir [save dir]] > hashes.txt
#   diff baseline.txt hashes.txt
#
# With a save dir, the saves are kept there as <session>.SAV, for
# tools/tests/savediff.py to show where they differ from a baseline's.
#
# The sessions:
# - benchmark: saves/benchmark_civ3complete.SAV, a late game (Steam). The
#   player ends the turn, the AI moves, and the player answers the advisors'
#   10 questions at the start of the next turn, after which the game
#   autosaves.
# - doomstacked: saves/doomstacked_gog.SAV (GOG, and Steam loads it too), a
#   late game with the AI winning a war with large stacks, whose AI turn runs
#   far more combat and AI code. The game autosaves when it ends.
#
# With STACK_AUDIT_DIR set, each session of a stack audit build writes its log
# there as <session>.tsv (tools/tests/stack-audit.sh).
# With COVERAGE_DIR set, each session of a coverage build writes its counts
# there as <session>.tsv (tools/tests/coverage.sh).
#
# Needs CIV3_DIR (the Civ3 Complete install the build was made from). Nothing in the install is
# modified: the save and all of the game's writes live in a temporary overlay.
# The sessions run at the same time, each in its own overlay.
set -euo pipefail

build=${1:-build}
saves=${2:-}
: "${CIV3_DIR:?set CIV3_DIR to the Civilization III Complete install}"
repo=$(cd "$(dirname "$0")/../.." && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

sha256() {
	if command -v sha256sum >/dev/null; then sha256sum "$1"; else shasum -a 256 "$1"; fi | cut -d' ' -f1
}

# Plays `script` over `save` as the session `name`, with `hashes` state
# hashes expected, in $work/<name>.
play() {
	local name=$1 save=$2 script=$3 dir=$work/$1
	# The overlay's own conquests.ini keeps the install's preferences out of the
	# run, and its "Latest Save" opens the Load dialog in a folder that holds only
	# this save, so the install's saves don't affect the hashes either.
	mkdir -p "$dir/overlay/Conquests/Saves/Golden"
	cp "$repo/$save" "$dir/overlay/Conquests/Saves/Golden/golden.SAV"
	printf '[Conquests]\r\nLatest Save=C:\\Civ3\\Conquests\\Saves\\Golden\\golden\r\n' \
		>"$dir/overlay/Conquests/conquests.ini"
	if ! env SDL_VIDEO_DRIVER=offscreen SDL_AUDIO_DRIVER=dummy CIV3R_DETERMINISTIC=1 \
		CIV3R_OVERLAY="$dir/overlay" CIV3R_SCRIPT="$script" CIV3_DIR="$CIV3_DIR" \
		${STACK_AUDIT_DIR:+"CIV3R_STACK_AUDIT=$STACK_AUDIT_DIR/$name.tsv"} \
		${COVERAGE_DIR:+"CIV3R_COVERAGE=$COVERAGE_DIR/$name.tsv"} \
		"$build/Civ3Remaster" >"$dir/log" 2>&1; then
		echo "the game failed" >"$dir/error"
	fi
}

# Prints the hashes of the session `name` that play() ran: its state hashes,
# of which there must be `hashes`, then its autosave's, of which there must
# be one. A session that went otherwise prints what it has and fails.
failed=0
report() {
	local name=$1 hashes=$2 dir=$work/$1 found autosaves
	if [[ -e $dir/error ]]; then
		tail -20 "$dir/log" >&2
		echo "golden.sh: $name: $(cat "$dir/error")" >&2
		failed=1
		return
	fi
	found=$(grep -o 'state hash [0-9a-f]*' "$dir/log" || true)
	[[ -n $found ]] && sed "s/^/$name: /" <<<"$found"
	if [[ $(grep -c . <<<"$found") -ne $hashes ]]; then
		tail -20 "$dir/log" >&2
		echo "golden.sh: $name: expected $hashes state hashes" >&2
		failed=1
		return
	fi
	shopt -s nullglob
	autosaves=("$dir"/overlay/Conquests/Saves/Auto/*.SAV)
	shopt -u nullglob
	if [[ ${#autosaves[@]} -ne 1 ]]; then
		echo "golden.sh: $name: expected one autosave, found ${#autosaves[@]}" >&2
		failed=1
		return
	fi
	echo "$name: save $(sha256 "${autosaves[0]}") ${autosaves[0]##*/}"
	if [[ -n $saves ]]; then
		mkdir -p "$saves"
		cp "${autosaves[0]}" "$saves/$name.SAV"
	fi
}

# Main menu -> Load Game -> OK (on the preselected save) -> dismiss the
# summary, then end the turn and sample the state while the AI moves. The
# timed steps are the session's first version, whose hashes stay comparable;
# the steps after them wait for the game instead of guessing delays. The
# benchmark's autosave comes after the advisors' questions (Return answers each
# with its default). Coordinates are for the 1024x768 headless screen.
benchmark="2000 click 287 425;2500 click 287 425;4500 click 622 557"
benchmark+=";9000 hash;9000 click 726 232;11000 key shift+RETURN"
benchmark+=";12000 hash;20000 hash;30000 hash"
for _ in {1..10}; do benchmark+=";key RETURN;wait idle"; done
benchmark+=";hash;quit"
doomstacked="wait idle;click 287 425;wait idle;click 287 425;wait idle;click 622 557;wait idle"
doomstacked+=";click 726 232;wait idle;hash;key shift+RETURN;wait idle;hash;quit"

play benchmark saves/benchmark_civ3complete.SAV "$benchmark" &
play doomstacked saves/doomstacked_gog.SAV "$doomstacked" &
wait
report benchmark 5
report doomstacked 2
exit $failed
