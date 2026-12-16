#!/usr/bin/env bash
# Installs a build for the current user on Linux, the counterpart of the macOS
# app (tools/bundle-macos.sh): the executable and a copy of the install it was
# built from go in <prefix>/lib/eighty-shields. Eighty Shields runs from there
# as it does from an app bundle, with a link in <prefix>/bin and a desktop
# entry. Nothing is written inside the bundle. Settings, saves, and
# screenshots go to
# ${XDG_DATA_HOME:-~/.local/share}/EightyShields.
#
# Without an executable, it builds the release build that players get
# (cargo's release-lto profile, without the debug overlay) and installs that.
# The install defaults to $CIV3_DIR, else the checkout's game_gog, and the
# prefix to ~/.local. The game files are copied only when the copy has none or
# another conquests.biq, so installing a new build is quick.
#
#   tools/install-linux.sh [<EightyShields executable> [<install directory> [prefix]]]
#   tools/install-linux.sh --uninstall [prefix]
set -euo pipefail

usage() {
	sed -n '16,17s/^# //p' "$0" >&2
	exit 2
}
id=dev.gurney.eightyshields
here=$(cd "$(dirname "$0")" && pwd -P)

if [[ ${1:-} == --uninstall ]]; then
	[[ $# -le 2 ]] || usage
	prefix=${2:-$HOME/.local}
else
	[[ $# -le 3 ]] || usage
	repo=$(cd "$here/.." && pwd)
	game=$(cd "${2:-${CIV3_DIR:-$repo/game_gog}}" && pwd -P)
	prefix=${3:-$HOME/.local}
	if [[ -n ${1:-} ]]; then
		exe=$1
	else
		# The build runs under the machine's lock for heavy work
		# (tools/tests/heavy-build.sh).
		source "$repo/tools/tests/heavy-build.sh"
		(cd "$repo" && heavy_cargo build --profile release-lto --no-default-features --locked -p civ3-main)
		exe=$(cd "$repo" && cd "${CARGO_TARGET_DIR:-target}/release-lto" && pwd)/EightyShields
	fi
fi
mkdir -p "$prefix"
prefix=$(cd "$prefix" && pwd -P)
app=$prefix/lib/eighty-shields
bin=$prefix/bin/eighty-shields
desktop=$prefix/share/applications/$id.desktop

refresh_menus() {
	command -v update-desktop-database >/dev/null && update-desktop-database -q "$prefix/share/applications" || true
}

if [[ ${1:-} == --uninstall ]]; then
	rm -rf "$app"
	rm -f "$bin" "$desktop"
	refresh_menus
	echo "Removed Eighty Shields from $prefix. Settings and saves are still in ${XDG_DATA_HOME:-$HOME/.local/share}/EightyShields"
	exit 0
fi

if [[ ! -f $game/Conquests/conquests.biq ]]; then
	echo "install-linux.sh: $game is not a Civilization III Complete install" >&2
	exit 1
fi
mkdir -p "$app" "$(dirname "$bin")" "$(dirname "$desktop")"

# Assemble next to the destination, so each step ends in a rename and an
# interrupted run leaves the previous install alone.
tmp=$(mktemp -d "$app/.install.XXXXXX")
trap 'rm -rf "$tmp"' EXIT

victory=Austria/Art/Units/Hussar/HussarVictory.wav
cp "$repo/scenarios/$victory" "$tmp/HussarVictory.wav"
cp "$repo/scenarios/Austria.biq" "$repo/scenarios/Critical Mass.biq" "$repo/scenarios/Giant World.biq" "$tmp/"

if ! cmp -s "$game/Conquests/conquests.biq" "$app/game/Conquests/conquests.biq"; then
	echo "Copying the game files from $game"
	# 1.8 GB: shared with the original where the file system can (Btrfs, XFS).
	cp -R --reflink=auto "$game/." "$tmp/game"
	# Without what the games and the remaster write, as in bundle-macos.sh.
	for dir in . civ3PTW Conquests; do
		[[ -d $tmp/game/$dir ]] || continue
		find "$tmp/game/$dir" -mindepth 1 -maxdepth 1 \( -iname Saves \
			-o -iname '*.ini' -o -iname '*.sav' -o -iname '*.tmp' -o -iname '*.cv3' \
			-o -iname CampaignRecord.hof -o -iname LSANS.fot -o -iname IPLogfile.txt \
			-o -iname 'civ3-*.png' -o -iname 'eighty-shields-*.png' -o -iname 'goggame-*.ico' \
			-o -name Civ3Remaster -o -name EightyShields \) -exec rm -rf {} +
	done
	chmod -R u+w "$tmp/game"
	rm -rf "$app/game"
	mv "$tmp/game" "$app/game"
fi

# Install the scenarios even when reusing the existing copy of the game.
scenarios=$app/game/Conquests/Scenarios
mkdir -p "$scenarios/${victory%/*}"
mv -fT "$tmp/HussarVictory.wav" "$scenarios/$victory"
mv -fT "$tmp/Austria.biq" "$scenarios/Austria.biq"
mv -fT "$tmp/Critical Mass.biq" "$scenarios/Critical Mass.biq"
mv -fT "$tmp/Giant World.biq" "$scenarios/Giant World.biq"

# Stripped of debug information (about 250 MB); the exported symbols that
# name functions in trap backtraces stay.
cp "$exe" "$tmp/EightyShields"
strip "$tmp/EightyShields"
mv "$tmp/EightyShields" "$app/EightyShields"
ln -sfn "$app/EightyShields" "$bin"

cat >"$tmp/$id.desktop" <<EOF
[Desktop Entry]
Type=Application
Name=Eighty Shields
GenericName=Turn-based strategy game
Comment=Fan-made engine for Sid Meier's Civilization III Complete
Exec="$app/EightyShields"
Terminal=false
Categories=Game;StrategyGame;
StartupWMClass=$id
EOF
mv "$tmp/$id.desktop" "$desktop"
refresh_menus

echo "Installed in $app; run it from the application menu or as $bin"
