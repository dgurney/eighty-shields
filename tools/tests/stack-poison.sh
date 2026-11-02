#!/usr/bin/env bash
# The stack audit's poison experiment (docs/re/stack.md, "What the reads
# change"), and the heap audit's (docs/re/heap.md): runs
# tools/tests/stack-audit.sh's sessions on a stack audit build without poison
# and with each poison given (CIV3R_STACK_AUDIT_POISON, or for heap:<byte>,
# CIV3R_HEAP_AUDIT_POISON=<byte>, rc/audit.h), one after another (each uses
# every CPU, under the machine's lock for heavy work, tools/tests/heavy.sh), and compares each
# poisoned run's golden-master hashes and saved games with the clean run's.
# The heap poison changes guest memory wherever the heap hands out or takes
# back a block, and so every state hash: its saves are what tells.
#
#   tools/tests/stack-poison.sh <build> <out> [<poison>...]
#
# The poisons default to stack:a5 and registers:a5. Each run's logs and saves
# stay in <out>/clean and <out>/<poison>. Needs CIV3_DIR. Prints what
# differs, and exits 1 if a session failed or a poisoned one saved no game
# or one that savediff.py cannot compare.
# Bash reads a script as it runs it: as one command, this one is read
# whole first, so that editing it during a run does not change the run.
{
set -euo pipefail

repo=$(cd "$(dirname "$0")/../.." && pwd)
# Under the lock, which runs this again with the same arguments: before
# they are parsed.
source "$repo/tools/tests/heavy.sh"
build=${1:?usage: $0 <build> <out> [<poison>...]}
out=${2:?usage: $0 <build> <out> [<poison>...]}
shift 2
(($# == 0)) && set -- stack:a5 registers:a5
mkdir -p "$out"

run() {
	local name=$1 poison=$2
	local stack=$poison heap=
	if [[ $poison == heap:* ]]; then
		stack= heap=${poison#heap:}
	fi
	if ! CIV3R_STACK_AUDIT_POISON=$stack CIV3R_HEAP_AUDIT_POISON=$heap "$repo/tools/tests/stack-audit.sh" "$build" \
		"$out/$name" >"$out/$name.txt" 2>&1; then
		cat "$out/$name.txt" >&2
		echo "stack-poison.sh: the $name run failed" >&2
		return 1
	fi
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
			python3 "$repo/tools/tests/savediff.py" "$save" "$dir/saves/$name" || status=$?
			((status == 1)) || failed=1
		fi
	done
done
exit "$failed"
exit
}
