#!/usr/bin/env bash
# Checks that the hand-written functions change nothing the golden master
# sees: brings each pair of builds of a release, one with overrides and one
# without (-DCIV3_OVERRIDES=OFF), up to date, runs golden.sh on all of them
# at once, and compares each pair's hashes and saved games
# (docs/ARCHITECTURE.md, "Hand-written functions").
#
#   tools/tests/golden-check.sh [<build with overrides> <build without>]...
#
# By default the pairs are build and build-off-steam, build-gog and
# build-off-gog. Each build plays the install it was configured with
# (CIV3_DIR). Exits 1 if a pair differs or a session failed.
set -euo pipefail

repo=$(cd "$(dirname "$0")/../.." && pwd)
(($# == 0)) && set -- build build-off-steam build-gog build-off-gog
if (($# % 2)); then
	echo "usage: $0 [<build with overrides> <build without>]..." >&2
	exit 2
fi
builds=("$@")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

cached() { sed -n "s/^$2:[A-Z]*=//p" "$1/CMakeCache.txt"; }

for ((k = 0; k < $#; k += 2)); do
	on=${builds[k]} off=${builds[k + 1]}
	if [[ $(cached "$on" CIV3_OVERRIDES) == OFF || $(cached "$off" CIV3_OVERRIDES) != OFF ]]; then
		echo "golden-check.sh: $on must have overrides and $off not (-DCIV3_OVERRIDES=OFF)" >&2
		exit 2
	fi
	if [[ $(cached "$on" CIV3_DIR) != "$(cached "$off" CIV3_DIR)" ]]; then
		echo "golden-check.sh: $on and $off are builds of different installs" >&2
		exit 2
	fi
done

# One at a time, as each uses every CPU. A build without overrides is up to
# date unless the recompiler or its metadata changed.
for b in "${builds[@]}"; do
	ninja -C "$b"
done

pids=()
for k in "${!builds[@]}"; do
	CIV3_DIR=$(cached "${builds[k]}" CIV3_DIR) "$repo/tools/tests/golden.sh" "${builds[k]}" "$work/$k" \
		>"$work/$k.txt" 2>"$work/$k.err" &
	pids+=($!)
done
failed=0
for k in "${!builds[@]}"; do
	if ! wait "${pids[k]}"; then
		cat "$work/$k.err" >&2
		echo "golden-check.sh: golden.sh failed for ${builds[k]}" >&2
		failed=1
	fi
done
((failed)) && exit 1

for ((k = 0; k < $#; k += 2)); do
	on=${builds[k]} off=${builds[k + 1]}
	if diff -u --label "$off" --label "$on" "$work/$((k + 1)).txt" "$work/$k.txt"; then
		echo "$on and $off: same hashes and saves ($(grep -c . "$work/$k.txt") lines)"
		continue
	fi
	failed=1
	for save in "$work/$k"/*.SAV; do
		name=${save##*/}
		if ! cmp -s "$save" "$work/$((k + 1))/$name"; then
			echo "$name differs:"
			python3 "$repo/tools/tests/savediff.py" "$work/$((k + 1))/$name" "$save" || (($? == 1))
		fi
	done
done
exit $failed
