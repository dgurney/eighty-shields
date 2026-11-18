#!/usr/bin/env bash
# The stack audit's poison experiment (docs/re/stack.md, "What the reads
# change"), and the heap audit's (docs/re/heap.md): runs
# the stack audit's sessions (`golden audit`) on a stack audit build without poison
# and with each poison given (CIV3R_STACK_AUDIT_POISON, or for heap:<byte>,
# CIV3R_HEAP_AUDIT_POISON=<byte>, rc/audit.h), one after another (each uses
# every CPU, under the machine's lock for heavy work, tools/tests/heavy.sh), and compares each
# poisoned run's golden-master hashes and saved games with the clean run's.
# All of them play as `golden audit --verdict` does, without the logs and
# the memory hashes: a poison changes guest memory wherever it writes, and so
# the memory hashes, whether or not the game goes otherwise; the value and
# screen hashes and the saves are the verdict (AGENTS.md, "The game, not its
# memory"). A session that a poison changes is for tools/tests/stack-bisect.sh.
#
#   tools/tests/stack-poison.sh [--sessions=<session>,...] <build> <out> [<poison>...]
#
# The poisons default to stack:a5 and registers:a5; --sessions plays only
# those sessions. Each run's hashes and saves stay in <out>/clean and
# <out>/<poison>, and what it printed, with the time it took, in
# <out>/<name>.txt. CIV3_DIR names the install (by default game_gog). Prints what
# differs, and exits 1 if a session failed or a poisoned one saved no game
# or one that `savediff` cannot compare.
# Bash reads a script as it runs it: as one command, this one is read
# whole first, so that editing it during a run does not change the run.
{
set -euo pipefail

repo=$(cd "$(dirname "$0")/../.." && pwd)
# Under the lock, which runs this again with the same arguments: before
# they are parsed.
if [[ ${1:-} == --sessions=* ]]; then civ3r_writes=(${3:+"$3"}); else civ3r_writes=(${2:+"$2"}); fi
source "$repo/tools/tests/heavy.sh"
only=()
if [[ ${1:-} == --sessions=* ]]; then
	only=("$1")
	shift
fi
build=${1:?usage: $0 [--sessions=<session>,...] <build> <out> [<poison>...]}
out=${2:?usage: $0 [--sessions=<session>,...] <build> <out> [<poison>...]}
shift 2
(($# == 0)) && set -- stack:a5 registers:a5
mkdir -p "$out"

run() {
	local name=$1 poison=$2
	# Set, even empty, the heap's variable turns its audit on (rc/audit.h),
	# which a run without its poison does not need.
	local set=()
	if [[ $poison == heap:* ]]; then
		set=(CIV3R_HEAP_AUDIT_POISON="${poison#heap:}")
	elif [[ -n $poison ]]; then
		set=(CIV3R_STACK_AUDIT_POISON="$poison")
	fi
	local start=$SECONDS
	if ! env -u CIV3R_STACK_AUDIT_POISON -u CIV3R_HEAP_AUDIT_POISON "${set[@]}" \
		"$repo/tools/tests/tool.sh" golden audit --verdict "${only[@]}" "$build" "$out/$name" >"$out/$name.txt" 2>&1; then
		cat "$out/$name.txt" >&2
		echo "stack-poison.sh: the $name run failed" >&2
		return 1
	fi
	echo "$name: ran in $((SECONDS - start))s" | tee -a "$out/$name.txt"
}

failed=0
run clean "" || failed=1
for p in "$@"; do
	run "${p//:/-}" "$p" || failed=1
done
((failed)) && exit 1

for p in "$@"; do
	dir=$out/${p//:/-}
	if diff -u --label clean --label "$p" "$out/clean/golden.txt" "$dir/golden.txt"; then
		echo "$p: the golden master's hashes and saves are the same"
	fi
	for save in "$out/clean/saves"/*.SAV; do
		# Sessions that leave no saves leave the pattern as it is.
		[[ -f $save ]] || continue
		name=${save##*/}
		if [[ ! -f $dir/saves/$name ]]; then
			echo "stack-poison.sh: the $p run saved no $name" >&2
			failed=1
		elif cmp -s "$save" "$dir/saves/$name"; then
			echo "$p: $name is the same"
		else
			echo "$p: $name differs:"
			# 1 is a difference, which this reports; anything else a failure.
			status=0
			"$repo/tools/tests/tool.sh" savediff "$save" "$dir/saves/$name" || status=$?
			((status == 1)) || failed=1
		fi
	done
done
exit "$failed"
exit
}
