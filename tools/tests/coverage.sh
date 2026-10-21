#!/usr/bin/env bash
# Runs golden.sh's sessions on a build configured with -DCIV3_COVERAGE=ON
# (docs/ARCHITECTURE.md, "Testing aids") and says what they run: each
# session's call counts are kept as <out>/<session>.tsv, golden.sh's hashes as
# <out>/golden.txt (a coverage build's are those of the same build without
# it), and the progress report with the coverage (python -m recomp report
# --coverage) as <out>/report.txt and <out>/report.json.
#   tools/tests/coverage.sh <build> <out>
#
# Needs CIV3_DIR, as golden.sh: the install the build was made from.
# Bash reads a script as it runs it: as one command, this one is read
# whole first, so that editing it during a run does not change the run.
{
set -euo pipefail

build=${1:?usage: $0 <build> <out>}
out=${2:?usage: $0 <build> <out>}
: "${CIV3_DIR:?set CIV3_DIR to the Civilization III Complete install}"
repo=$(cd "$(dirname "$0")/../.." && pwd)
if ! grep -q '^CIV3_COVERAGE:BOOL=ON' "$build/CMakeCache.txt"; then
	echo "coverage.sh: $build is not a coverage build (-DCIV3_COVERAGE=ON)" >&2
	exit 2
fi
mkdir -p "$out"
out=$(cd "$out" && pwd)
rm -f "$out"/*.tsv
CIV3_DIR=$CIV3_DIR COVERAGE_DIR=$out "$repo/tools/tests/golden.sh" "$build" >"$out/golden.txt"
cd "$repo/tools"
.venv/bin/python -m recomp report "$CIV3_DIR/Conquests/Civ3Conquests.exe" --coverage "$out"/*.tsv \
	--json "$out/report.json" >"$out/report.txt"
sed -n '/^coverage of the sessions/,$p' "$out/report.txt"
exit
}
