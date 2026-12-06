#!/usr/bin/env bash
# Runs this checkout's golden-master tool (tools/tester/crates/golden):
# `tools/tests/tool.sh golden ...`, `savediff`, `savedebug`, and `control`.
# `--path` builds it and prints where it is, for a script that calls it many
# times.
set -euo pipefail
tester=$(cd "$(dirname "$0")/../tester" && pwd)
repo=$(cd "$tester/../.." && pwd)
# The repository's git hooks, set for a fresh clone the first time anything
# runs this.
if [[ -e $repo/.git ]]; then
	"$repo/tools/hooks/install.sh" --quiet
fi
target=${CARGO_TARGET_DIR:-$tester/target}
mkdir -p "$target"
target=$(cd "$target" && pwd)
cargo build --quiet --release --locked -p civ3-golden --target-dir "$target" --manifest-path "$tester/Cargo.toml"
tool=$target/release/civ3-golden
if [[ ${1:-} == --path ]]; then
	echo "$tool"
	exit 0
fi
exec "$tool" "$@"
