#!/usr/bin/env bash
# Builds the remaster if needed (cargo's release build, in target/release/)
# and runs it against the checkout's game_gog/, GOG's installer extracted by
# tools/extract-gog.sh. The arguments are passed to the game.
#
# --release builds and runs the release build that players get, without the
# debug overlay, but with thin LTO (cargo's release-thin profile) in
# target/release-thin/, which builds much faster than their fat LTO for a few
# percent of its speed.
#
# --ios installs the iOS app on the connected iPhone or iPad (deploy-ios.sh)
# and runs it there with its output here; --ios-sim does the same in one of
# Xcode's simulators (IOS_DEVICE picks which, tools/ios-device.sh). With
# --release, it is the same thin LTO build (deploy-ios.sh --thin).
#
# --web builds the web bundle and opens it in your default browser.
#
#   ./run.sh [--release] [game arguments]
#   ./run.sh [--release] --ios|--ios-sim
#   ./run.sh --web
#
# The build runs under the machine's lock for heavy work
# (tools/tests/heavy-build.sh), and waits while a heavy run holds it; the game
# doesn't.
set -euo pipefail
cd "$(dirname "$0")"
repo=$PWD
source tools/tests/heavy-build.sh
game=$PWD/game_gog
target=${CARGO_TARGET_DIR:-target}
if [[ ${1:-} != --web && ! -e $game ]]; then
	echo "run.sh: $game not found (run tools/extract-gog.sh)" >&2
	exit 1
fi
if [[ -e .git ]]; then
	tools/hooks/install.sh --quiet
fi

if [[ ${1:-} == --web ]]; then
	if [[ $# -ne 1 ]]; then
		echo "run.sh: --web takes no other arguments (usage: ./run.sh --web)" >&2
		exit 1
	fi
	exec python3 tools/bundle-web.py --run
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
	sim= triple=aarch64-apple-ios profile=release
	[[ $ios == --ios-sim ]] && sim=--sim triple+=-sim
	thin=
	[[ -n $release ]] && profile=release-thin thin=--thin
	IOS_DEVICE=$(tools/ios-device.sh $sim)
	export IOS_DEVICE
	./deploy-ios.sh $thin $sim
	bundle_id=$(plutil -extract CFBundleIdentifier raw "$target/$triple/$profile/EightyShields.app/Info.plist")
	if [[ $ios == --ios ]]; then
		exec xcrun devicectl device process launch --console --terminate-existing --device "$IOS_DEVICE" "$bundle_id"
	fi
	exec xcrun simctl launch --console-pty --terminate-running-process "$IOS_DEVICE" "$bundle_id"
fi

if [[ ${1:-} == --release ]]; then
	shift
	heavy_cargo build --profile release-thin --no-default-features --locked -p civ3-main
	exec env CIV3_DIR="$game" "$target/release-thin/EightyShields" "$@"
fi
heavy_cargo build --release --locked -p civ3-main -p civ3-mcp-proxy
exec env CIV3_DIR="$game" "$target/release/EightyShields" "$@"
