#!/usr/bin/env bash
# Records the release build's profile (CIV3_PGO, CMakeLists.txt), which the
# build runs: it plays golden-master sessions with the instrumented game in
# <instrumented build> and puts the profile it leaves at <profile>, GCC's
# folder of .gcda files as it is, Clang's raw profiles merged by
# <llvm-profdata> into one file. CIV3_DIR is the install.
#   tools/pgo-train.sh <instrumented build> <profile> [llvm-profdata]
{
set -euo pipefail

build=${1:?usage: $0 <instrumented build> <profile> [llvm-profdata]}
profile=${2:?usage: $0 <instrumented build> <profile> [llvm-profdata]}
profdata=${3:-}
repo=$(cd "$(dirname "$0")/.." && pwd)
# The AI's turns, battles, the end of a game, a new game's start and map
# generation. Not the golden master's benchmark session, doomstacked or
# hugeworld, so that the measurements in CMakeLists.txt are of sessions the
# profile hasn't seen.
sessions=(idleworkers battles skirmish victory amphibious defeat newgame tinyworld smallworld largeworld randomworld)

# Counts add up across runs: only this run's.
rm -rf "$build/pgo"
RUNS=1 "$repo/tools/tests/bench.sh" "$build" "${sessions[@]}" >"$build/training.log" 2>&1 ||
	{ cat "$build/training.log" >&2; exit 1; }

rm -rf "$profile" "$profile.tmp"
if [[ -n $profdata ]]; then
	compgen -G "$build/pgo/*.profraw" >/dev/null ||
		{ echo "pgo-train.sh: the sessions left no profile in $build/pgo" >&2; exit 1; }
	"$profdata" merge -o "$profile.tmp" "$build"/pgo/*.profraw
else
	[[ -n $(find "$build/pgo" -name '*.gcda' -print -quit 2>/dev/null) ]] ||
		{ echo "pgo-train.sh: the sessions left no profile in $build/pgo" >&2; exit 1; }
	cp -R "$build/pgo" "$profile.tmp"
fi
mv "$profile.tmp" "$profile"
exit
}
