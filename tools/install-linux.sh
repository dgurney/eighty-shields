#!/usr/bin/env bash
# Installs a build for the current user on Linux, the counterpart of the macOS
# app (tools/bundle-macos.sh): the executable and a copy of the install it was
# built from go in <prefix>/lib/civ3remaster (Civ3Remaster and game/), which the
# remaster then runs as it does an app bundle (crates/app/src/main.rs), with a
# link in <prefix>/bin, a desktop entry and the game's icon. Nothing is written
# inside it: settings, saves and screenshots go to
# ${XDG_DATA_HOME:-~/.local/share}/Civ3Remaster.
#
# Without an executable, it builds the release build that players get
# (cargo's release-lto profile, without the debug overlay) and installs that.
# The install defaults to $CIV3_DIR, else the checkout's game_gog, and the
# prefix to ~/.local. The game files are copied only when the copy has none or
# another conquests.biq, so installing a new build is quick.
#
#   tools/install-linux.sh [<Civ3Remaster executable> [<install directory> [prefix]]]
#   tools/install-linux.sh --uninstall [prefix]
set -euo pipefail

usage() {
	sed -n '16,17s/^# //p' "$0" >&2
	exit 2
}
id=dev.gurney.civ3remaster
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
		exe=$(cd "$repo" && cd "${CARGO_TARGET_DIR:-target}/release-lto" && pwd)/Civ3Remaster
	fi
fi
mkdir -p "$prefix"
prefix=$(cd "$prefix" && pwd -P)
app=$prefix/lib/civ3remaster
bin=$prefix/bin/civ3remaster
desktop=$prefix/share/applications/$id.desktop
icons=$prefix/share/icons/hicolor

# Only a cache that is there already: a new one goes stale when something else
# adds an icon without updating it, and hides that icon.
refresh_menus() {
	command -v update-desktop-database >/dev/null && update-desktop-database -q "$prefix/share/applications" || true
	command -v gtk-update-icon-cache >/dev/null && gtk-update-icon-cache -q "$icons" 2>/dev/null || true
}

if [[ ${1:-} == --uninstall ]]; then
	rm -rf "$app"
	rm -f "$bin" "$desktop" "$icons"/*/apps/$id.png
	refresh_menus
	echo "Removed the remaster from $prefix; settings and saves are still in ${XDG_DATA_HOME:-$HOME/.local/share}/Civ3Remaster"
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
			-o -iname 'civ3-*.png' -o -name Civ3Remaster \) -exec rm -rf {} +
	done
	chmod -R u+w "$tmp/game"
	rm -rf "$app/game"
	mv "$tmp/game" "$app/game"
fi

# Stripped of debug information (about 250 MB); the exported symbols that
# name functions in trap backtraces stay.
cp "$exe" "$tmp/Civ3Remaster"
strip "$tmp/Civ3Remaster"
mv "$tmp/Civ3Remaster" "$app/Civ3Remaster"
ln -sfn "$app/Civ3Remaster" "$bin"

# The icon is named after the app ID SDL gives the window
# (crates/app/src/main.rs), so the desktop matches the window to the entry.
cargo run --quiet --release --locked --manifest-path "$here/../Cargo.toml" -p civ3-game-icon -- \
	"$game" "$tmp/icon.png"
size=$(od -An -tu1 -j16 -N4 "$tmp/icon.png" | awk '{print $1 * 16777216 + $2 * 65536 + $3 * 256 + $4}')
rm -f "$icons"/*/apps/$id.png
mkdir -p "$icons/${size}x$size/apps"
mv "$tmp/icon.png" "$icons/${size}x$size/apps/$id.png"

cat >"$tmp/$id.desktop" <<EOF
[Desktop Entry]
Type=Application
Name=Civilization III Remaster
GenericName=Turn-based strategy game
Comment=Sid Meier's Civilization III Complete on a modern engine
Exec="$app/Civ3Remaster"
Icon=$id
Terminal=false
Categories=Game;StrategyGame;
StartupWMClass=$id
EOF
mv "$tmp/$id.desktop" "$desktop"
refresh_menus

echo "Installed in $app; run it from the application menu or as $bin"
