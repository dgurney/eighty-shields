#!/usr/bin/env bash
set -euo pipefail
root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
export CIV3_DIR="${CIV3_DIR:-$root/game_gog}"
export CARGO_TARGET_DIR="$root/target/scenario-editor"
if [[ -z "${DISPLAY:-}${WAYLAND_DISPLAY:-}" && -S "${XDG_RUNTIME_DIR:-}/wayland-0" ]]; then
    export WAYLAND_DISPLAY=wayland-0
fi
exec cargo run --release --locked --manifest-path "$root/tools/scenario-editor/Cargo.toml" -- "$@"
