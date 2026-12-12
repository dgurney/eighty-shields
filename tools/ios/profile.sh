#!/usr/bin/env bash
# Has Xcode register the iOS app's bundle identifier with a team and make
# its development provisioning profile, for the devices registered with the team, by building
# a stand-in app (EightyShields.xcodeproj) with automatic signing. Xcode must be signed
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
# The project and its one source are copied to the scratch directory, so all
# that Xcode writes stays there. The team and bundle identifier are given as
# command-line build settings, which override the project's. The project's
# shared scheme is what makes xcodebuild honour the destination.
mkdir -p "$3"
rm -rf "$3/EightyShields.xcodeproj"
cp -R "$here/EightyShields.xcodeproj" "$3/"
echo 'int main(void) { return 0; }' >"$3/main.c"
xcodebuild -project "$3/EightyShields.xcodeproj" -scheme EightyShields -configuration Debug \
	-destination "$destination" -derivedDataPath "$3/DerivedData" \
	-allowProvisioningUpdates -allowProvisioningDeviceRegistration \
	DEVELOPMENT_TEAM="$1" PRODUCT_BUNDLE_IDENTIFIER="$2" build >"$3/xcodebuild.log" 2>&1 || {
	tail -n 30 "$3/xcodebuild.log" >&2
	exit 1
}
