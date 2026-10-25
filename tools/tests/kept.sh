#!/usr/bin/env bash
# Writes tools/recomp/data/kept.json, what each hand-written function keeps
# of the original's frame and registers, from the stack audit's runs
# (docs/re/stack.md): brings both releases' audit builds up to date, runs
# stack-audit.sh on each (which gives the logs it kept of each session
# whose build, definition and the rest it depends on are unchanged: all of
# them after a new hand-written function, the audit builds having no
# overrides, all but the new one after a session or a save added) and then
# `python -m recomp audit --kept` over the logs.
#
#   tools/tests/kept.sh [<Steam audit build> <GOG audit build>]
#
# By default build-audit-steam and build-audit-gog, configured with
# -DCIV3_STACK_AUDIT=ON -DCIV3_OVERRIDES=OFF; each plays the install it was
# configured with (CIV3_DIR).
# Bash reads a script as it runs it: as one command, this one is read
# whole first, so that editing it during a run does not change the run.
{
set -euo pipefail

repo=$(cd "$(dirname "$0")/../.." && pwd)
(($# == 0)) && set -- build-audit-steam build-audit-gog
if (($# != 2)); then
	echo "usage: $0 [<Steam audit build> <GOG audit build>]" >&2
	exit 2
fi
builds=("$@")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

cached() { sed -n "s/^$2:[A-Z]*=//p" "$1/CMakeCache.txt"; }

for b in "${builds[@]}"; do
	ninja -C "$b"
done
pids=()
for k in "${!builds[@]}"; do
	CIV3_DIR=$(cached "${builds[k]}" CIV3_DIR) "$repo/tools/tests/stack-audit.sh" "${builds[k]}" "$work/$k" \
		>"$work/$k.txt" 2>&1 &
	pids+=($!)
done
for k in "${!builds[@]}"; do
	if ! wait "${pids[k]}"; then
		cat "$work/$k.txt" >&2
		echo "kept.sh: the stack audit of ${builds[k]} failed" >&2
		exit 1
	fi
	grep -v '^golden: ' "$work/$k.txt" | sed "s|^|${builds[k]}: |"
done
args=()
for k in "${!builds[@]}"; do
	args+=(--release "$(cached "${builds[k]}" CIV3_DIR)/Conquests/Civ3Conquests.exe" "$work/$k")
done
cd "$repo/tools"
.venv/bin/python -m recomp audit "${args[@]}" --kept recomp/data/kept.json
exit
}
