#!/usr/bin/env bash
# Prints the identifier of the iPad that deploy-ipad.sh and run.sh --ipad use:
# IPAD (devicectl's or simctl's name or identifier) when set, else the one
# connected, paired iPad. With --sim, a booted iPad simulator, or the newest
# iPad Pro's, booted.
set -euo pipefail
if [[ -n ${IPAD:-} ]]; then
	echo "$IPAD"
	exit 0
fi
if [[ ${1:-} == --sim ]]; then
	device=$(xcrun simctl list devices booted | grep -m1 iPad | grep -oE '[0-9A-F-]{36}' || true)
	if [[ -z $device ]]; then
		device=$(xcrun simctl list devices available | grep 'iPad Pro' | tail -n 1 | grep -oE '[0-9A-F-]{36}' || true)
		[[ -n $device ]] || { echo "ipad-device.sh: no iPad simulator (add one in Xcode)" >&2 && exit 1; }
		xcrun simctl boot "$device" >&2
	fi
	# Its window, where Xcode has the Simulator app.
	open -b com.apple.iphonesimulator 2>/dev/null || true
	echo "$device"
	exit 0
fi
json=$(mktemp)
trap 'rm -f "$json"' EXIT
xcrun devicectl list devices --quiet --json-output "$json" >/dev/null
device=$(python3 -c 'import json, sys
devs = [d for d in json.load(open(sys.argv[1]))["result"]["devices"]
        if d["hardwareProperties"].get("deviceType") == "iPad" and d["connectionProperties"].get("pairingState") == "paired"
        and d["hardwareProperties"].get("reality") == "physical"]
print(devs[0]["hardwareProperties"]["udid"] if len(devs) == 1 else "")' "$json")
if [[ -z $device ]]; then
	echo "ipad-device.sh: connect one paired iPad, or name one with IPAD=<name or identifier>" >&2
	exit 1
fi
echo "$device"
