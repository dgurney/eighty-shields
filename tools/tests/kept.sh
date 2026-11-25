#!/usr/bin/env bash
# Writes tools/tester/data/kept.toml, what each hand-written
# function keeps of the original's frame and registers, from the stack
# audit's runs (docs/re/stack.md): brings the audit build up to date, runs
# `golden audit` on it (which gives the logs it kept of each session whose build,
# definition and the rest it depends on are unchanged: all of them after a
# new hand-written function, the audit build having no overrides, all but
# the new one after a session or a save added) and then
# `recomp audit --kept` over the logs. All of it runs under the machine's lock
# for heavy work (tools/tests/heavy.sh), the build too.
#
#   tools/tests/kept.sh [<audit build>]
#   tools/tests/kept.sh --check
#
# By default build-audit, configured with -DCIV3_STACK_AUDIT=ON
# -DCIV3_OVERRIDES=OFF; it plays the install it was configured with
# (CIV3_DIR).
#
# The file is sealed (recomp sealed, tools/tester/crates/recomp/src/seal.rs):
# it holds the digest of its content, the game the audit played and each
# session's definition then, and ctest and every tester run fail on a file
# that this did not write. Never edit it by hand. --check checks the seal
# without running the audit, and says which sessions it is stale for (added,
# changed or gone since), which it does not fail on. Git merges two branches'
# with `recomp merge3` (tools/hooks/merge-driver), entry by entry, and leaves
# it in conflict only where both changed one entry differently: then take one
# side and run this.
# Bash reads a script as it runs it: as one command, this one is read
# whole first, so that editing it during a run does not change the run.
{
set -euo pipefail

repo=$(cd "$(dirname "$0")/../.." && pwd)
if [[ ${1:-} == --check ]]; then
	exec "$repo/tools/tests/recomp.sh" sealed "$repo/tools/tester/data/kept.toml"
fi
# Under the lock, the build too, which runs this again with the same
# arguments: before they are parsed.
civ3r_writes=("${1:-build-audit}")
source "$repo/tools/tests/heavy.sh"
if (($# > 1)); then
	echo "usage: $0 [<audit build>]" >&2
	exit 2
fi
build=${1:-build-audit}
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

cached() { sed -n "s/^$2:[A-Z]*=//p" "$1/CMakeCache.txt"; }

ninja -C "$build" -j "$civ3r_jobs"
game=$(cached "$build" CIV3_DIR)
if ! CIV3_DIR=$game "$repo/tools/tests/tool.sh" golden audit "$build" "$work/logs" >"$work/audit.txt" 2>&1; then
	cat "$work/audit.txt" >&2
	echo "kept.sh: the stack audit of $build failed" >&2
	exit 1
fi
grep -v '^golden: ' "$work/audit.txt" | sed "s|^|$build: |"
"$repo/tools/tests/recomp.sh" audit "$game/Conquests/Civ3Conquests.exe" "$work/logs" \
	--kept "$repo/tools/tester/data/kept.toml"
exit
}
