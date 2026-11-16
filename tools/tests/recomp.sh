#!/usr/bin/env bash
# Runs this checkout's recompiler (tools/tester/crates/recomp), built as
# configure builds it: `tools/tests/recomp.sh report ...`, `... dump <file>`.
set -euo pipefail
tester=$(cd "$(dirname "$0")/../tester" && pwd)
target=${CARGO_TARGET_DIR:-$tester/target}
mkdir -p "$target"
target=$(cd "$target" && pwd)
cargo build --quiet --release --locked -p civ3-recomp --target-dir "$target" --manifest-path "$tester/Cargo.toml"
exec "$target/release/recomp" "$@"
