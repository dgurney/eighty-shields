# Shared by the game and editor launchers. Each supplies its build, install,
# destination, Cargo manifest, and macOS application metadata.
if [[ ! -f $game/Conquests/conquests.biq ]]; then
	echo "${0##*/}: $game is not a Civilization III Complete install" >&2
	exit 1
fi

if [[ $app != *.app || ( -e $app && ! -f $app/Contents/MacOS/$binary ) ]]; then
	echo "${0##*/}: expected a .app destination for $binary: $app" >&2
	exit 1
fi

# Assemble next to the destination, so the final move is a rename and an
# interrupted run leaves the previous app alone.
mkdir -p "$(dirname "$app")"
tmp=$(mktemp -d "$(dirname "$app")/.bundle-macos.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
contents=$tmp/$binary.app/Contents
mkdir -p "$contents/MacOS" "$contents/Resources" "$contents/Frameworks"
cp "$exe" "$contents/MacOS/$binary"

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
		-o -iname 'civ3-*.png' -o -iname 'eighty-shields-*.png' -o -iname 'goggame-*.ico' \
		-o -name Civ3Remaster -o -name EightyShields \) -exec rm -rf {} +
done
find "$contents/Resources/game" -name .DS_Store -delete
mkdir -p "$contents/Resources/game/Conquests/Scenarios"
cp -R "$repo/scenarios/Austria.biq" "$repo/scenarios/Austria" \
	"$repo/scenarios/Critical Mass.biq" "$repo/scenarios/Giant World.biq" \
	"$contents/Resources/game/Conquests/Scenarios/"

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
		@*) echo "${0##*/}: cannot follow $ref of $file" >&2 && exit 1 ;;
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
relink "$contents/MacOS/$binary" "$(dirname "$(realpath "$exe")")"
install_name_tool -add_rpath @executable_path/../Frameworks "$contents/MacOS/$binary" 2>/dev/null

# The libraries need the macOS the executable was built for.
minos=$(otool -l "$exe" | awk '/LC_BUILD_VERSION/ {b = 1} b && $1 == "minos" {print $2; exit}')
version=$(awk -F'"' '
	/^\[(workspace\.)?package\]/ { s = 1; next }
	/^\[/ { s = 0 }
	s && /^version[[:space:]]*=/ { print $2; exit }
' "$manifest")
if [[ -z $version ]]; then
	echo "${0##*/}: cannot read version from $manifest" >&2
	exit 1
fi
cat >"$contents/Info.plist" <<EOF
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
	<key>CFBundleDevelopmentRegion</key><string>en</string>
	<key>CFBundleExecutable</key><string>$binary</string>
	<key>CFBundleIdentifier</key><string>$bundle_id</string>
	<key>CFBundleInfoDictionaryVersion</key><string>6.0</string>
	<key>CFBundleName</key><string>$name</string>
	<key>CFBundleDisplayName</key><string>$name</string>
	<key>CFBundlePackageType</key><string>APPL</string>
	<key>CFBundleShortVersionString</key><string>$version</string>
	<key>CFBundleVersion</key><string>$version</string>
	<key>LSApplicationCategoryType</key><string>$category</string>
	<key>LSMinimumSystemVersion</key><string>$minos</string>
	<key>NSHighResolutionCapable</key><true/>
</dict>
</plist>
EOF

identity=${CODESIGN_IDENTITY:--}
for lib in "$contents/Frameworks"/*; do
	[[ -f $lib ]] && codesign --force --sign "$identity" "$lib"
done
codesign --force --sign "$identity" "$tmp/$binary.app"

codesign --verify --deep --strict "$tmp/$binary.app"
rm -rf "$app"
mv "$tmp/$binary.app" "$app"
echo "Made $app"
