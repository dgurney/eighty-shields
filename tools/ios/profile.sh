#!/usr/bin/env bash
# Has Xcode register the iOS app's bundle identifier with a team and make
# its development provisioning profile, for the devices registered with the team, by building
# a stand-in app (CMakeLists.txt) with automatic signing. Xcode must be signed
# in to the team's Apple ID. tools/bundle-ios.sh runs this when it finds no
# profile.
#
# With a device's identifier, it builds for that device, which registers it
# with the team if it isn't yet; the device must be connected.
#
#   tools/ios/profile.sh <team> <bundle identifier> <scratch directory> [device]
set -euo pipefail
if [[ $# -lt 3 || $# -gt 4 ]]; then
	sed -n '11s/^# //p' "$0" >&2
	exit 2
fi
here=$(cd "$(dirname "$0")" && pwd -P)
destination=generic/platform=iOS
[[ $# -eq 4 ]] && destination="platform=iOS,id=$4"
# A scheme, without which xcodebuild ignores the destination.
cmake -S "$here" -B "$3" -G Xcode -DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_DEPLOYMENT_TARGET=17.0 \
	-DCMAKE_XCODE_GENERATE_SCHEME=ON -DTEAM="$1" -DBUNDLE_ID="$2" >/dev/null
xcodebuild -project "$3/civ3remaster_profile.xcodeproj" -scheme Civ3Remaster -configuration Debug \
	-destination "$destination" -allowProvisioningUpdates -allowProvisioningDeviceRegistration build >"$3/xcodebuild.log" 2>&1 || {
	tail -n 30 "$3/xcodebuild.log" >&2
	exit 1
}
