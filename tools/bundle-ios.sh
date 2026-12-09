#!/usr/bin/env bash
# Makes an iPhone and iPad app (Civ3Remaster.app) out of an iOS build and the
# install it was built from, and signs it. The app carries the install in
# game/; it writes nothing inside itself: settings, saves and screenshots go to
# its Documents folder (crates/app/src/main.rs), which the Files app shows.
# deploy-ios.sh runs this.
#
# A simulator build is signed ad hoc. A device build is signed with an Apple
# Development identity and a provisioning profile for the app's bundle
# identifier (IOS_BUNDLE_ID, dev.gurney.civ3remaster by default), whose
# entitlements the app is signed with; without one, Xcode makes it
# (tools/ios/profile.sh). IOS_DEVICE, the identifier of the device
# it goes on (deploy-ios.sh sets it), must be in the profile; Xcode
# registers it with the team when it makes a new one. DEVELOPMENT_TEAM picks
# the team when the keychain has identities of several.
#
#   tools/bundle-ios.sh <Civ3Remaster executable> <install directory> <app>
set -euo pipefail

if [[ $# -ne 3 ]]; then
	sed -n '17s/^# //p' "$0" >&2
	exit 2
fi
exe=$1
game=$(cd "$2" && pwd -P)
app=$3
tools=$(cd "$(dirname "$0")" && pwd -P)
repo=$(cd "$tools/.." && pwd -P)
bundle_id=${IOS_BUNDLE_ID:-dev.gurney.civ3remaster}
if [[ ! -f $game/Conquests/Civ3Conquests.exe ]]; then
	echo "bundle-ios.sh: $game is not a Civilization III Complete install" >&2
	exit 1
fi

# The platform the executable was built for: 2 is iOS, 7 its simulator.
read -r platform minos < <(otool -l "$exe" | awk '/LC_BUILD_VERSION/ {b = 1}
	b && $1 == "platform" {p = $2} b && $1 == "minos" {print p, $2; exit}')
case $platform in
2) supported=iPhoneOS ;;
7) supported=iPhoneSimulator ;;
*) echo "bundle-ios.sh: $exe is not an iOS executable (platform $platform)" >&2 && exit 1 ;;
esac

# Assemble next to the destination, so the final move is a rename and an
# interrupted run leaves the previous app alone.
mkdir -p "$(dirname "$app")"
tmp=$(mktemp -d "$(dirname "$app")/.bundle-ios.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
root=$tmp/Civ3Remaster.app
mkdir -p "$root"
cp "$exe" "$root/Civ3Remaster"

# The install is 1.8 GB: clone it where the file system can (APFS).
if ! cp -Rc "$game/" "$root/game" 2>/dev/null; then
	rm -rf "$root/game"
	cp -R "$game/" "$root/game"
fi
# Without what the games and the remaster write, which is the player's (as
# tools/bundle-macos.sh), and Finder's leftovers.
for dir in . civ3PTW Conquests; do
	[[ -d $root/game/$dir ]] || continue
	find "$root/game/$dir" -mindepth 1 -maxdepth 1 \( -iname Saves \
		-o -iname '*.ini' -o -iname '*.sav' -o -iname '*.tmp' -o -iname '*.cv3' \
		-o -iname CampaignRecord.hof -o -iname LSANS.fot -o -iname IPLogfile.txt \
		-o -iname 'civ3-*.png' -o -name Civ3Remaster \) -exec rm -rf {} +
done
find "$root/game" -name .DS_Store -delete

# The install has the game's icon (goggame-*.ico). The iPhone takes the
# 60-point icon at 2x and 3x; the iPad the 76-point one at 2x, and the
# 83.5-point one of the iPad Pro.
icon=""
for ico in "$game"/goggame-*.ico; do
	[[ -f $ico ]] || break
	if sips -s format png -z 120 120 "$ico" --out "$root/AppIcon60x60@2x.png" >/dev/null &&
		sips -s format png -z 180 180 "$ico" --out "$root/AppIcon60x60@3x.png" >/dev/null &&
		sips -s format png -z 152 152 "$ico" --out "$root/AppIcon76x76@2x~ipad.png" >/dev/null &&
		sips -s format png -z 167 167 "$ico" --out "$root/AppIcon83.5x83.5@2x~ipad.png" >/dev/null; then
		icon="<key>CFBundleIcons</key><dict><key>CFBundlePrimaryIcon</key><dict>
		<key>CFBundleIconFiles</key><array><string>AppIcon60x60</string></array>
		<key>CFBundleIconName</key><string>AppIcon</string></dict></dict>
		<key>CFBundleIcons~ipad</key><dict><key>CFBundlePrimaryIcon</key><dict>
		<key>CFBundleIconFiles</key><array><string>AppIcon76x76</string><string>AppIcon83.5x83.5</string></array>
		<key>CFBundleIconName</key><string>AppIcon</string></dict></dict>"
	fi
	break
done

# An iPhone and iPad app in landscape only, always fullscreen. The trackpad
# and mouse are a pointer with buttons rather than touches (indirect input
# events), and the Documents folder is the player's in the Files app. The
# empty launch screen is what makes iOS give the app the whole screen at its
# size.
version=$(awk -F'"' '
	/^\[workspace\.package\]/ { s = 1; next }
	/^\[/ { s = 0 }
	s && /^version[[:space:]]*=/ { print $2; exit }
' "$repo/Cargo.toml")
if [[ -z $version ]]; then
	echo "bundle-ios.sh: cannot read version from $repo/Cargo.toml" >&2
	exit 1
fi
cat >"$root/Info.plist" <<EOF
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
	<key>CFBundleDevelopmentRegion</key><string>en</string>
	<key>CFBundleExecutable</key><string>Civ3Remaster</string>
	<key>CFBundleIdentifier</key><string>$bundle_id</string>
	<key>CFBundleInfoDictionaryVersion</key><string>6.0</string>
	<key>CFBundleName</key><string>Civ3 Remaster</string>
	<key>CFBundleDisplayName</key><string>Civilization III</string>
	<key>CFBundlePackageType</key><string>APPL</string>
	<key>CFBundleShortVersionString</key><string>$version</string>
	<key>CFBundleVersion</key><string>$version</string>
	<key>CFBundleSupportedPlatforms</key><array><string>$supported</string></array>
	$icon
	<key>LSRequiresIPhoneOS</key><true/>
	<key>MinimumOSVersion</key><string>$minos</string>
	<key>UIDeviceFamily</key><array><integer>1</integer><integer>2</integer></array>
	<key>UIRequiredDeviceCapabilities</key><array><string>arm64</string></array>
	<key>UISupportedInterfaceOrientations</key><array>
		<string>UIInterfaceOrientationLandscapeLeft</string><string>UIInterfaceOrientationLandscapeRight</string></array>
	<key>UISupportedInterfaceOrientations~ipad</key><array>
		<string>UIInterfaceOrientationLandscapeLeft</string><string>UIInterfaceOrientationLandscapeRight</string></array>
	<key>UIRequiresFullScreen</key><true/>
	<key>UIStatusBarHidden</key><true/>
	<key>UILaunchScreen</key><dict/>
	<key>UIApplicationSupportsIndirectInputEvents</key><true/>
	<key>UIFileSharingEnabled</key><true/>
	<key>LSSupportsOpeningDocumentsInPlace</key><true/>
	<key>LSApplicationCategoryType</key><string>public.app-category.strategy-games</string>
	<key>ITSAppUsesNonExemptEncryption</key><false/>
</dict>
</plist>
EOF
plutil -lint -s "$root/Info.plist"

if [[ $supported == iPhoneSimulator ]]; then
	codesign --force --sign - --timestamp=none "$root"
else
	# The newest profile for the bundle identifier and the device, or
	# Xcode's new one.
	find_profile() {
		local p best="" best_date="" id date
		for p in "$HOME/Library/Developer/Xcode/UserData/Provisioning Profiles"/*.mobileprovision \
			"$HOME/Library/MobileDevice/Provisioning Profiles"/*.mobileprovision; do
			[[ -f $p ]] || continue
			security cms -D -i "$p" >"$tmp/profile.plist" 2>/dev/null || continue
			id=$(plutil -extract Entitlements.application-identifier raw "$tmp/profile.plist" 2>/dev/null) || continue
			[[ $id == "$team.$bundle_id" ]] || continue
			date=$(plutil -extract ExpirationDate raw "$tmp/profile.plist")
			[[ $date > $(date -u +%Y-%m-%dT%H:%M:%SZ) ]] || continue
			if [[ -n ${IOS_DEVICE:-} ]]; then
				plutil -extract ProvisionedDevices json -o - "$tmp/profile.plist" 2>/dev/null |
					grep -qF "\"$IOS_DEVICE\"" || continue
			fi
			if [[ -z $best || $date > $best_date ]]; then
				best=$p
				best_date=$date
			fi
		done
		echo "$best"
	}
	identities=$(security find-identity -v -p codesigning | awk -F'"' '/Apple Development/ {print $2}')
	if [[ -n ${DEVELOPMENT_TEAM:-} ]]; then
		team=$DEVELOPMENT_TEAM
	else
		team=$(while read -r name; do
			[[ -n $name ]] || continue
			security find-certificate -c "$name" -p | openssl x509 -noout -subject -nameopt multiline |
				awk -F' = ' '/organizationalUnitName/ {print $2}'
		done <<<"$identities" | sort -u)
		if [[ -z $team ]]; then
			echo "bundle-ios.sh: no Apple Development identity in the keychain (sign in to Xcode with your Apple ID)" >&2
			exit 1
		elif [[ $(wc -l <<<"$team") -gt 1 ]]; then
			echo "bundle-ios.sh: identities of several teams; set DEVELOPMENT_TEAM to one of:" $team >&2
			exit 1
		fi
	fi
	profile=$(find_profile)
	if [[ -z $profile ]]; then
		echo "bundle-ios.sh: no provisioning profile for $team.$bundle_id${IOS_DEVICE:+ on $IOS_DEVICE}; asking Xcode for one"
		"$tools/ios/profile.sh" "$team" "$bundle_id" "$tmp/profile-project" ${IOS_DEVICE:+"$IOS_DEVICE"}
		profile=$(find_profile)
		if [[ -z $profile ]]; then
			echo "bundle-ios.sh: Xcode made no provisioning profile for $team.$bundle_id${IOS_DEVICE:+ on $IOS_DEVICE}" >&2
			exit 1
		fi
	fi
	security cms -D -i "$profile" >"$tmp/profile.plist"
	# The identity of the team whose certificate the profile holds.
	identity=""
	n=0
	while plutil -extract "DeveloperCertificates.$n" raw "$tmp/profile.plist" >/dev/null 2>&1; do
		sha=$(plutil -extract "DeveloperCertificates.$n" raw "$tmp/profile.plist" | base64 -d | shasum -a 1 |
			awk '{print toupper($1)}')
		if security find-identity -v -p codesigning | grep -q "$sha"; then
			identity=$sha
			break
		fi
		n=$((n + 1))
	done
	if [[ -z $identity ]]; then
		echo "bundle-ios.sh: the keychain has no identity for the certificates of $profile" >&2
		exit 1
	fi
	cp "$profile" "$root/embedded.mobileprovision"
	plutil -extract Entitlements xml1 -o "$tmp/entitlements.plist" "$tmp/profile.plist"
	codesign --force --sign "$identity" --entitlements "$tmp/entitlements.plist" --timestamp=none "$root"
fi

rm -rf "$app"
mv "$root" "$app"
echo "Made $app"
