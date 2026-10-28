#!/usr/bin/env bash
# Builds the iPad app with game_gog/ (in build-ipad/) and installs it on the
# connected iPad, without running it: start it from the home screen.
# --sim installs it in Xcode's iPad simulator (build-ipad-sim/) instead. IPAD
# names the device or simulator when there are several (devicectl's or
# simctl's name or identifier). run.sh --ipad does this, then runs it.
#
#   ./deploy-ipad.sh [--sim]
set -euo pipefail
cd "$(dirname "$0")"
game=$PWD/game_gog
if [[ ! -e $game ]]; then
	echo "deploy-ipad.sh: $game not found (run tools/extract-gog.sh)" >&2
	exit 1
fi
if [[ ! -x tools/.venv/bin/python ]]; then
	uv sync --project tools --frozen
fi
preset=ipad build=build-ipad
[[ ${1:-} == --sim ]] && preset=ipad-simulator build=build-ipad-sim
# Before the build, so a missing iPad doesn't wait for one.
device=$(tools/ipad-device.sh "$@")
if [[ ! -f $build/build.ninja ]] || ! grep -qxF "CIV3_DIR:PATH=$game" "$build/CMakeCache.txt"; then
	cmake --preset "$preset" -DCIV3_DIR="$game"
fi
ninja -C "$build" app
if [[ ${1:-} == --sim ]]; then
	xcrun simctl install "$device" "$build/Civ3Remaster.app"
else
	xcrun devicectl device install app --device "$device" "$build/Civ3Remaster.app"
fi
