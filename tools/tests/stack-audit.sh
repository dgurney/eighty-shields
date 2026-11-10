#!/usr/bin/env bash
# Runs the sessions of the stack audit (docs/ARCHITECTURE.md, "Testing aids";
# docs/re/stack.md) on a build configured with -DCIV3_STACK_AUDIT=ON (and,
# for the original's reads alone, -DCIV3_OVERRIDES=OFF, which the heap audit
# needs), and keeps each session's log as <out>/<session>.tsv, and its heap
# audit's (docs/re/heap.md) as <out>/heap/<session>.tsv:
#
# - the golden master's sessions;
# - load-<save>: each save of saves/ loaded and saved again
#   (tools/tests/audit-play.sh, which plays them all).
#
# The saved games each session makes are kept as <out>/saves/<session>.SAV
# (the golden master's sessions' autosaves as `golden` names them), and its
# hashes, memory hashes too, as <out>/golden.txt.
#   tools/tests/stack-audit.sh [--verdict] <build> <out>
#
# --verdict plays them for the poison experiment (tools/tests/stack-poison.sh)
# alone: the saves and the value and screen hashes that tell whether the
# audits' poison options (CIV3R_STACK_AUDIT_POISON, docs/re/stack.md;
# CIV3R_HEAP_AUDIT_POISON, docs/re/heap.md) changed the game, without the
# logs and the memory hashes, which take most of the audit's time.
#
# Needs CIV3_DIR, the install. `recomp audit` reads the logs.
#
# Each session's logs, saves and hashes are kept in
# ~/.cache/civ3-remaster/audit (in $XDG_CACHE_HOME if set), by a hash of
# what they depend on (tools/tester/crates/golden/src/key.rs): the
# executable without its debug information, the install, the mode
# (--verdict or not), the poison options and GOLDEN_UNSET, the system
# libraries and the CPU, this script and audit-play.sh,
# and the session's own definition and the files it names: for the golden
# master's sessions, the line `golden list` prints, with what sets up their
# overlays, plays them and hashes their saves (so that a change to it plays
# them all again) and the saves they play; for load-<save>, the save. A session whose key is there takes the kept logs
# instead of playing, so that a session or a save added plays only that
# one, and a new hand-written function none, the audit build having no
# overrides: only `recomp audit --kept` has to run
# (docs/re/stack.md).
# Bash reads a script as it runs it: as one command, this one is read
# whole first, so that editing it during a run does not change the run.
{
set -euo pipefail

repo=$(cd "$(dirname "$0")/../.." && pwd)
# Under the lock, which runs this again with the same arguments: before
# they are parsed.
source "$repo/tools/tests/heavy.sh"
source "$repo/tools/tests/audit-play.sh"
mode=logs
if [[ ${1:-} == --verdict ]]; then
	mode=verdict
	shift
fi
build=${1:?usage: $0 [--verdict] <build> <out>}
out=${2:?usage: $0 [--verdict] <build> <out>}
: "${CIV3_DIR:?set CIV3_DIR to the Civilization III Complete install}"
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

# The sessions; their keys come in the same order. A poison's range is a
# poison option too.
tool=$("$repo/tools/tests/tool.sh" --path)
audit_sessions "$work/sessions"
options="stack-poison=${CIV3R_STACK_AUDIT_POISON:-} stack-poison-at=${CIV3R_STACK_AUDIT_POISON_AT:-}"
options+=" heap-poison=${CIV3R_HEAP_AUDIT_POISON:-} heap-poison-sites=${CIV3R_HEAP_AUDIT_POISON_SITES:-}"
"$tool" golden key "$build" "$CIV3_DIR" "stack-audit $mode $options golden-unset=${GOLDEN_UNSET:-}" \
	"$work/sessions" "$repo/tools/tests/stack-audit.sh" "$repo/tools/tests/audit-play.sh" >"$work/keys"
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
run=$(printf '%s\n' "${keys[@]}" | cksum | tr -d ' ')
tmp=$(mktemp "$logs/runs/.tmp.XXXXXX")
printf '%s\n' "${keys[@]}" >"$tmp"
mv "$tmp" "$logs/runs/$run"

# Plays the session k and keeps its results in the cache: whole or not at
# all, so that a run reading it never sees an entry half made. With the logs,
# a session must have one.
run() {
	local name=${names[$1]} key=${keys[$1]} dir=$work/${names[$1]} tmp
	audit_play "$mode" "$name" "${files[$1]}" "$dir" || return 1
	if [[ $mode == logs && ! -s $dir/result/$name.tsv ]]; then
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
	# What a whole entry has: its log, or without logs its hashes.
	whole=golden.txt
	if [[ $mode == logs ]]; then
		whole=${names[k]}.tsv
	fi
	if [[ -f $logs/${keys[k]}/$whole ]]; then
		mkdir -p "$work/${names[k]}"
		cp -R "$logs/${keys[k]}" "$work/${names[k]}/result"
		touch "$logs/${keys[k]}"
		kept=$((kept + 1))
		pids+=("")
	else
		limit_jobs
		run "$k" &
		pids+=($!)
	fi
done
echo "$kept of ${#names[@]} sessions' results from earlier runs ($logs)"
failed=0
for k in "${!names[@]}"; do
	name=${names[k]} dir=$work/${names[k]}
	if [[ -n ${pids[k]} ]] && ! wait "${pids[k]}"; then
		failed=1
		# What `golden` printed of a session that failed is kept, as when it
		# played them all at once.
		[[ -f $dir/golden.txt ]] && cat "$dir/golden.txt" >>"$out/golden.txt"
		continue
	fi
	cp -R "$dir/result/saves/." "$out/saves"
	cat "$dir/result/golden.txt" >>"$out/golden.txt"
	note=$([[ -n ${pids[k]} ]] || echo " (kept)")
	if [[ $mode == verdict ]]; then
		echo "$name: played$note"
		continue
	fi
	cp "$dir/result/$name.tsv" "$out"
	[[ -f $dir/result/heap/$name.tsv ]] && cp "$dir/result/heap/$name.tsv" "$out/heap"
	echo "$name: $(grep -c . "$out/$name.tsv") lines$note"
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
