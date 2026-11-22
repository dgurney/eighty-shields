#!/usr/bin/env bash
# Runs the golden master's sessions on a build configured with -DCIV3_COVERAGE=ON
# (docs/ARCHITECTURE.md, "Testing aids") and says what they run: each
# session's call counts are kept as <out>/<session>.tsv, their hashes as
# <out>/golden.txt (a coverage build's are those of the same build without
# it), and the progress report with the coverage (recomp report --coverage)
# of Civ3Conquests.exe as <out>/report.txt and <out>/report.bin (recomp dump
# reads it), and of jgl.dll as <out>/jgl-report.txt and <out>/jgl-report.bin.
#   tools/tests/coverage.sh [--mp] <build> <out>
#
# With --mp it plays the multiplayer harness's sessions instead
# (tools/tests/mp-sessions.txt, `golden mp`), one file per game:
# <out>/<session>-<game>.tsv, and their hashes as <out>/mp.txt.
#
# Needs CIV3_DIR: the install the build was made from.
# Bash reads a script as it runs it: as one command, this one is read
# whole first, so that editing it during a run does not change the run.
{
set -euo pipefail

mp=
if [[ ${1:-} == --mp ]]; then
	mp=1
	shift
fi
build=${1:?usage: $0 [--mp] <build> <out>}
out=${2:?usage: $0 [--mp] <build> <out>}
: "${CIV3_DIR:?set CIV3_DIR to the Civilization III Complete install}"
repo=$(cd "$(dirname "$0")/../.." && pwd)
if ! grep -q '^CIV3_COVERAGE:BOOL=ON' "$build/CMakeCache.txt"; then
	echo "coverage.sh: $build is not a coverage build (-DCIV3_COVERAGE=ON)" >&2
	exit 2
fi
mkdir -p "$out"
out=$(cd "$out" && pwd)
rm -f "$out"/*.tsv
if [[ -n $mp ]]; then
	CIV3_DIR=$CIV3_DIR COVERAGE_DIR=$out "$repo/tools/tests/tool.sh" golden mp "$build" >"$out/mp.txt"
else
	CIV3_DIR=$CIV3_DIR COVERAGE_DIR=$out "$repo/tools/tests/tool.sh" golden "$build" >"$out/golden.txt"
fi
"$repo/tools/tests/recomp.sh" report "$CIV3_DIR/Conquests/Civ3Conquests.exe" --coverage "$out"/*.tsv \
	--out "$out/report.bin" >"$out/report.txt"
"$repo/tools/tests/recomp.sh" report "$CIV3_DIR/Conquests/jgl.dll" --coverage "$out"/*.tsv \
	--out "$out/jgl-report.bin" >"$out/jgl-report.txt"
echo "Civ3Conquests.exe:"
sed -n '/^coverage of the sessions/,$p' "$out/report.txt"
echo
echo "jgl.dll:"
sed -n '/^coverage of the sessions/,$p' "$out/jgl-report.txt"
exit
}
