#!/usr/bin/env bash
# Builds the remaster if needed (in build/) and runs it against the checkout's
# game_gog/, GOG's installer extracted by tools/extract-gog.sh. The arguments
# are passed to the game.
#
# --release builds and runs the faster release (tools/build-release.sh) in
# build-release/, which it makes once; later runs rebuild it with the same
# profile.
#
# --ios installs the iOS app on the connected iPhone or iPad (deploy-ios.sh)
# and runs it there with its output here; --ios-sim does the same in one of
# Xcode's simulators (IOS_DEVICE picks which, tools/ios-device.sh).
#
#   ./run.sh [--release] [game arguments]
#   ./run.sh --ios|--ios-sim
set -euo pipefail
cd "$(dirname "$0")"
game=$PWD/game_gog
build=build
if [[ ! -e $game ]]; then
	echo "run.sh: $game not found (run tools/extract-gog.sh)" >&2
	exit 1
fi

if [[ ${1:-} == --ios || ${1:-} == --ios-sim ]]; then
	sim= build=build-ios
	[[ $1 == --ios-sim ]] && sim=--sim build=build-ios-sim
	IOS_DEVICE=$(tools/ios-device.sh $sim)
	export IOS_DEVICE
	./deploy-ios.sh $sim
	bundle_id=$(plutil -extract CFBundleIdentifier raw "$build/Civ3Remaster.app/Info.plist")
	if [[ $1 == --ios ]]; then
		exec xcrun devicectl device process launch --console --terminate-existing --device "$IOS_DEVICE" "$bundle_id"
	fi
	exec xcrun simctl launch --console-pty --terminate-running-process "$IOS_DEVICE" "$bundle_id"
fi

if [[ ${1:-} == --release ]]; then
	shift
	build=build-release
	if [[ ! -x $build/Civ3Remaster ]] || ! grep -qxF "CIV3_DIR:PATH=$game" "$build/CMakeCache.txt"; then
		CIV3_DIR=$game tools/build-release.sh "$build"
	fi
	ninja -C "$build" Civ3Remaster
	exec env CIV3_DIR="$game" "./$build/Civ3Remaster" "$@"
fi

if [[ ! -f $build/build.ninja ]] || ! grep -qxF "CIV3_DIR:PATH=$game" "$build/CMakeCache.txt"; then
	cmake -S . -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCIV3_DIR="$game"
fi
ninja -C "$build"
exec env CIV3_DIR="$game" "./$build/Civ3Remaster" "$@"
