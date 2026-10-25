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
# The saved games each session makes are kept as <out>/saves/<session>.SAV
# (golden.sh's sessions' autosaves as golden.sh names them), and golden.sh's
# hashes as <out>/golden.txt, for comparing the runs with the audits' poison
# options (CIV3R_STACK_AUDIT_POISON, docs/re/stack.md;
# CIV3R_HEAP_AUDIT_POISON, docs/re/heap.md) against those without.
#   tools/tests/stack-audit.sh <build> <out>
#
# Needs CIV3_DIR, as golden.sh. `python -m recomp audit` reads the logs.
#
# Each session's logs, saves and hashes are kept in
# ~/.cache/civ3-remaster/audit (in $XDG_CACHE_HOME if set), by a hash of
# what they depend on (tools/tests/golden_key.py --sessions): the
# executable without its debug information, the install, the poison
# options and GOLDEN_UNSET, the system libraries and the CPU, this script,
# and the session's own definition and the files it names: for golden.sh's
# sessions, the line golden.sh --list prints, with golden.sh (which sets up
# their overlays and plays them, so that a change to it plays them all
# again), savediff.py and the saves they play; for menus, menus.txt; for
# load-<save>, the save. A session whose key is there takes the kept logs
# instead of playing, so that a session or a save added plays only that
# one, and a new hand-written function none, the audit build having no
# overrides: only `python -m recomp audit --kept` has to run
# (docs/re/stack.md).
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
rm -rf "$out"/*.tsv "$out/heap" "$out/saves" "$out/golden.txt"
mkdir -p "$out/saves" "$out/heap"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

load="wait idle;click 287 425;wait idle;click 287 425;wait idle;click 622 557;wait idle"
load+=";click 726 232;wait idle;key ctrl+s;wait idle;key RETURN;wait idle;quit"

# The sessions, a line each as golden.sh --list prints them: golden.sh's,
# then menus and load-<save>, which this script plays. Their keys come in
# the same order.
"$repo/tools/tests/golden.sh" --list >"$work/sessions"
golden=$(cut -f1 "$work/sessions" | tr '\n' ' ')
printf 'menus\ttools/tests/menus.txt\tscript=@tools/tests/menus.txt\n' >>"$work/sessions"
for save in "$repo"/saves/*.[Ss][Aa][Vv]; do
	name=${save##*/}
	printf 'load-%s\tsaves/%s\tsave=saves/%s\tscript=%s\n' "${name%.*}" "$name" "$name" "$load" >>"$work/sessions"
done
python3 "$repo/tools/tests/golden_key.py" --sessions "$build" "$CIV3_DIR" \
	"stack-audit stack-poison=${CIV3R_STACK_AUDIT_POISON:-} heap-poison=${CIV3R_HEAP_AUDIT_POISON:-} golden-unset=${GOLDEN_UNSET:-}" \
	"$work/sessions" "$repo/tools/tests/stack-audit.sh" >"$work/keys"
names=() keys=() files=()
while read -r name key; do
	names+=("$name") keys+=("$key")
done <"$work/keys"
# The files each session depends on: a load-<save>'s save.
mapfile -t files < <(cut -f2 "$work/sessions")

# The run's list of the keys it uses, written before it takes any: the
# eviction below keeps the entries of the last runs' lists, so that those
# of a run going on beside it stay while it copies them.
logs=${XDG_CACHE_HOME:-$HOME/.cache}/civ3-remaster/audit
mkdir -p "$logs/runs"
run=$(printf '%s\n' "${keys[@]}" | python3 -c 'import hashlib, sys; print(hashlib.sha256(sys.stdin.buffer.read()).hexdigest())')
tmp=$(mktemp "$logs/runs/.tmp.XXXXXX")
printf '%s\n' "${keys[@]}" >"$tmp"
mv "$tmp" "$logs/runs/$run"

# Plays `script` as the session `name` into $work/<name>/result, from an
# overlay whose "Latest Save" is `save` (if any), as golden.sh does. The
# session must save one game, but for the autosaves, which is kept.
play() {
	local name=$1 save=$2 script=$3 dir=$work/$1
	mkdir -p "$dir/overlay/Conquests/Saves/Audit" "$dir/result/heap" "$dir/result/saves"
	[[ -n $save ]] && cp "$repo/$save" "$dir/overlay/Conquests/Saves/Audit/audit.SAV"
	printf '[Conquests]\r\nLatest Save=C:\\Civ3\\Conquests\\Saves\\Audit\\audit\r\n' \
		>"$dir/overlay/Conquests/conquests.ini"
	if ! in_slot env SDL_VIDEO_DRIVER=offscreen SDL_AUDIO_DRIVER=dummy CIV3R_DETERMINISTIC=1 \
		CIV3R_OVERLAY="$dir/overlay" CIV3R_SCRIPT="$script" CIV3_DIR="$CIV3_DIR" \
		CIV3R_STACK_AUDIT="$dir/result/$name.tsv" CIV3R_HEAP_AUDIT="$dir/result/heap/$name.tsv" \
		"$build/Civ3Remaster" >"$dir/log" 2>&1; then
		tail -20 "$dir/log" >&2
		echo "stack-audit.sh: $name: the game failed" >&2
		return 1
	fi
	local found
	mapfile -t found < <(find "$dir/overlay/Conquests/Saves" -path '*/Saves/Auto' -prune -o -iname '*.sav' \
		! -name audit.SAV -print)
	if ((${#found[@]} != 1)); then
		echo "stack-audit.sh: $name: expected one saved game, found ${#found[@]}" >&2
		return 1
	fi
	cp "${found[0]}" "$dir/result/saves/$name.SAV"
	: >"$dir/result/golden.txt"
}

# Plays golden.sh's session `name` into $work/<name>/result, its hashes as
# golden.txt.
play_golden() {
	local name=$1 dir=$work/$1
	mkdir -p "$dir/result/heap" "$dir/result/saves"
	if ! CIV3_DIR=$CIV3_DIR STACK_AUDIT_DIR=$dir/result HEAP_AUDIT_DIR=$dir/result/heap \
		"$repo/tools/tests/golden.sh" --sessions="$name" "$build" "$dir/result/saves" >"$dir/golden.txt"; then
		echo "stack-audit.sh: $name: golden.sh failed" >&2
		return 1
	fi
	mv "$dir/golden.txt" "$dir/result/golden.txt"
}

# Plays the session k and keeps its results, which must have a log, in the
# cache: whole or not at all, so that a run reading it never sees an entry
# half made.
run() {
	local name=${names[$1]} key=${keys[$1]} dir=$work/${names[$1]} tmp
	if [[ " $golden " == *" $name "* ]]; then
		play_golden "$name" || return 1
	elif [[ $name == menus ]]; then
		play menus "" "@$repo/tools/tests/menus.txt" || return 1
	else
		play "$name" "${files[$1]}" "$load" || return 1
	fi
	if [[ ! -s $dir/result/$name.tsv ]]; then
		echo "stack-audit.sh: $name: no log" >&2
		return 1
	fi
	tmp=$(mktemp -d "$logs/.tmp.XXXXXX")
	cp -R "$dir/result/." "$tmp"
	if [[ -e $logs/$key ]]; then
		rm -rf "$tmp"
	else
		mv "$tmp" "$logs/$key"
	fi
}

pids=() kept=0
for k in "${!names[@]}"; do
	if [[ -f $logs/${keys[k]}/${names[k]}.tsv ]]; then
		mkdir -p "$work/${names[k]}"
		cp -R "$logs/${keys[k]}" "$work/${names[k]}/result"
		touch "$logs/${keys[k]}"
		kept=$((kept + 1))
		pids+=("")
	else
		run "$k" &
		pids+=($!)
	fi
done
echo "$kept of ${#names[@]} sessions' logs from earlier runs ($logs)"
failed=0
for k in "${!names[@]}"; do
	name=${names[k]} dir=$work/${names[k]}
	if [[ -n ${pids[k]} ]] && ! wait "${pids[k]}"; then
		failed=1
		# What golden.sh printed of a session that failed is kept, as when it
		# played them all at once.
		[[ -f $dir/golden.txt ]] && cat "$dir/golden.txt" >>"$out/golden.txt"
		continue
	fi
	cp "$dir/result/$name.tsv" "$out"
	[[ -f $dir/result/heap/$name.tsv ]] && cp "$dir/result/heap/$name.tsv" "$out/heap"
	cp -R "$dir/result/saves/." "$out/saves"
	cat "$dir/result/golden.txt" >>"$out/golden.txt"
	echo "$name: $(grep -c . "$out/$name.tsv") lines$([[ -n ${pids[k]} ]] || echo " (kept)")"
done
touch "$out/golden.txt"
sed 's/^/golden: /' "$out/golden.txt"

# The entries of the last 8 runs' lists stay, the rest goes.
ls -t "$logs/runs" | tail -n +9 | while read -r old; do rm -f "$logs/runs/$old"; done
cat "$logs/runs"/* 2>/dev/null | sort -u >"$work/used" || true
ls "$logs" | while read -r entry; do
	[[ $entry == runs ]] || grep -qxF "$entry" "$work/used" || rm -rf "${logs:?}/$entry"
done
exit $failed
exit
}
