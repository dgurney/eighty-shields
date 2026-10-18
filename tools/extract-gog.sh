#!/usr/bin/env bash
# Extracts GOG's offline installer of Civilization III Complete
# (setup_civilization3_complete_*.exe) into a folder laid out like the install
# GOG's installer makes, by default game_gog/ in the checkout. Needs innoextract
# (1.9 or later; Fedora and Debian package it). Nothing is run from the installer.
#
#   tools/extract-gog.sh <installer.exe> [destination]
set -euo pipefail

if [[ $# -lt 1 || $# -gt 2 ]]; then
	sed -n '7s/^# //p' "$0" >&2
	exit 2
fi
installer=$1
repo=$(cd "$(dirname "$0")/.." && pwd)
dest=${2:-$repo/game_gog}
if ! command -v innoextract >/dev/null; then
	echo "extract-gog.sh: innoextract not found (e.g. dnf install innoextract, apt install innoextract)" >&2
	exit 1
fi
if [[ -e $dest ]]; then
	echo "extract-gog.sh: $dest already exists" >&2
	exit 1
fi

# Extract next to the destination, so the final move is a rename and an
# interrupted run leaves no half-filled destination behind.
mkdir -p "$(dirname "$dest")"
tmp=$(mktemp -d "$(dirname "$dest")/.extract-gog.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
innoextract --silent --extract --include app --output-dir "$tmp" "$installer"
if [[ ! -f $tmp/app/Conquests/Civ3Conquests.exe ]]; then
	echo "extract-gog.sh: $installer is not the Civilization III Complete installer" >&2
	exit 1
fi
# The installer copies __support/save into the install. It holds files the game
# needs (Conquests/conquests.biq and conquests.mb, the Lucida Sans fonts), kept
# apart only so that uninstalling leaves them alone.
cp -a "$tmp/app/__support/save/." "$tmp/app/"
rm -rf "$tmp/app/__support"
mv "$tmp/app" "$dest"
echo "Extracted to $dest"
