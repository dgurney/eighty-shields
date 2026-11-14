#!/usr/bin/env bash
# Records the values that the golden master's sessions give the hand-written
# functions' inputs (tools/tester/crates/gen-checks/src/ranges.rs, the overrides
# suite's check of its states against them): plays the sessions on a build
# configured with -DCIV3_SHADOW=ON, every one of whose hand-written calls
# goes through the shadow check (civ3/state/shadow.cpp), with CIV3R_RANGES,
# keeps each session's record as <out>/<session>.ranges and their hashes as
# <out>/golden.hashes, and adds the records to tools/tester/data/ranges.bin (or
# writes them to the file of --merged=). It adds rather than replaces: a record is
# a sample, and how many walks a session gets decides how much of it they see.
# A field the code has renamed since keeps its old name's values: where a
# session names a field of a base at the same offset, size and dimensions
# otherwise, the merge joins the older name's values to the new one's, with
# those of the array in place under it and the inputs' pointees into that
# (recomp ranges merge). A field that no session names, of a base they walk,
# is gone from the code (or now a text, which the walk does not record), and
# the merge drops it.
#   tools/tests/ranges.sh <build> <out> [--sessions=<session>,...] [--merged=<file>]
#
# The walks of the game's state, which record its objects' fields, run at
# each value hash and every CIV3R_RANGES_EVERY hand-written calls (200000
# here), up to CIV3R_RANGES_WALKS times a session (200). Needs CIV3_DIR: the
# install the build was made from.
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
mkdir -p "$out"
out=$(cd "$out" && pwd)
rm -f "${out:?}"/*.ranges
"$repo/tools/tests/recomp.sh" ranges probes "$CIV3_DIR/Conquests/Civ3Conquests.exe" >"$out/probes.txt"
CIV3_DIR=$CIV3_DIR RANGES_DIR=$out CIV3R_RANGES_PROBES=$out/probes.txt \
	CIV3R_RANGES_EVERY=${CIV3R_RANGES_EVERY:-200000} CIV3R_RANGES_WALKS=${CIV3R_RANGES_WALKS:-200} \
	"$repo/tools/tests/tool.sh" golden "${sessions[@]}" "$build" >"$out/golden.out"
mv "$out/golden.out" "$out/golden.hashes"
if ((${#merged[@]} == 0)); then
	merged=(--onto "$repo/tools/tester/data/ranges.bin")
fi
"$repo/tools/tests/recomp.sh" ranges merge "${merged[@]}" "$out"/*.ranges
exit
}
