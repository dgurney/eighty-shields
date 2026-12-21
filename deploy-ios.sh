#!/usr/bin/env bash
# Builds the iOS app with game_gog/ and installs it on the connected iPhone or
# iPad, without running it: start it from the home screen. --sim installs it
# in one of Xcode's simulators instead. --release builds the faster release
# build that players get (cargo's release-lto profile, without the debug
# overlay); --thin builds it with thin LTO instead (cargo's release-thin
# profile), which builds much faster for a few percent of its speed. The app
# is target/<target>/<profile>/EightyShields.app, made and signed by
# tools/bundle-ios.sh. IOS_DEVICE names the device or simulator (devicectl's
# or simctl's name or identifier, tools/ios-device.sh). run.sh --ios does
# this, then runs it.
#
#   ./deploy-ios.sh [--release | --thin] [--sim]
#
# The build runs under the machine's lock for heavy work
# (tools/tests/heavy-build.sh). SDL3 is built from source for iOS
# (sdl3-sys), which takes CMake.
set -euo pipefail
cd "$(dirname "$0")"
repo=$PWD
source tools/tests/heavy-build.sh
game=$PWD/game_gog
if [[ ! -e $game ]]; then
	echo "deploy-ios.sh: $game not found (run tools/extract-gog.sh)" >&2
	exit 1
fi
sim= profile=release features=()
for arg; do
	case $arg in
	--sim) sim=--sim ;;
	--release) profile=release-lto features=(--no-default-features) ;;
	--thin) profile=release-thin features=(--no-default-features) ;;
	*)
		echo "deploy-ios.sh: unknown argument $arg (usage: ./deploy-ios.sh [--release | --thin] [--sim])" >&2
		exit 1
		;;
	esac
done
triple=aarch64-apple-ios
[[ -n $sim ]] && triple+=-sim
# Before the build, so a missing device doesn't wait for one.
device=$(tools/ios-device.sh $sim)
heavy_cargo build --locked --target "$triple" --profile "$profile" ${features[@]+"${features[@]}"} -p civ3-main
dir=${CARGO_TARGET_DIR:-target}/$triple/$profile
if [[ -z $sim ]]; then
	# The signing profile must include this device.
	export IOS_DEVICE=$device
	# Over SSH, codesign can't show the Keychain unlock dialog.
	if [[ -n ${SSH_CONNECTION:-} && -t 0 ]]; then
		security unlock-keychain "$HOME/Library/Keychains/login.keychain-db"
	fi
fi
tools/bundle-ios.sh "$dir/EightyShields" "$game" "$dir/EightyShields.app"
if [[ -n $sim ]]; then
	xcrun simctl install "$device" "$dir/EightyShields.app"
else
	xcrun devicectl device install app --device "$device" "$dir/EightyShields.app"
fi
