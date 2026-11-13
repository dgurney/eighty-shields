#!/usr/bin/env bash
# Prints the identifier of the iPhone or iPad that deploy-ios.sh and run.sh
# --ios use: IOS_DEVICE (devicectl's or simctl's name or identifier) when set,
# else the one connected, paired device. With --sim, IOS_DEVICE's simulator,
# booted; else a booted iPhone or iPad simulator, or the newest iPad Pro's,
# booted.
set -euo pipefail
if [[ ${1:-} == --sim ]]; then
	# A booted one first among IOS_DEVICE's, since simulators of several
	# runtimes can share a name.
	device=$(xcrun simctl list devices available -j | python3 -c 'import json, sys
want = sys.argv[1]
devs = [d for ds in json.load(sys.stdin)["devices"].values() for d in ds]
if want:
    devs = [d for d in devs if want in (d["name"], d["udid"])]
else:
    booted = [d for d in devs if d["state"] == "Booted" and d["name"].startswith(("iPhone", "iPad"))]
    devs = booted or [d for d in devs if d["name"].startswith("iPad Pro")][-1:]
devs.sort(key=lambda d: d["state"] != "Booted")
if devs:
    print(devs[0]["udid"], devs[0]["state"])' "${IOS_DEVICE:-}")
	if [[ -z $device ]]; then
		echo "ios-device.sh: no simulator${IOS_DEVICE:+ named $IOS_DEVICE} (add one in Xcode)" >&2
		exit 1
	fi
	read -r device state <<<"$device"
	[[ $state == Booted ]] || xcrun simctl boot "$device" >&2
	# Its window, where Xcode has the Simulator app.
	open -b com.apple.iphonesimulator 2>/dev/null || true
	echo "$device"
	exit 0
fi
if [[ -n ${IOS_DEVICE:-} ]]; then
	echo "$IOS_DEVICE"
	exit 0
fi
json=$(mktemp)
trap 'rm -f "$json"' EXIT
xcrun devicectl list devices --quiet --json-output "$json" >/dev/null
device=$(python3 -c 'import json, sys
devs = [d for d in json.load(open(sys.argv[1]))["result"]["devices"]
        if d["hardwareProperties"].get("deviceType") in ("iPhone", "iPad")
        and d["connectionProperties"].get("pairingState") == "paired"
        and d["hardwareProperties"].get("reality") == "physical"]
print(devs[0]["hardwareProperties"]["udid"] if len(devs) == 1 else "")' "$json")
if [[ -z $device ]]; then
	echo "ios-device.sh: connect one paired iPhone or iPad, or name one with IOS_DEVICE=<name or identifier>" >&2
	exit 1
fi
echo "$device"
