#!/usr/bin/env bash
# Prints the identifier of the iPhone or iPad that deploy-ios.sh and run.sh
# --ios use: IOS_DEVICE's (devicectl's or simctl's name or identifier) when
# set, else the one connected, paired device's. With --sim, IOS_DEVICE's simulator,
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
json=$(mktemp)
trap 'rm -f "$json"' EXIT
xcrun devicectl list devices --quiet --json-output "$json" >/dev/null
# Of the paired devices that can be reached (IOS_DEVICE's, if set), the one
# with a connection, else the one on a cable. Devices stay paired when away,
# and one can be listed twice, its record from before it was last connected
# kept beside it. The identifier even for a name, which bundle-ios.sh looks
# for in the provisioning profile.
device=$(python3 -c 'import json, sys
want = sys.argv[2]
devs = [d for d in json.load(open(sys.argv[1]))["result"]["devices"]
        if d["hardwareProperties"].get("deviceType") in ("iPhone", "iPad")
        and d["hardwareProperties"].get("reality") == "physical"
        and d["connectionProperties"].get("pairingState") == "paired"
        and d["connectionProperties"].get("transportType")
        and want in ("", d["deviceProperties"]["name"], d["hardwareProperties"]["udid"])]
for pick in (lambda d: d["connectionProperties"].get("tunnelState") == "connected",
             lambda d: d["connectionProperties"]["transportType"] == "wired", lambda d: True):
    if len(found := [d for d in devs if pick(d)]) == 1:
        print(found[0]["hardwareProperties"]["udid"])
        break
else:
    names = ", ".join(d["deviceProperties"]["name"] for d in devs) or "none"
    if want:
        print(f"ios-device.sh: no reachable, paired device named {want}", file=sys.stderr)
    else:
        print(f"ios-device.sh: connect one paired iPhone or iPad (reachable: {names}), or name one with IOS_DEVICE=<name or identifier>", file=sys.stderr)' "$json" "${IOS_DEVICE:-}")
[[ -n $device ]] || exit 1
echo "$device"
