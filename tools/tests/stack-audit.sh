#!/usr/bin/env bash
# Runs the sessions of the stack audit (docs/ARCHITECTURE.md, "Testing aids";
# docs/re/stack.md) on a build configured with -DCIV3_STACK_AUDIT=ON (and,
# for the original's reads alone, -DCIV3_OVERRIDES=OFF, which the heap audit
# needs), and keeps each session's log as <out>/<session>.tsv, and its heap
# audit's (docs/re/heap.md) as <out>/heap/<session>.tsv:
#
# - golden.sh's sessions;
# - menus: a new game played for a few turns and retired, through the
#   setup, game and end-of-game screens (tools/tests/menus.txt);
# - load-<save>: each save of saves/ loaded and saved again.
#
# The saved games each session makes are kept as <out>/saves/<session>.SAV,
# and golden.sh's hashes as <out>/golden.txt, for comparing the runs with
# the audits' poison options (CIV3R_STACK_AUDIT_POISON, docs/re/stack.md;
# CIV3R_HEAP_AUDIT_POISON, docs/re/heap.md) against those without.
#   tools/tests/stack-audit.sh <build> <out>
#
# Needs CIV3_DIR, as golden.sh. `python -m recomp audit` reads the logs.
# Bash reads a script as it runs it: as one command, this one is read
# whole first, so that editing it during a run does not change the run.
{
set -euo pipefail

build=${1:?usage: $0 <build> <out>}
out=${2:?usage: $0 <build> <out>}
: "${CIV3_DIR:?set CIV3_DIR to the Civilization III Complete install}"
repo=$(cd "$(dirname "$0")/../.." && pwd)
source "$repo/tools/tests/slots.sh"
if ! grep -q '^CIV3_STACK_AUDIT:BOOL=ON' "$build/CMakeCache.txt"; then
	echo "stack-audit.sh: $build is not a stack audit build (-DCIV3_STACK_AUDIT=ON)" >&2
	exit 2
fi
mkdir -p "$out"
out=$(cd "$out" && pwd)
rm -rf "$out"/*.tsv "$out/heap" "$out/saves"
mkdir -p "$out/saves" "$out/heap"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

# Plays `script` as the session `name`, from an overlay whose "Latest Save"
# is `save` (if any), as golden.sh does. The session must save one game, but
# for the autosaves, which is kept.
failed=0
play() {
	local name=$1 save=$2 script=$3 dir=$work/$1
	mkdir -p "$dir/overlay/Conquests/Saves/Audit"
	[[ -n $save ]] && cp "$repo/$save" "$dir/overlay/Conquests/Saves/Audit/audit.SAV"
	printf '[Conquests]\r\nLatest Save=C:\\Civ3\\Conquests\\Saves\\Audit\\audit\r\n' \
		>"$dir/overlay/Conquests/conquests.ini"
	if ! in_slot env SDL_VIDEO_DRIVER=offscreen SDL_AUDIO_DRIVER=dummy CIV3R_DETERMINISTIC=1 \
		CIV3R_OVERLAY="$dir/overlay" CIV3R_SCRIPT="$script" CIV3_DIR="$CIV3_DIR" \
		CIV3R_STACK_AUDIT="$out/$name.tsv" CIV3R_HEAP_AUDIT="$out/heap/$name.tsv" "$build/Civ3Remaster" \
		>"$dir/log" 2>&1; then
		tail -20 "$dir/log" >&2
		echo "stack-audit.sh: $name: the game failed" >&2
		return 1
	fi
	if [[ ! -s $out/$name.tsv ]]; then
		echo "stack-audit.sh: $name: no log" >&2
		return 1
	fi
	local found
	mapfile -t found < <(find "$dir/overlay/Conquests/Saves" -path '*/Saves/Auto' -prune -o -iname '*.sav' \
		! -name audit.SAV -print)
	if ((${#found[@]} != 1)); then
		echo "stack-audit.sh: $name: expected one saved game, found ${#found[@]}" >&2
		return 1
	fi
	cp "${found[0]}" "$out/saves/$name.SAV"
	echo "$name: $(grep -c . "$out/$name.tsv") lines"
}

load="wait idle;click 287 425;wait idle;click 287 425;wait idle;click 622 557;wait idle"
load+=";click 726 232;wait idle;key ctrl+s;wait idle;key RETURN;wait idle;quit"

pids=()
CIV3_DIR=$CIV3_DIR STACK_AUDIT_DIR=$out HEAP_AUDIT_DIR=$out/heap "$repo/tools/tests/golden.sh" "$build" "$out/saves" >"$out/golden.txt" &
pids+=($!)
play menus "" "@$repo/tools/tests/menus.txt" &
pids+=($!)
for save in "$repo"/saves/*.[Ss][Aa][Vv]; do
	name=${save##*/}
	play "load-${name%.*}" "saves/$name" "$load" &
	pids+=($!)
done
for pid in "${pids[@]}"; do
	wait "$pid" || failed=1
done
sed 's/^/golden: /' "$out/golden.txt"
exit $failed
exit
}
