#!/usr/bin/env bash
# Runs golden.sh's sessions on a build configured with -DCIV3_SHADOW=ON
# (docs/ARCHITECTURE.md, "Testing aids", the shadow check) with the
# hand-written functions it names compared with their originals at each
# call, in the states the sessions reach: each session's report is kept as
# <out>/<session>.txt, golden.sh's hashes as <out>/golden.hashes (a shadow
# build's are those of the same build without it, as the hand-written
# functions' outcomes are what the game goes on with), and a summary by
# function is printed. Fails where a call differs or where only the
# original calls a host function.
#   tools/tests/shadow.sh <build> <out> <function>[,<function>...] [--sessions=<session>,...]
#
# `all` compares every hand-written function, which snapshots the game's
# memory at every call of each: slow. Needs CIV3_DIR, as golden.sh: the
# install the build was made from.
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
CIV3_DIR=$CIV3_DIR CIV3R_SHADOW=$names SHADOW_DIR=$out \
	"$repo/tools/tests/golden.sh" "${sessions[@]}" "$build" >"$out/golden.out"
mv "$out/golden.out" "$out/golden.hashes"
# The summaries of the sessions, by function: same, differ, not compared
# for host calls, only the original calls the host, not compared for growth.
awk '/^summary / {
	name = $2; sub(/:$/, "", name)
	same[name] += $3; differ[name] += $5; host[name] += $7; only[name] += $12; grew[name] += $20
	if ($5 > 0 || $12 > 0) bad = 1
}
END {
	for (n in same)
		printf "%s: %d same, %d differ, %d not compared (host calls), %d only the original calls the host, %d not compared (memory grew)\n",
			n, same[n], differ[n], host[n], only[n], grew[n] | "sort"
	close("sort")
	exit bad
}' "$out"/*.txt || {
	echo "shadow.sh: calls differ; the sessions' reports are in $out" >&2
	exit 1
}
exit
}
