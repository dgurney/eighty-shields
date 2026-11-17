#!/usr/bin/env bash
# Builds the release: the game at -O3 with link-time and profile-guided
# optimisation (CIV3_RELEASE and CIV3_PGO_PROFILE, CMakeLists.txt), for a
# faster game at the cost of a longer build. It builds an instrumented game
# in <build>/instrumented, plays golden-master sessions with it to record
# where the game spends its time, and builds <build>/Civ3Remaster with that
# profile. The CMake arguments go to both builds, such as the compiler
# (-DCMAKE_CXX_COMPILER=clang++); CIV3_DIR is the install (by default the
# checkout's game_gog/).
#   tools/build-release.sh [build dir (default build-release)] [cmake arguments...]
#
# What each part gives, measured on Linux x86-64 (GCC 16, Clang 23) with
# tools/tests/bench.sh: its sessions' wall seconds, the benchmark save's AI
# turns and the doomstacked war, which the training sessions leave out. Each
# part was trained on the six sessions of the AI's turns, battles and the end
# of a game alone. Every build played the same game (the same hashes).
#
#                    GCC                 Clang
#                    benchmark  doom     benchmark  doom
#   -O2 (default)    9.25       9.03     4.70       7.92
#   -O3              8.08       8.12     4.66       7.81
#   LTO              7.66       8.68     4.73       7.70
#   PGO              8.42       7.65     3.68       7.15
#   -O3 LTO          5.26       7.60     4.57       7.71
#   -O3 PGO          6.21       7.06     3.71       7.07
#   LTO PGO          6.75       6.85     3.54       7.03
#   -O3 LTO PGO      3.83       6.67     3.51       7.00
#
# GCC needs all three; Clang gains most from the profile, and -O3 with LTO
# add a little to it. This script's release, trained on the sessions below,
# against the default build (RelWithDebInfo), with hugeworld's map generation
# too:
#
#                    GCC                          Clang
#                    benchmark  doom  hugeworld   benchmark  doom  hugeworld
#   default          9.24       9.07  0.94        4.77       7.85  0.81
#   release          3.78       6.53  0.64        3.59       7.08  0.61
#
# The cost, on 24 CPUs and without ccache: the script takes 141 s with GCC and
# 105 s with Clang, where the default build takes 37 s and 23 s (two builds,
# and the instrumented game playing the sessions). LTO optimises the whole
# program again at every link, so a rebuild of <build> after one file changes
# takes 11 s instead of 2.4 s (GCC), 7 s instead of 1.6 s (Clang). Such a
# rebuild keeps the old profile, which the compilers ignore for the functions
# that changed since; this script records a new one.
{
set -euo pipefail

repo=$(cd "$(dirname "$0")/.." && pwd)
build=${1:-$repo/build-release}
(($#)) && shift
mkdir -p "$build"
build=$(cd "$build" && pwd)
export CIV3_DIR=${CIV3_DIR:-$repo/game_gog}
gen=$build/instrumented
# The AI's turns, battles, the end of a game, a new game's start and map
# generation. Not the golden master's benchmark session, doomstacked or
# hugeworld, so that the measurements above are of sessions the profile hasn't
# seen.
sessions=(idleworkers battles skirmish victory amphibious defeat newgame tinyworld smallworld largeworld randomworld)

configure() {
	local dir=$1
	shift
	cmake -S "$repo" -B "$dir" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCIV3_DIR="$CIV3_DIR" \
		-DCIV3_RELEASE=ON -DCIV3_CCACHE=OFF "$@"
}

echo "build-release.sh: the instrumented build, in $gen"
configure "$gen" -DCIV3_PGO_GENERATE=ON -UCIV3_PGO_PROFILE "$@"
ninja -C "$gen" Civ3Remaster
rm -rf "$gen/pgo"
echo "build-release.sh: recording the profile (${sessions[*]})"
RUNS=1 "$repo/tools/tests/bench.sh" "$gen" "${sessions[@]}" >"$gen/training.log" ||
	{ cat "$gen/training.log" >&2; exit 1; }

rm -rf "$build/profile" "$build/profile.profdata"
if compgen -G "$gen/pgo/*.profraw" >/dev/null; then
	# Clang's raw profiles are merged by the llvm-profdata of its version:
	# beside the compiler, else the one on PATH, else Xcode's.
	cxx=$(sed -n 's/^CMAKE_CXX_COMPILER:[A-Z]*=//p' "$gen/CMakeCache.txt")
	profdata=$(dirname "$(readlink -f "$(command -v "$cxx")")")/llvm-profdata
	[[ -x $profdata ]] || profdata=$(command -v llvm-profdata || xcrun -f llvm-profdata 2>/dev/null || true)
	[[ -n $profdata ]] || { echo "build-release.sh: llvm-profdata not found (LLVM's tools)" >&2; exit 1; }
	"$profdata" merge -o "$build/profile.profdata" "$gen"/pgo/*.profraw
	profile=$build/profile.profdata
elif [[ -n $(find "$gen/pgo" -name '*.gcda' -print -quit 2>/dev/null) ]]; then
	cp -r "$gen/pgo" "$build/profile"
	profile=$build/profile
else
	echo "build-release.sh: the instrumented sessions left no profile in $gen/pgo" >&2
	exit 1
fi

echo "build-release.sh: the release, in $build"
configure "$build" -UCIV3_PGO_GENERATE -DCIV3_PGO_PROFILE="$profile" "$@"
ninja -C "$build" Civ3Remaster
echo "build-release.sh: $build/Civ3Remaster"
exit
}
