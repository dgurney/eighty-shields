#!/usr/bin/env bash
# Writes tools/recomp/data/kept.json and kept.toml, what each hand-written
# function keeps of the original's frame and registers, from the stack
# audit's runs (docs/re/stack.md): brings the audit build up to date, runs stack-audit.sh
# on it (which gives the logs it kept of each session whose build,
# definition and the rest it depends on are unchanged: all of them after a
# new hand-written function, the audit build having no overrides, all but
# the new one after a session or a save added) and then
# `recomp audit --kept` over the logs. The Python tester's kept.json follows it
# (tools/recomp/python_data.py).
#
#   tools/tests/kept.sh [<audit build>]
#
# By default build-audit, configured with -DCIV3_STACK_AUDIT=ON
# -DCIV3_OVERRIDES=OFF; it plays the install it was configured with
# (CIV3_DIR).
# Bash reads a script as it runs it: as one command, this one is read
# whole first, so that editing it during a run does not change the run.
{
set -euo pipefail

repo=$(cd "$(dirname "$0")/../.." && pwd)
if (($# > 1)); then
	echo "usage: $0 [<audit build>]" >&2
	exit 2
fi
build=${1:-build-audit}
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

cached() { sed -n "s/^$2:[A-Z]*=//p" "$1/CMakeCache.txt"; }

ninja -C "$build"
game=$(cached "$build" CIV3_DIR)
if ! CIV3_DIR=$game "$repo/tools/tests/stack-audit.sh" "$build" "$work/logs" >"$work/audit.txt" 2>&1; then
	cat "$work/audit.txt" >&2
	echo "kept.sh: the stack audit of $build failed" >&2
	exit 1
fi
grep -v '^golden: ' "$work/audit.txt" | sed "s|^|$build: |"
"$repo/tools/tests/recomp.sh" audit "$game/Conquests/Civ3Conquests.exe" "$work/logs" \
	--kept "$repo/tools/recomp/data/kept.toml"
python3 "$repo/tools/recomp/python_data.py"
exit
}
