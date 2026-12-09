#!/usr/bin/env bash
# Makes a macOS app (Civ3Remaster.app) out of a build and the install it was
# built from. The app carries the install in Contents/Resources/game and the
# libraries the executable needs from outside macOS (Homebrew's) in
# Contents/Frameworks, so it runs from anywhere. It writes nothing inside
# itself: settings, saves and screenshots go to ~/Library/Application
# Support/Civ3Remaster (crates/app/src/main.rs).
#
# Without an executable, it builds the release build that players get
# (cargo's release-lto profile, without the debug overlay) and bundles that.
# The install defaults to $CIV3_DIR, else the checkout's game_gog, and the app
# goes beside the executable (target/release-lto/Civ3Remaster.app). Signs ad
# hoc, or with $CODESIGN_IDENTITY.
#
#   tools/bundle-macos.sh [<Civ3Remaster executable> [<install directory> [<app>]]]
set -euo pipefail

if [[ $# -gt 3 ]]; then
	sed -n '15s/^# //p' "$0" >&2
	exit 2
fi
repo=$(cd "$(dirname "$0")/.." && pwd)
game=$(cd "${2:-${CIV3_DIR:-$repo/game_gog}}" && pwd -P)
if [[ $# -ge 1 ]]; then
	exe=$1
else
	# The build runs under the machine's lock for heavy work
	# (tools/tests/heavy-build.sh).
	source "$repo/tools/tests/heavy-build.sh"
	cd "$repo"
	heavy_cargo build --profile release-lto --no-default-features --locked -p civ3-main
	exe=$(cd "${CARGO_TARGET_DIR:-target}/release-lto" && pwd)/Civ3Remaster
fi
app=${3:-$(dirname "$exe")/Civ3Remaster.app}
if [[ ! -f $game/Conquests/conquests.biq ]]; then
	echo "bundle-macos.sh: $game is not a Civilization III Complete install" >&2
	exit 1
fi

# Assemble next to the destination, so the final move is a rename and an
# interrupted run leaves the previous app alone.
mkdir -p "$(dirname "$app")"
tmp=$(mktemp -d "$(dirname "$app")/.bundle-macos.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
contents=$tmp/Civ3Remaster.app/Contents
mkdir -p "$contents/MacOS" "$contents/Resources" "$contents/Frameworks"
cp "$exe" "$contents/MacOS/Civ3Remaster"

# The install is 1.8 GB: clone it where the file system can (APFS).
if ! cp -Rc "$game/" "$contents/Resources/game" 2>/dev/null; then
	rm -rf "$contents/Resources/game"
	cp -R "$game/" "$contents/Resources/game"
fi
# Without what the games and the remaster write,
# which is the player's: saves, settings, the Hall of Fame and high scores,
# temporary files, screenshots and a drop-in executable. The installers ship
# none of it but the Hall of Fame, which the game makes again, and LSANS.fot,
# which it deletes at every start.
for dir in . civ3PTW Conquests; do
	[[ -d $contents/Resources/game/$dir ]] || continue
	find "$contents/Resources/game/$dir" -mindepth 1 -maxdepth 1 \( -iname Saves \
		-o -iname '*.ini' -o -iname '*.sav' -o -iname '*.tmp' -o -iname '*.cv3' \
		-o -iname CampaignRecord.hof -o -iname LSANS.fot -o -iname IPLogfile.txt \
		-o -iname 'civ3-*.png' -o -name Civ3Remaster \) -exec rm -rf {} +
done

# Copy every library outside /usr/lib and /System, and what those need, and
# point their references at the copies. A library's @rpath and @loader_path
# references are next to it (Homebrew's are).
rpaths_of() {
	otool -l "$1" | awk '$1 == "cmd" {c = $2} c == "LC_RPATH" && $1 == "path" {print $2}'
}
relink() {
	local file=$1 from=$2 id ref lib name
	id=$(otool -D "$file" | tail -n +2)
	while read -r ref; do
		case $ref in
		"$id" | /usr/lib/* | /System/*) continue ;;
		@rpath/* | @loader_path/*) lib=$from/${ref#*/} ;;
		@*) echo "bundle-macos.sh: cannot follow $ref of $file" >&2 && exit 1 ;;
		*) lib=$ref ;;
		esac
		name=$(basename "$lib")
		if [[ ! -f $contents/Frameworks/$name ]]; then
			cp "$lib" "$contents/Frameworks/$name"
			chmod u+w "$contents/Frameworks/$name"
			install_name_tool -id "@rpath/$name" "$contents/Frameworks/$name" 2>/dev/null
			relink "$contents/Frameworks/$name" "$(dirname "$(realpath "$lib")")"
		fi
		install_name_tool -change "$ref" "@rpath/$name" "$file" 2>/dev/null
	done < <(otool -L "$file" | tail -n +2 | awk '{print $1}')
	# Only the app's own libraries, even where Homebrew's are installed.
	while read -r ref; do
		install_name_tool -delete_rpath "$ref" "$file" 2>/dev/null
	done < <(rpaths_of "$file")
}
relink "$contents/MacOS/Civ3Remaster" "$(dirname "$(realpath "$exe")")"
install_name_tool -add_rpath @executable_path/../Frameworks "$contents/MacOS/Civ3Remaster" 2>/dev/null

# The install has the game's icon (goggame-*.ico).
icon=""
for ico in "$game"/goggame-*.ico; do
	if [[ -f $ico ]] && sips -s format icns "$ico" --out "$contents/Resources/Civ3Remaster.icns" >/dev/null; then
		icon="<key>CFBundleIconFile</key><string>Civ3Remaster</string>"
	fi
	break
done

# The libraries need the macOS the executable was built for.
minos=$(otool -l "$exe" | awk '/LC_BUILD_VERSION/ {b = 1} b && $1 == "minos" {print $2; exit}')
version=$(awk -F'"' '
	/^\[workspace\.package\]/ { s = 1; next }
	/^\[/ { s = 0 }
	s && /^version[[:space:]]*=/ { print $2; exit }
' "$repo/Cargo.toml")
if [[ -z $version ]]; then
	echo "bundle-macos.sh: cannot read version from $repo/Cargo.toml" >&2
	exit 1
fi
cat >"$contents/Info.plist" <<EOF
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
	<key>CFBundleDevelopmentRegion</key><string>en</string>
	<key>CFBundleExecutable</key><string>Civ3Remaster</string>
	<key>CFBundleIdentifier</key><string>dev.gurney.civ3remaster</string>
	<key>CFBundleInfoDictionaryVersion</key><string>6.0</string>
	<key>CFBundleName</key><string>Civ3 Remaster</string>
	<key>CFBundleDisplayName</key><string>Civilization III Remaster</string>
	<key>CFBundlePackageType</key><string>APPL</string>
	<key>CFBundleShortVersionString</key><string>$version</string>
	<key>CFBundleVersion</key><string>$version</string>
	$icon
	<key>LSApplicationCategoryType</key><string>public.app-category.strategy-games</string>
	<key>LSMinimumSystemVersion</key><string>$minos</string>
	<key>NSHighResolutionCapable</key><true/>
</dict>
</plist>
EOF

identity=${CODESIGN_IDENTITY:--}
for lib in "$contents/Frameworks"/*; do
	[[ -f $lib ]] && codesign --force --sign "$identity" "$lib"
done
codesign --force --sign "$identity" "$tmp/Civ3Remaster.app"

rm -rf "$app"
mv "$tmp/Civ3Remaster.app" "$app"
echo "Made $app"
