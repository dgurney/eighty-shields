#!/usr/bin/env bash
# Build the standalone editor with its own copy of the game files.
# The editor has a separate Cargo workspace and release profile.
set -euo pipefail

if [[ $# -gt 3 ]]; then
	echo "usage: $0 [<scenario-editor executable> [<install directory> [<app>]]]" >&2
	exit 2
fi
repo=$(cd "$(dirname "$0")/.." && pwd)
game=$(cd "${2:-${CIV3_DIR:-$repo/game_gog}}" && pwd -P)
manifest=$repo/tools/scenario-editor/Cargo.toml
binary=scenario-editor
name="Scenario Editor"
bundle_id=dev.gurney.eightyshields.scenario-editor
category=public.app-category.utilities
if [[ $# -ge 1 ]]; then
	exe=$1
else
	export CARGO_TARGET_DIR="${CARGO_TARGET_DIR:-$repo/target/scenario-editor}"
	cargo build --release --locked --manifest-path "$manifest"
	exe=$CARGO_TARGET_DIR/release/$binary
fi
app=${3:-$(dirname "$exe")/$name.app}
source "$repo/tools/macos/bundle.sh"
