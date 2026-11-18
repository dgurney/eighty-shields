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
	device=$(xcrun simctl list devices available -j | jq -r --arg want "${IOS_DEVICE:-}" '
		[.devices[][]] as $all
		| if $want != "" then [$all[] | select(.name == $want or .udid == $want)]
		  else [$all[] | select(.state == "Booted" and (.name | startswith("iPhone") or startswith("iPad")))]
			| if length > 0 then . else [$all[] | select(.name | startswith("iPad Pro"))][-1:] end
		  end
		| sort_by(.state != "Booted") | first // empty | "\(.udid) \(.state)"')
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
picked=$(jq -r --arg want "${IOS_DEVICE:-}" '
	[.result.devices[]
		| select((.hardwareProperties.deviceType == "iPhone" or .hardwareProperties.deviceType == "iPad")
			and .hardwareProperties.reality == "physical"
			and .connectionProperties.pairingState == "paired"
			and .connectionProperties.transportType
			and ($want == "" or $want == .deviceProperties.name or $want == .hardwareProperties.udid))] as $devs
	| [first(([$devs[] | select(.connectionProperties.tunnelState == "connected")],
		[$devs[] | select(.connectionProperties.transportType == "wired")],
		$devs) | select(length == 1))]
	| if length == 1 then "found \(.[0][0].hardwareProperties.udid)"
	  else "none \([$devs[].deviceProperties.name] | join(", "))" end' "$json")
if [[ $picked != found\ * ]]; then
	if [[ -n ${IOS_DEVICE:-} ]]; then
		echo "ios-device.sh: no reachable, paired device named $IOS_DEVICE" >&2
	else
		names=${picked#none }
		echo "ios-device.sh: connect one paired iPhone or iPad (reachable: ${names:-none}), or name one with IOS_DEVICE=<name or identifier>" >&2
	fi
	exit 1
fi
echo "${picked#found }"
