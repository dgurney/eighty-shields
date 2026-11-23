#!/usr/bin/env bash
# Runs the golden master's sessions on a build configured with -DCIV3_SHADOW=ON
# (docs/ARCHITECTURE.md, "Testing aids", the shadow check) with the
# hand-written functions it names compared with their originals at their
# calls, in the states the sessions reach: each session's report is kept as
# <out>/<session>.txt, their hashes as <out>/golden.hashes (a shadow
# build's are those of the same build without it: the original runs in a
# copy of the game, and the hand-written functions' outcomes are what the
# game goes on with), and a summary by function is printed. Fails where a
# call differs (in memory, registers, the screen, the open files or the
# files written), where the original's run crashed, and where it did not
# finish within CIV3R_SHADOW_TIMEOUT: a call not compared is one the check
# cannot vouch for, and a longer limit compares it.
#   tools/tests/shadow.sh <build> <out> <function>[,<function>...] [--sessions=<session>,...]
#
# `all` compares every hand-written function, at the first calls of each and
# then fewer and fewer (civ3/state/shadow.cpp's header), so that a run over
# every session takes minutes. It leaves apart those whose originals cannot
# run on what the hand-written functions leave (civ3/state/shadow_known.cpp's
# apart table, and the C runtime's functions on the platform's), which the
# summary lists with why. Needs CIV3_DIR: the
# install the build was made from. The hand-written run plays with the
# call guard on (civ3/guest/call_guard.h), as golden check's does, unless
# CIV3R_CALL_SCRIBBLE is set to something else (0 leaves it off). The copy
# turns it off, but inherits the stack that the game's earlier calls
# filled: originals that read or copy stack nothing set see the fill there,
# which the frame sets and the notes of dead-stack copies account for.
# Bash reads a script as it runs it: as one command, this one is read
# whole first, so that editing it during a run does not change the run.
{
set -euo pipefail
usage="usage: $0 <build> <out> <function>[,<function>...] [--sessions=<session>,...]"
build=${1:?$usage}
out=${2:?$usage}
names=${3:?$usage}
sessions=()
[[ -n ${4:-} ]] && sessions=("$4")
: "${CIV3_DIR:?set CIV3_DIR to the Civilization III Complete install}"
repo=$(cd "$(dirname "$0")/../.." && pwd)
if ! grep -q '^CIV3_SHADOW:BOOL=ON' "$build/CMakeCache.txt"; then
	echo "shadow.sh: $build is not a shadow build (-DCIV3_SHADOW=ON)" >&2
	exit 2
fi
mkdir -p "$out"
out=$(cd "$out" && pwd)
rm -f "$out"/*.txt
# A session that went otherwise still has its report.
played=0
CIV3_DIR=$CIV3_DIR CIV3R_CALL_SCRIBBLE=${CIV3R_CALL_SCRIBBLE-1} CIV3R_SHADOW=$names SHADOW_DIR=$out \
	"$repo/tools/tests/tool.sh" golden "${sessions[@]}" "$build" >"$out/golden.out" || played=$?
mv "$out/golden.out" "$out/golden.hashes"
grep -h '^apart ' "$out"/*.txt | sort -u || true
# The summaries of the sessions, by function: same, same but for known
# differences, differ, not finished, crashed and running as the session
# ended (which fails nothing: the session ended in the hand-written run, so
# nothing went on with its outcome), of how many calls, and the longest run;
# then the compared calls and the calls of all of them.
awk '/^summary / {
	name = $2; sub(/:$/, "", name)
	counts = $0; sub(/^summary [^:]*: /, "", counts); sub(/;.*/, "", counts)
	split(counts, n, ", ")
	same[name] += n[1]; known[name] += n[2]; differ[name] += n[3]; unfinished[name] += n[4]; crashed[name] += n[5]
	running[name] += n[6]
	split(n[7], of, " "); calls[name] += of[2]
	ms = $0; sub(/.* run /, "", ms); sub(/ ms$/, "", ms)
	if (ms + 0 > longest[name]) longest[name] = ms + 0
	if (n[3] + n[4] + n[5] > 0) bad = 1
}
END {
	for (f in same)
		printf "%s: %d same, %d same but for known differences, %d differ, %d not compared (the original'"'"'s run did not finish), %d where the original'"'"'s run crashed, %d running as the process ended, of %d calls; the longest original'"'"'s run %.1f ms\n",
			f, same[f], known[f], differ[f], unfinished[f], crashed[f], running[f], calls[f], longest[f] | "sort"
	close("sort")
	for (f in same) {
		total += calls[f]
		compared += same[f] + known[f] + differ[f] + unfinished[f] + crashed[f]
	}
	printf "in all: %d calls compared of %d\n", compared, total
	exit bad
}' "$out"/*.txt || {
	echo "shadow.sh: calls differ or were not compared; the sessions' reports are in $out" >&2
	exit 1
}
if ((played)); then
	echo "shadow.sh: the sessions did not play as they should (golden.hashes in $out)" >&2
	exit "$played"
fi
exit
}
