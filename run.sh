#!/usr/bin/env bash
# Builds the remaster if needed (in build/) and runs it against the checkout's
# game_gog/, GOG's installer extracted by tools/extract-gog.sh. The arguments
# are passed to the game.
#
# --ipad installs the iPad app on the connected iPad (deploy-ipad.sh) and runs
# it there with its output here; --ipad-sim does the same in Xcode's iPad
# simulator.
#
#   ./run.sh [game arguments]
#   ./run.sh --ipad|--ipad-sim
set -euo pipefail
cd "$(dirname "$0")"
game=$PWD/game_gog
build=build
if [[ ! -e $game ]]; then
	echo "run.sh: $game not found (run tools/extract-gog.sh)" >&2
	exit 1
fi
if [[ ! -x tools/.venv/bin/python ]]; then
	uv sync --project tools --frozen
fi

if [[ ${1:-} == --ipad || ${1:-} == --ipad-sim ]]; then
	sim= build=build-ipad
	[[ $1 == --ipad-sim ]] && sim=--sim build=build-ipad-sim
	IPAD=$(tools/ipad-device.sh $sim)
	export IPAD
	./deploy-ipad.sh $sim
	bundle_id=$(plutil -extract CFBundleIdentifier raw "$build/Civ3Remaster.app/Info.plist")
	if [[ $1 == --ipad ]]; then
		exec xcrun devicectl device process launch --console --terminate-existing --device "$IPAD" "$bundle_id"
	fi
	exec xcrun simctl launch --console-pty --terminate-running-process "$IPAD" "$bundle_id"
fi

if [[ ! -f $build/build.ninja ]] || ! grep -qxF "CIV3_DIR:PATH=$game" "$build/CMakeCache.txt"; then
	cmake -S . -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCIV3_DIR="$game"
fi
ninja -C "$build"
exec env CIV3_DIR="$game" "./$build/Civ3Remaster" "$@"
