#!/usr/bin/env bash
# Builds the remaster if needed and runs it against ./game (the local link to
# the Civ3 Complete install). Extra arguments are passed to the game.
set -euo pipefail
cd "$(dirname "$0")"
if [[ ! -x tools/.venv/bin/python ]]; then
	uv sync --project tools --frozen
fi
if [[ ! -f build/build.ninja ]]; then
	cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCIV3_DIR="$PWD/game"
fi
ninja -C build
exec env CIV3_DIR="$PWD/game" ./build/Civ3Remaster "$@"
