#!/usr/bin/env bash
# Runs this checkout's recompiler (tools/tester/crates/recomp), built as
# configure builds it: `tools/tests/recomp.sh report ...`, `... dump <file>`.
set -euo pipefail
tester=$(cd "$(dirname "$0")/../tester" && pwd)
cargo build --quiet --release --locked -p civ3-recomp --target-dir "$tester/target" --manifest-path "$tester/Cargo.toml"
exec "$tester/target/release/recomp" "$@"
