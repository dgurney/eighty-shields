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
# The file keys a function and a global by address, so a function or global
# renamed in overrides.toml keeps its values; a session's record names them,
# and the merge resolves those names with this checkout's overrides.toml.
# A field the code has renamed since keeps its old name's values: where a
# session names a field of a base of the same type, offset, size and
# dimensions' strides otherwise, the merge joins the older name's values to the
# new one's, with those of the arrays under it and the inputs' pointees into
# them, and so for a renamed base that no field names, the one like it of its
# parent; a field whose offset, size or type the code corrected, or that the
# walk now declares a number, loses the older layout's values (recomp ranges
# merge). A field that no session names or
# declares (the walk declares what it names only under a condition, a go-to's
# path, a player's arrays), of a base they walk, is gone from the code (or now
# a text, which the walk does not record), and the merge drops it, with the
# arrays of it, and the functions overrides.toml no longer has; it prints what
# it drops and joins.
# Each session's record is stamped with the build's hand-written functions, and
# the merge keeps each session's last stamp in the file, dropping the sessions
# that tools/tests/golden-sessions.txt no longer has: the overrides suite fails
# on a function that a session was not recorded against (the record is stale
# for it: run this again, for those sessions at least), and on one that no
# session calls unless tools/tester/data/unrecorded.toml says why
# (tools/tester/README.md, "Real values"). A session recorded by a shadow build
# from before the stamp has none, which the merge refuses.
#   tools/tests/ranges.sh <build> <out> [--sessions=<session>,...] [--merged=<file>]
#   tools/tests/ranges.sh --check
#
# ranges.bin is sealed (recomp sealed, tools/tester/crates/recomp/src/seal.rs):
# it holds the digest of its content, the game binaries it was recorded on and
# each session's definition when recorded, and ctest and every tester run fail
# on a record that recomp ranges merge did not write, which also takes only such
# records to merge onto. --check checks the seal without recording, and says
# which sessions were recorded under another definition than today's, which it
# does not fail on: their values stay real values. Git merges two branches'
# records with `recomp merge3` (tools/hooks/merge-driver): the union, with what
# the ancestor had counted once. So a branch records its sessions onto its own
# ranges.bin, and a merge or rebase needs nothing more.
#
# The walks of the game's state, which record its objects' fields, run at
# each value hash and every CIV3R_RANGES_EVERY hand-written calls (200000
# here), up to CIV3R_RANGES_WALKS times a session (200). Needs CIV3_DIR: the
# install the build was made from.
# Bash reads a script as it runs it: as one command, this one is read
# whole first, so that editing it during a run does not change the run.
{
set -euo pipefail
if [[ $# == 1 && $1 == --check ]]; then
	repo=$(cd "$(dirname "$0")/../.." && pwd)
	exec "$repo/tools/tests/recomp.sh" sealed "$repo/tools/tester/data/ranges.bin"
fi
usage="usage: $0 <build> <out> [--sessions=<session>,...] [--merged=<file>] | --check"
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
