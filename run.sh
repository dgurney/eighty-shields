#!/usr/bin/env bash
# Builds the remaster if needed and runs it against one of the checkout's
# installs: game_steam/ (a link to Steam's Civ3 Complete, built in build/) or
# game_gog/ (GOG's installer extracted by tools/extract-gog.sh, built in
# build-gog/). --steam or --gog picks one; without either, game_steam/ is used
# if it exists. Other arguments are passed to the game.
#
#   ./run.sh [--steam|--gog] [game arguments]
set -euo pipefail
cd "$(dirname "$0")"
case ${1:-} in
--steam) release=steam && shift ;;
--gog) release=gog && shift ;;
*) [[ -e game_steam || ! -e game_gog ]] && release=steam || release=gog ;;
esac
game=$PWD/game_$release
build=build
[[ $release == gog ]] && build=build-gog
if [[ ! -e $game ]]; then
	echo "run.sh: $game not found (link the Steam install there, or run tools/extract-gog.sh)" >&2
	exit 1
fi
if [[ ! -x tools/.venv/bin/python ]]; then
	uv sync --project tools --frozen
fi
if [[ ! -f $build/build.ninja ]] || ! grep -qxF "CIV3_DIR:PATH=$game" "$build/CMakeCache.txt"; then
	cmake -S . -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCIV3_DIR="$game"
fi
ninja -C "$build"
exec env CIV3_DIR="$game" "./$build/Civ3Remaster" "$@"
