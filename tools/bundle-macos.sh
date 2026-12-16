#!/usr/bin/env bash
# Makes a macOS app (EightyShields.app) out of a build and the install it was
# built from. The app carries the install in Contents/Resources/game and the
# libraries the executable needs from outside macOS (Homebrew's) in
# Contents/Frameworks, so it runs from anywhere. It writes nothing inside
# itself: settings, saves and screenshots go to ~/Library/Application
# Support/EightyShields (crates/app/src/main.rs).
#
# Without an executable, it builds the release build that players get
# (cargo's release-lto profile, without the debug overlay) and bundles that.
# The install defaults to $CIV3_DIR, else the checkout's game_gog, and the app
# goes beside the executable (target/release-lto/EightyShields.app). Signs ad
# hoc, or with $CODESIGN_IDENTITY.
#
#   tools/bundle-macos.sh [<EightyShields executable> [<install directory> [<app>]]]
set -euo pipefail

if [[ $# -gt 3 ]]; then
	echo "usage: $0 [<EightyShields executable> [<install directory> [<app>]]]" >&2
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
	exe=$(cd "${CARGO_TARGET_DIR:-target}/release-lto" && pwd)/EightyShields
fi
app=${3:-$(dirname "$exe")/EightyShields.app}
binary=EightyShields
name="Eighty Shields"
bundle_id=dev.gurney.eightyshields
category=public.app-category.strategy-games
manifest=$repo/Cargo.toml
source "$repo/tools/macos/bundle.sh"
