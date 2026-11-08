#!/bin/bash
# The overrides suite's proof against the Python, from a frozen copy of HEAD
# (crates/gen-core/PORTING.md). prove.sh <scratch dir> <venv python> <game dir> [filter file] [args]
#
# Without a filter file it proves every test the modules registered can make: `plan`
# writes that filter, and both sides run with it, as a filtered run lays code out
# otherwise than a full one. Args go to both sides (--seed N, --states N). The Python
# side takes the heavy lock itself. Exits non-zero where anything differs.
set -u
d=$(realpath -m "$1"); py=$(realpath -s "$2"); game=$(realpath "$3"); shift 3
filter=""
if [ $# -gt 0 ] && [ -f "$1" ]; then filter=$(realpath "$1"); shift; fi
repo=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
rm -rf "$d"; mkdir -p "$d/src"
git -C "$repo" archive HEAD | tar -x -C "$d/src"
echo "commit $(git -C "$repo" rev-parse HEAD)"
export CIV3_DIR=$game CIV3R_OVERLAY=$d/overlay XDG_CACHE_HOME=$d/cache CARGO_TARGET_DIR=$d/target
(cd "$d/src/tools/tester" && /usr/bin/time -f "cold build: %e s wall, %U s CPU" cargo build --offline --release -p civ3-gen-all 2>&1 | tail -2)
g=$d/target/release/civ3-gen-all
(cd "$d/src/tools" && "$py" -m recomp dump-programs "$game" "$d/programs.bin")
"$g" plan "$d/programs.bin" "$d/filter.txt" > "$d/plan.txt"
cat "$d/plan.txt"
f=$(cat "${filter:-$d/filter.txt}")
(cd "$d/src/tools" && DIFFTEST_PYTHON=1 DIFFTEST_ORACLE=$d/py DIFFTEST_ORACLE_LIFT=1 "$py" -m recomp.tests --suites overrides --build-dir "$d/py/build" --filter "$f" "$@") 2>&1 | tail -3
# From Python's directory and with its data directory: text.py's test names come from paths
# relative to the current one, and a state names its files under the data directory.
(cd "$d/src/tools" && "$g" --programs "$d/programs.bin" --digest "$d/rs" --data "$d/py/build" --suites overrides --filter "$f" --lift --python "$py" --tools "$d/src/tools" "$@") 2>&1 | tail -3
"$g" compare "$d/py/digest.bin" "$d/rs/digest.bin" || exit 1
for x in digest.bin build/snippets.s build/code.bin lifted.bin; do
    cmp "$d/py/$x" "$d/rs/$x" && echo "$x same" || exit 1
done
