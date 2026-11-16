#!/usr/bin/env bash
# Checks the subsystems' `done` and `rest` in tools/tester/data/areas.toml and
# jgl.dll's parts' in tools/tester/data/jgl-areas.toml (docs/ARCHITECTURE.md,
# "Levels of hand-written code"): `recomp report --check` of each module,
# which fails on a done subsystem that still has recompiled functions, and then
# that every `rest` issue is still open, so that closing one without updating
# the areas file is caught. Needs gh and the network, so ctest runs only the
# first half.
#   tools/tests/areas-issues.sh
# Needs CIV3_DIR: the install to read Civ3Conquests.exe and jgl.dll from.
set -euo pipefail
: "${CIV3_DIR:?set CIV3_DIR to the Civilization III Complete install}"
repo=$(cd "$(dirname "$0")/../.." && pwd)
rest=
for module in Civ3Conquests.exe jgl.dll; do
	line=$("$repo/tools/tests/recomp.sh" report "$CIV3_DIR/Conquests/$module" --check)
	rest+=" ${line#rest: }"
done
rest=$(tr ' ' '\n' <<<"$rest" | sort -nu | tr '\n' ' ')
closed=()
for n in $rest; do
	state=$(cd "$repo" && gh issue view "$n" --json state --jq .state)
	if [[ $state != OPEN ]]; then
		closed+=("#$n")
	fi
done
if ((${#closed[@]} != 0)); then
	echo "areas-issues.sh: the areas files' rest names issues that are not open: ${closed[*]}" >&2
	exit 1
fi
echo "areas-issues.sh: every rest issue is open ($(wc -w <<<"$rest") issues)"
