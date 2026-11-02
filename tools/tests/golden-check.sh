#!/usr/bin/env bash
# Checks that the hand-written functions change nothing the golden master
# sees: brings each pair of builds, one with overrides and one without
# (-DCIV3_OVERRIDES=OFF), up to date, runs golden.sh on each in turn,
# and compares each pair's hashes and saved games (docs/ARCHITECTURE.md,
# "Hand-written functions").
#
#   tools/tests/golden-check.sh [<build with overrides> <build without>]...
#
# By default the pair is build and build-off. Each build plays the install
# it was configured with (CIV3_DIR). Exits 1 if a pair differs or a session failed. Compared are
# the value hashes, the screen hashes (what the game drew, which a rewrite
# of the interface must leave the same) and the saves without the bytes the game never set
# (GOLDEN_UNSET=ignore): hand-written code keeps only what matters to the
# game, not the original's memory (docs/ARCHITECTURE.md, "Hand-written
# functions"). A pair whose memory hashes differ is reported, as an aid.
#
# With GOLDEN_BY=memory, the memory hashes and the whole saves are compared
# too, and a pair whose memory and value hashes disagree fails: the check
# for a change that should leave memory as it was.
#
# The builds and their sessions run one after another, each using every CPU,
# under the machine's lock for heavy work (tools/tests/heavy.sh).
# Their results are kept in ~/.cache/civ3-remaster/golden (in
# $XDG_CACHE_HOME if set), by a hash of what they depend on
# (tools/tests/golden_key.py: the executable without its debug information,
# the install, saves/, golden.sh and its sessions, the unset-bytes mode, the
# system libraries and the CPU), and a build whose key is there takes them instead of
# playing: a build without overrides, which compiles none of civ3/'s
# hand-written code, after a change to that code alone. The check says
# which builds it took results for.
# Bash reads a script as it runs it: as one command, this one is read
# whole first, so that editing it during a run does not change the run.
{
set -euo pipefail

repo=$(cd "$(dirname "$0")/../.." && pwd)
source "$repo/tools/tests/heavy.sh"
(($# == 0)) && set -- build build-off
if (($# % 2)); then
	echo "usage: $0 [<build with overrides> <build without>]..." >&2
	exit 2
fi
builds=("$@")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

cached() { sed -n "s/^$2:[A-Z]*=//p" "$1/CMakeCache.txt"; }

for ((k = 0; k < $#; k += 2)); do
	on=${builds[k]} off=${builds[k + 1]}
	if [[ $(cached "$on" CIV3_OVERRIDES) == OFF || $(cached "$off" CIV3_OVERRIDES) != OFF ]]; then
		echo "golden-check.sh: $on must have overrides and $off not (-DCIV3_OVERRIDES=OFF)" >&2
		exit 2
	fi
	if [[ $(cached "$on" CIV3_DIR) != "$(cached "$off" CIV3_DIR)" ]]; then
		echo "golden-check.sh: $on and $off are builds of different installs" >&2
		exit 2
	fi
	# From a worktree, the main checkout's builds would compare other code.
	if [[ $(cached "$on" CMAKE_HOME_DIRECTORY) != "$(cached "$off" CMAKE_HOME_DIRECTORY)" ]]; then
		echo "golden-check.sh: $on and $off are builds of different source trees" \
			"($(cached "$on" CMAKE_HOME_DIRECTORY), $(cached "$off" CMAKE_HOME_DIRECTORY))" >&2
		exit 2
	fi
done

# The configure steps at once: they are mostly the recompiler, which runs
# on one CPU.
pids=()
for b in "${builds[@]}"; do
	ninja -C "$b" build.ninja >"$work/configure-${b//\//_}.txt" 2>&1 &
	pids+=($!)
done
for k in "${!builds[@]}"; do
	if ! wait "${pids[k]}"; then
		cat "$work/configure-${builds[k]//\//_}.txt" >&2
		echo "golden-check.sh: configuring ${builds[k]} failed" >&2
		exit 1
	fi
done

by_value=1 unset_bytes=ignore
if [[ ${GOLDEN_BY:-value} == memory ]]; then
	by_value=0 unset_bytes=
fi
results=${XDG_CACHE_HOME:-$HOME/.cache}/civ3-remaster/golden
# The builds one at a time, as each uses every CPU, and each one's sessions
# once it is built. A build without overrides is up to date unless the
# recompiler, its metadata or the code it compiles changed.
status=() keys=()
for k in "${!builds[@]}"; do
	b=${builds[k]}
	ninja -C "$b"
	install=$(cached "$b" CIV3_DIR)
	keys[k]=$(python3 "$repo/tools/tests/golden_key.py" "$b" "$install" "$unset_bytes")
	kept=$results/${keys[k]}
	if [[ -f $kept/hashes.txt ]]; then
		cp "$kept/hashes.txt" "$work/$k.txt"
		cp -R "$kept/saves" "$work/$k"
		touch "$kept"
		echo "$b: the results of an earlier check, whose executable (without debug information), install," \
			"saves, golden.sh, unset-bytes mode and system libraries were the same ($kept)"
		status[k]=
		continue
	fi
	status[k]=0
	CIV3_DIR=$install GOLDEN_UNSET=$unset_bytes \
		"$repo/tools/tests/golden.sh" "$b" "$work/$k" >"$work/$k.txt" 2>"$work/$k.err" || status[k]=$?
done
failed=0
for k in "${!builds[@]}"; do
	[[ -z ${status[k]} ]] && continue
	if ((status[k])); then
		cat "$work/$k.err" >&2
		echo "golden-check.sh: golden.sh failed for ${builds[k]}" >&2
		failed=1
		continue
	fi
	# Kept whole or not at all: a check reading it never sees it half made.
	mkdir -p "$results"
	tmp=$(mktemp -d "$results/.tmp.XXXXXX")
	cp "$work/$k.txt" "$tmp/hashes.txt"
	cp -R "$work/$k" "$tmp/saves"
	if [[ -e $results/${keys[k]} ]]; then
		rm -rf "$tmp"
	else
		mv "$tmp" "$results/${keys[k]}"
	fi
done
((failed)) && exit 1
# The results used last, up to 32 builds'.
if [[ -d $results ]]; then
	ls -t "$results" | tail -n +33 | while read -r old; do rm -rf "${results:?}/$old"; done
fi

# The lines of a run that are compared: by value, its memory hashes are not;
# the screen hashes are either way.
compared() {
	if ((by_value)); then grep -v ': state hash ' "$1"; else cat "$1"; fi
}
# Whether two runs' hashes of a kind (state or value) are the same.
same() { cmp -s <(grep ": $1 hash " "$2") <(grep ": $1 hash " "$3"); }
for ((k = 0; k < $#; k += 2)); do
	on=${builds[k]} off=${builds[k + 1]}
	if ! ((by_value)); then
		memory=0 value=0
		same state "$work/$k.txt" "$work/$((k + 1)).txt" || memory=1
		same value "$work/$k.txt" "$work/$((k + 1)).txt" || value=1
		if ((memory != value)); then
			echo "$on and $off: the memory and value hashes disagree" >&2
			failed=1
		fi
	fi
	if ((by_value)) && ! same state "$work/$k.txt" "$work/$((k + 1)).txt"; then
		echo "$on and $off: the memory hashes differ (not compared)"
	fi
	if diff -u --label "$off" --label "$on" <(compared "$work/$((k + 1)).txt") <(compared "$work/$k.txt"); then
		echo "$on and $off: same hashes and saves ($(compared "$work/$k.txt" | grep -c .) lines)"
		continue
	fi
	failed=1
	for save in "$work/$k"/*.SAV; do
		name=${save##*/}
		if ! cmp -s "$save" "$work/$((k + 1))/$name"; then
			echo "$name differs:"
			python3 "$repo/tools/tests/savediff.py" "$work/$((k + 1))/$name" "$save" || (($? == 1))
		fi
	done
done
exit $failed
exit
}
