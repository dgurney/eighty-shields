#!/usr/bin/env bash
# Has Xcode register the iPad app's bundle identifier with a team and make
# its development provisioning profile, for the devices registered with the team, by building
# a stand-in app (CMakeLists.txt) with automatic signing. Xcode must be signed
# in to the team's Apple ID. tools/bundle-ios.sh runs this when it finds no
# profile.
#
#   tools/ios/profile.sh <team> <bundle identifier> <scratch directory>
set -euo pipefail
if [[ $# -ne 3 ]]; then
	sed -n '8s/^# //p' "$0" >&2
	exit 2
fi
here=$(cd "$(dirname "$0")" && pwd -P)
cmake -S "$here" -B "$3" -G Xcode -DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_DEPLOYMENT_TARGET=17.0 \
	-DTEAM="$1" -DBUNDLE_ID="$2" >/dev/null
xcodebuild -project "$3/civ3remaster_profile.xcodeproj" -target Civ3Remaster -configuration Debug \
	-sdk iphoneos -allowProvisioningUpdates -allowProvisioningDeviceRegistration build >"$3/xcodebuild.log" 2>&1 || {
	tail -n 30 "$3/xcodebuild.log" >&2
	exit 1
}
