#!/usr/bin/env bash
# Builds the remaster if needed (in build/) and runs it against the checkout's
# game_gog/, GOG's installer extracted by tools/extract-gog.sh. The arguments
# are passed to the game.
#
# --release builds and runs the faster release build (CIV3_RELEASE,
# CMakeLists.txt) in build-release/.
#
# --ios installs the iOS app on the connected iPhone or iPad (deploy-ios.sh)
# and runs it there with its output here; --ios-sim does the same in one of
# Xcode's simulators (IOS_DEVICE picks which, tools/ios-device.sh). With
# --release, it is the release build (deploy-ios.sh --release).
#
#   ./run.sh [--release] [game arguments]
#   ./run.sh [--release] --ios|--ios-sim
#
# The build runs under the machine's lock for heavy work
# (tools/tests/heavy-build.sh), and waits while a heavy run holds it; the game
# doesn't.
set -euo pipefail
cd "$(dirname "$0")"
repo=$PWD
source tools/tests/heavy-build.sh
game=$PWD/game_gog
build=build
if [[ ! -e $game ]]; then
	echo "run.sh: $game not found (run tools/extract-gog.sh)" >&2
	exit 1
fi

ios= release=
for arg; do
	case $arg in
	--ios | --ios-sim) ios=$arg ;;
	--release) release=--release ;;
	*) break ;;
	esac
done
if [[ -n $ios ]]; then
	if [[ $# -gt 2 || ($# -eq 2 && -z $release) ]]; then
		echo "run.sh: --ios and --ios-sim take no game arguments (usage: ./run.sh [--release] --ios|--ios-sim)" >&2
		exit 1
	fi
	sim= build=build-ios
	[[ $ios == --ios-sim ]] && sim=--sim build=build-ios-sim
	[[ -n $release ]] && build+=-release
	IOS_DEVICE=$(tools/ios-device.sh $sim)
	export IOS_DEVICE
	./deploy-ios.sh $release $sim
	bundle_id=$(plutil -extract CFBundleIdentifier raw "$build/Civ3Remaster.app/Info.plist")
	if [[ $ios == --ios ]]; then
		exec xcrun devicectl device process launch --console --terminate-existing --device "$IOS_DEVICE" "$bundle_id"
	fi
	exec xcrun simctl launch --console-pty --terminate-running-process "$IOS_DEVICE" "$bundle_id"
fi

if [[ ${1:-} == --release ]]; then
	shift
	build=build-release
	if [[ ! -f $build/build.ninja ]] || ! grep -qxF "CIV3_DIR:PATH=$game" "$build/CMakeCache.txt"; then
		heavy_configure "$build" -S . -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCIV3_RELEASE=ON -DCIV3_DIR="$game"
	fi
	heavy_ninja "$build" Civ3Remaster
	exec env CIV3_DIR="$game" "./$build/Civ3Remaster" "$@"
fi

if [[ ! -f $build/build.ninja ]] || ! grep -qxF "CIV3_DIR:PATH=$game" "$build/CMakeCache.txt"; then
	heavy_configure "$build" -S . -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCIV3_DIR="$game"
fi
heavy_ninja "$build"
exec env CIV3_DIR="$game" "./$build/Civ3Remaster" "$@"
