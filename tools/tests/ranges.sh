#!/usr/bin/env bash
# Records the values that the golden master's sessions give the hand-written
# functions' inputs (tools/recomp/tests/ranges.py, the overrides suite's
# check of its states against them): plays golden.sh's sessions on a build
# configured with -DCIV3_SHADOW=ON, every one of whose hand-written calls
# goes through the shadow check (civ3/state/shadow.cpp), with CIV3R_RANGES,
# keeps each session's record as <out>/<session>.json and golden.sh's
# hashes as <out>/golden.hashes, and merges the records into
# tools/recomp/data/ranges.json (or the file of --merged=).
#   tools/tests/ranges.sh <build> <out> [--sessions=<session>,...] [--merged=<file>]
#
# The walks of the game's state, which record its objects' fields, run at
# each value hash and every CIV3R_RANGES_EVERY hand-written calls (200000
# here), up to CIV3R_RANGES_WALKS times a session (200). Needs CIV3_DIR, as
# golden.sh: the install the build was made from.
# Bash reads a script as it runs it: as one command, this one is read
# whole first, so that editing it during a run does not change the run.
{
set -euo pipefail
usage="usage: $0 <build> <out> [--sessions=<session>,...] [--merged=<file>]"
build=${1:?$usage}
out=${2:?$usage}
shift 2
sessions=() merged=()
for a in "$@"; do
	case $a in
	--sessions=*) sessions=("$a") ;;
	--merged=*) merged=(--out "${a#--merged=}") ;;
	*) echo "$usage" >&2; exit 2 ;;
	esac
done
: "${CIV3_DIR:?set CIV3_DIR to the Civilization III Complete install}"
repo=$(cd "$(dirname "$0")/../.." && pwd)
if ! grep -q '^CIV3_SHADOW:BOOL=ON' "$build/CMakeCache.txt"; then
	echo "ranges.sh: $build is not a shadow build (-DCIV3_SHADOW=ON)" >&2
	exit 2
fi
python=${PYTHON:-$repo/tools/.venv/bin/python}
mkdir -p "$out"
out=$(cd "$out" && pwd)
rm -f "$out"/*.json
# The tester's package may load ranges.py compiled, through an import hook
# that `python -m` cannot run a module from, so this calls its main.
ranges=(-c 'import sys; from recomp.tests.ranges import main; sys.exit(main(sys.argv[1:]))')
(cd "$repo/tools" && "$python" "${ranges[@]}" probes --game "$CIV3_DIR") >"$out/probes.txt"
CIV3_DIR=$CIV3_DIR RANGES_DIR=$out CIV3R_RANGES_PROBES=$out/probes.txt \
	CIV3R_RANGES_EVERY=${CIV3R_RANGES_EVERY:-200000} CIV3R_RANGES_WALKS=${CIV3R_RANGES_WALKS:-200} \
	"$repo/tools/tests/golden.sh" "${sessions[@]}" "$build" >"$out/golden.out"
mv "$out/golden.out" "$out/golden.hashes"
(cd "$repo/tools" && "$python" "${ranges[@]}" merge --game "$CIV3_DIR" "${merged[@]}" "$out"/*.json)
exit
}
