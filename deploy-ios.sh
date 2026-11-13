#!/usr/bin/env bash
# Builds the iOS app with game_gog/ (in build-ios/) and installs it on the
# connected iPhone or iPad, without running it: start it from the home screen.
# --sim installs it in one of Xcode's simulators (build-ios-sim/) instead.
# IOS_DEVICE names the device or simulator (devicectl's or simctl's name or
# identifier, tools/ios-device.sh). run.sh --ios does this, then runs it.
#
#   ./deploy-ios.sh [--sim]
set -euo pipefail
cd "$(dirname "$0")"
game=$PWD/game_gog
if [[ ! -e $game ]]; then
	echo "deploy-ios.sh: $game not found (run tools/extract-gog.sh)" >&2
	exit 1
fi
preset=ios build=build-ios
[[ ${1:-} == --sim ]] && preset=ios-simulator build=build-ios-sim
# Before the build, so a missing device doesn't wait for one.
device=$(tools/ios-device.sh "$@")
if [[ ! -f $build/build.ninja ]] || ! grep -qxF "CIV3_DIR:PATH=$game" "$build/CMakeCache.txt"; then
	cmake --preset "$preset" -DCIV3_DIR="$game"
fi
# The device's, so that the app is signed with a profile that has it.
[[ ${1:-} == --sim ]] || export IOS_DEVICE=$device
ninja -C "$build" app
if [[ ${1:-} == --sim ]]; then
	xcrun simctl install "$device" "$build/Civ3Remaster.app"
else
	xcrun devicectl device install app --device "$device" "$build/Civ3Remaster.app"
fi
