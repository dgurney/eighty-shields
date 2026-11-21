#!/usr/bin/env bash
# The generated data files' merge driver (tools/hooks/merge-driver, #398) end to
# end, on a temporary repository whose kept.toml, ranges.bin and .meta file the
# real recompiler writes: two branches that each add to all three merge with no
# conflict, in a merge and in a rebase, into sealed files equal to what the
# generator writes of both branches' inputs; an entry of kept.toml that both
# changed differently is left in conflict with a message; and pre-commit refuses
# a hand edit. ctest runs it (CMakeLists.txt) with the built recompiler and the
# install's Civ3Conquests.exe:
#
#   tools/tests/merge_test.sh <recomp> <Civ3Conquests.exe>
set -euo pipefail
recomp=$1 exe=$2
repo=$(cd "$(dirname "$0")/../.." && pwd)
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
failures=0
export GIT_CONFIG_NOSYSTEM=1 GIT_CONFIG_GLOBAL=/dev/null
export GIT_AUTHOR_NAME=test GIT_AUTHOR_EMAIL=test@example.invalid
export GIT_COMMITTER_NAME=test GIT_COMMITTER_EMAIL=test@example.invalid
unset CIV3_DIR
work=$tmp/work
# The recompiler reads the temporary repository's tables, and the driver and
# pre-commit run it rather than building one.
export CIV3R_RECOMP_ROOT=$work CIV3R_RECOMP=$recomp

ok() {
	echo "ok: $1"
}
fail() {
	echo "FAIL: $1"
	failures=$((failures + 1))
}
check() {
	local what=$1
	shift
	if "$@"; then ok "$what"; else fail "$what"; fi
}

# What the generators read: overrides.toml without two hand-written functions,
# which the branches add; the metadata; and three sessions that need no save.
data=tools/tester/data
mkdir -p "$work/tools" "$work/civ3" "$work/jgl" "$work/$data" "$work/tools/tests" "$work/saves" \
	"$work/tools/tester/crates/golden/src"
cp -R "$repo/tools/hooks" "$work/tools/hooks"
cp "$repo/.gitattributes" "$repo/.gitignore" "$work/"
cp "$repo/jgl/overrides.toml" "$work/jgl/"
cp "$repo/$data/Civ3Conquests.exe.meta" "$repo/$data/jgl.dll.meta" "$repo/$data/reads.toml" "$work/$data/"
cp "$repo/tools/tester/crates/golden/src/play.rs" "$repo/tools/tester/crates/golden/src/save.rs" \
	"$work/tools/tester/crates/golden/src/"
printf '%s\n' 'session benchmark 1 script=quit' 'session newgame 1 script=quit' 'session victory 1 script=quit' \
	>"$work/tools/tests/golden-sessions.txt"
# overrides.toml's block of a function: its header to the blank line after it.
block() {
	awk -v h="[$1]" '$0 == h { on = 1 } on { print } on && $0 == "" { exit }' "$repo/civ3/overrides.toml"
}
awk '$0 == "[year_to_turn]" || $0 == "[city_is_metropolis]" { skip = 1 } !skip { print } skip && $0 == "" { skip = 0 }' \
	"$repo/civ3/overrides.toml" >"$work/civ3/overrides.toml"
check "the base lacks the two functions" [ "$(grep -c '^\[year_to_turn\]$\|^\[city_is_metropolis\]$' "$work/civ3/overrides.toml")" = 0 ]

# The stack audit's logs: none read, or one read of a register that
# city_is_city_or_larger leaves, written at 0x0056bda6 (xor ecx, ecx) or 0x0056bd95
# (xor edx, edx), as a stale slot of 0x0064a3c0 (strrchr: the recompiled C runtime stays
# recompiled), in rc/audit.h's columns.
logs() {
	mkdir -p "$tmp/logs-$1"
	{
		echo '# stack'
		case $1 in
		ecx) echo $'stack\tstale\t0064a3c0\t0064a3c0\t-4\t4\t4\t0064a3c0\t0\t-4\t8056bda6\t1' ;;
		edx) echo $'stack\tstale\t0064a3c0\t0064a3c0\t-4\t4\t4\t0064a3c0\t0\t-4\tc056bd95\t1' ;;
		esac
	} >"$tmp/logs-$1/benchmark.tsv"
	echo "$tmp/logs-$1"
}
kept() {
	"$recomp" audit "$exe" "$(logs "$1")" --kept "$2" >/dev/null 2>&1
}
# A session's record, as a shadow build writes it.
session() {
	mkdir -p "$tmp/sessions"
	printf 'record\t1\t10\nstamp\tcity_is_city_or_larger\nfunction\tcity_is_city_or_larger\t10\ninput\tecx\t10\t0\t0\t10\t%s\t%s\t%s\n' \
		"$2" "$2" "$2" >"$tmp/sessions/$1.ranges"
	echo "$tmp/sessions/$1.ranges"
}
record() {
	"$recomp" ranges merge "$@" >/dev/null 2>&1
}
# A Ghidra export's lines, trimmed to a .meta file of its own (test.dll.meta).
meta() {
	printf 'program\ttest.dll\nfunction\t0x10001000\tFUN_10001000\tfalse\n%s' "$1" >"$tmp/export.tsv"
	echo 'test binary' >"$tmp/test.dll"
	"$recomp" trim-ghidra "$tmp/export.tsv" "$tmp/test.dll" "$2"
}
function_line=$'function\t0x10002000\tsplit\tfalse\n'
jump_line=$'computed\t0x10001004\tjump\t0x10001010\t0x10001020\n'

cd "$work"
git init -q -b main
tools/hooks/install.sh
kept none "$data/kept.toml"
record --out "$data/ranges.bin" "$(session benchmark 1)"
meta '' "$data/test.dll.meta"
cp "$data/ranges.bin" "$tmp/base.bin"
git add -A
git commit -q -m base

# Each branch adds a hand-written function and audits again, records a session of
# its own onto the record, and adds to the export.
git checkout -q -b one
block year_to_turn >>civ3/overrides.toml
kept ecx "$data/kept.toml"
record --onto "$data/ranges.bin" --out "$data/ranges.bin" "$(session newgame 5)"
meta "$function_line" "$data/test.dll.meta"
git commit -q -am one
git checkout -q -b two main
{
	block city_is_metropolis
	cat civ3/overrides.toml
} >"$tmp/overrides.toml"
mv "$tmp/overrides.toml" civ3/overrides.toml
kept none "$data/kept.toml"
record --onto "$data/ranges.bin" --out "$data/ranges.bin" "$(session victory 9)"
meta "$jump_line" "$data/test.dll.meta"
git commit -q -am two

# What the generators write of both: the audit of the merged overrides.toml, the
# sessions merged onto the base's record, the export with both lines.
expected() {
	kept ecx "$tmp/kept.toml"
	"$recomp" ranges merge --onto "$tmp/base.bin" --out "$tmp/ranges.bin" \
		"$tmp/sessions/newgame.ranges" "$tmp/sessions/victory.ranges" >/dev/null 2>&1
	meta "$function_line$jump_line" "$tmp/test.dll.meta"
}
same() {
	local f
	for f in kept.toml ranges.bin test.dll.meta; do
		cmp -s "$data/$f" "$tmp/$f" || return 1
	done
}

git checkout -q -b merged one
if git merge -q -m merged two >"$tmp/merge.out" 2>&1; then ok "a merge of both branches has no conflict"; else fail "a merge of both branches has no conflict: $(cat "$tmp/merge.out")"; fi
expected
check "the merge is what the generators write of both" same
check "and sealed" "$recomp" sealed "$data/kept.toml" "$data/ranges.bin" "$data/test.dll.meta"

# A rebase swaps ours and theirs.
git checkout -q -b rebased two
if git rebase -q one >"$tmp/rebase.out" 2>&1; then ok "a rebase of one branch onto the other has no conflict"; else fail "a rebase has no conflict: $(cat "$tmp/rebase.out")"; fi
check "the rebase is what the generators write of both" same

# Both change city_is_city_or_larger's entry, differently.
git checkout -q -b other main
kept edx "$data/kept.toml"
git commit -q -am other
git checkout -q -b conflict one
if git merge -q -m conflict other >"$tmp/conflict.out" 2>&1; then
	fail "an entry both changed differently is a conflict"
else
	ok "an entry both changed differently is a conflict"
fi
check "it says why and what to run" grep -q 'kept.toml cannot be merged mechanically: both sides.* changed \[hand-written\] city_is_city_or_larger differently. Take one side and run tools/tests/kept.sh' "$tmp/conflict.out"
check "it leaves kept.toml in conflict, as ours" [ "$(git diff --name-only --diff-filter=U)" = "$data/kept.toml" ]
check "ours as it was" cmp -s "$data/kept.toml" <(git show one:"$data/kept.toml")
git merge --abort

# pre-commit refuses a hand edit of a generated file.
git checkout -q main
sed -i 's/registers = \[\]/registers = ["eax"]/' "$data/kept.toml"
git add "$data/kept.toml"
if git commit -q -m edit 2>"$tmp/commit.err"; then fail "pre-commit refuses a hand-edited kept.toml"; else ok "pre-commit refuses a hand-edited kept.toml"; fi
check "it says so" grep -q "$data/kept.toml: it was edited by hand" "$tmp/commit.err"

if ((failures)); then
	echo "$failures failed"
	exit 1
fi
echo "all passed"
