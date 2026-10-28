#!/usr/bin/env bash
# Builds the remaster if needed and runs it against one of the checkout's
# installs: game_steam/ (a link to Steam's Civ3 Complete, built in build/) or
# game_gog/ (GOG's installer extracted by tools/extract-gog.sh, built in
# build-gog/). --steam or --gog picks one; without either, game_steam/ is used
# if it exists. Other arguments are passed to the game.
#
# --ipad builds the iPad app with game_gog/ (in build-ipad/), installs it on
# the connected iPad and runs it there with its output here; --ipad-sim does
# the same in Xcode's iPad simulator (build-ipad-sim/). IPAD names the device
# or simulator when there are several (devicectl's or simctl's name or
# identifier).
#
#   ./run.sh [--steam|--gog] [game arguments]
#   ./run.sh --ipad|--ipad-sim
set -euo pipefail
cd "$(dirname "$0")"
case ${1:-} in
--steam) release=steam && shift ;;
--gog) release=gog && shift ;;
--ipad | --ipad-sim) release=gog ;;
*) [[ -e game_steam || ! -e game_gog ]] && release=steam || release=gog ;;
esac
game=$PWD/game_$release
build=build
[[ $release == gog ]] && build=build-gog
if [[ ! -e $game ]]; then
	echo "run.sh: $game not found (link the Steam install there, or run tools/extract-gog.sh)" >&2
	exit 1
fi
if [[ ! -x tools/.venv/bin/python ]]; then
	uv sync --project tools --frozen
fi

if [[ ${1:-} == --ipad || ${1:-} == --ipad-sim ]]; then
	preset=ipad build=build-ipad
	[[ $1 == --ipad-sim ]] && preset=ipad-simulator build=build-ipad-sim
	if [[ ! -f $build/build.ninja ]] || ! grep -qxF "CIV3_DIR:PATH=$game" "$build/CMakeCache.txt"; then
		cmake --preset "$preset" -DCIV3_DIR="$game"
	fi
	ninja -C "$build" app
	bundle_id=$(plutil -extract CFBundleIdentifier raw "$build/Civ3Remaster.app/Info.plist")
	if [[ $1 == --ipad ]]; then
		device=${IPAD:-}
		if [[ -z $device ]]; then
			devicectl_json=$(mktemp)
			trap 'rm -f "$devicectl_json"' EXIT
			xcrun devicectl list devices --quiet --json-output "$devicectl_json" >/dev/null
			device=$(python3 -c 'import json, sys
devs = [d for d in json.load(open(sys.argv[1]))["result"]["devices"]
        if d["hardwareProperties"].get("deviceType") == "iPad" and d["connectionProperties"].get("pairingState") == "paired"
        and d["hardwareProperties"].get("reality") == "physical"]
print(devs[0]["hardwareProperties"]["udid"] if len(devs) == 1 else "")' "$devicectl_json")
			if [[ -z $device ]]; then
				echo "run.sh: connect one paired iPad, or name one with IPAD=<name or identifier>" >&2
				exit 1
			fi
		fi
		xcrun devicectl device install app --device "$device" "$build/Civ3Remaster.app"
		exec xcrun devicectl device process launch --console --terminate-existing --device "$device" "$bundle_id"
	fi
	device=${IPAD:-}
	if [[ -z $device ]]; then
		# A booted iPad simulator, or the newest iPad Pro's, booted.
		device=$(xcrun simctl list devices booted | grep -m1 iPad | grep -oE '[0-9A-F-]{36}' || true)
		if [[ -z $device ]]; then
			device=$(xcrun simctl list devices available | grep 'iPad Pro' | tail -n 1 | grep -oE '[0-9A-F-]{36}' || true)
			[[ -n $device ]] || { echo "run.sh: no iPad simulator (add one in Xcode)" >&2 && exit 1; }
			xcrun simctl boot "$device"
		fi
		# Its window, where Xcode has the Simulator app.
		open -b com.apple.iphonesimulator 2>/dev/null || true
	fi
	xcrun simctl install "$device" "$build/Civ3Remaster.app"
	exec xcrun simctl launch --console-pty --terminate-running-process "$device" "$bundle_id"
fi

if [[ ! -f $build/build.ninja ]] || ! grep -qxF "CIV3_DIR:PATH=$game" "$build/CMakeCache.txt"; then
	cmake -S . -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCIV3_DIR="$game"
fi
ninja -C "$build"
exec env CIV3_DIR="$game" "./$build/Civ3Remaster" "$@"
