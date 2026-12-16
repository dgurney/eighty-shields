#!/usr/bin/env bash
# Tests tools/hooks against temporary repositories: the inputs' key agrees for
# a commit, a checkout with the same content uncommitted, a `git archive` copy
# and Boat's snapshot, and only an input changes it; pre-push wants the gate's
# receipts for a push to main that touches the gate's paths, and only then;
# pre-commit refuses each thing the repository never holds; the agents'
# PreToolUse hook refuses what gets past the hooks and passes ordinary commands;
# install.sh sets the repository's settings.
# It needs no install and no network. golden gate runs it.
set -euo pipefail
repo=$(cd "$(dirname "$0")/../.." && pwd)
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
failures=0
# None of the user's git configuration, and receipts of the test's own.
export GIT_CONFIG_NOSYSTEM=1 GIT_CONFIG_GLOBAL=/dev/null XDG_STATE_HOME=$tmp/state
export GIT_AUTHOR_NAME=test GIT_AUTHOR_EMAIL=test@example.invalid
export GIT_COMMITTER_NAME=test GIT_COMMITTER_EMAIL=test@example.invalid
unset CIV3_DIR
receipts=$XDG_STATE_HOME/civ3-receipts

ok() {
	echo "ok: $1"
}
fail() {
	echo "FAIL: $1"
	failures=$((failures + 1))
}
# check <description> <command...>: passes where the command succeeds.
check() {
	local what=$1
	shift
	if "$@"; then ok "$what"; else fail "$what"; fi
}

work=$tmp/work
mkdir -p "$work/tools" "$work/crates/game" "$work/platform" "$work/docs" "$work/saves"
cp -R "$repo/tools/hooks" "$work/tools/hooks"
cp "$repo/.gitignore" "$work/.gitignore"
cd "$work"
git init -q -b main
git config core.hooksPath tools/hooks
echo 'fn main() {}' >crates/game/lib.rs
echo '[workspace]' >Cargo.toml
echo 'fn platform() {}' >platform/lib.rs
echo '# notes' >docs/notes.md
echo 'readme' >README.md
echo 'data' >docs/table.txt
git add -A
git commit -q -m start
key=tools/hooks/inputs-tree.sh

# The key.
k0=$($key HEAD)
check "a clean checkout's key is its commit's" [ "$($key --worktree)" = "$k0" ]
echo 'fn x() {}' >>crates/game/lib.rs
echo 'new' >crates/game/new.rs
mkdir -p build && echo 'object' >build/out.o
ln -s "$tmp" game_gog
ln -s "$tmp" re
dirty=$($key --worktree)
check "an uncommitted change and an untracked file change the key" [ "$dirty" != "$k0" ]
check "the key leaves the checkout's index alone" [ -z "$(git diff --cached --name-only)" ]
mkdir "$tmp/snapshot"
# Boat's snapshot: tools/tests/boat.sh's selection of files.
git ls-files --cached --others --exclude-standard -z | while IFS= read -r -d '' file; do
	if [[ -f $file || -L $file ]]; then printf '%s\0' "$file"; fi
done | tar --null --no-recursion -cf - -T - | tar -x -C "$tmp/snapshot"
check "Boat's snapshot of a dirty checkout has its key" [ "$($key --worktree "$tmp/snapshot")" = "$dirty" ]
rm -f game_gog re
git add -A
git commit -q -m change
check "the commit of that change has its key" [ "$($key HEAD)" = "$dirty" ]
mkdir "$tmp/archive"
git archive HEAD | tar -x -C "$tmp/archive"
check "a git archive copy has its commit's key" [ "$($key --worktree "$tmp/archive")" = "$dirty" ]
mkdir "$tmp/archive/build" && echo 'object' >"$tmp/archive/build/out.o"
check "a copy's own build directory is no input" [ "$($key --worktree "$tmp/archive")" = "$dirty" ]
echo 'more notes' >>docs/notes.md
echo 'more' >>README.md
check "a change to Markdown keeps the key" [ "$($key --worktree)" = "$dirty" ]
tested_revision=$(git rev-parse HEAD)
git add docs/notes.md README.md
git commit -q -m 'update Markdown after testing'
check "the tested commit keeps its key after Markdown changes" [ "$($key "$tested_revision")" = "$dirty" ]
echo 'changed' >>docs/table.txt
check "a change to docs/ outside Markdown changes it" [ "$($key --worktree)" != "$dirty" ]
git checkout -q -- docs/table.txt
echo 'fn y() {}' >>crates/game/lib.rs
check "a change under crates/ changes it" [ "$($key --worktree)" != "$dirty" ]
git checkout -q -- .

# pre-push, through real pushes to a bare remote.
git init -q --bare -b main "$tmp/remote.git"
git remote add origin "$tmp/remote.git"
# push <expected status> <text in stderr or ""> <description> <git push arguments...>
push() {
	local status=0 out want=$1 text=$2 what=$3
	shift 3
	out=$(git push -q "$@" 2>&1) || status=$?
	if [[ $status != "$want" || ($text != "" && $out != *"$text"*) ]]; then
		fail "$what: exit $status, said: $out"
	else
		ok "$what"
	fi
}
receipt() {
	mkdir -p "$receipts"
	printf 'key = %s\nkind = %s\n' "$1" "$2" >"$receipts/$1.$2"
}
tip=$($key HEAD)
push 1 "key $tip" "a push to main that touches crates/ without a receipt is refused" origin main
push 0 "" "a push of it to another branch passes" origin main:refs/heads/work
receipt "$tip" all
push 1 "wanted: a \`gate\` receipt" "a stale all receipt is refused" origin main
rm "$receipts/$tip.all"
receipt "$tip" gate
push 0 "" "with a gate receipt it passes" origin main
echo 'docs' >>docs/notes.md
git commit -q -am 'docs only'
push 0 "" "a docs-only push passes without a receipt" origin main
echo 'members = []' >>Cargo.toml
git commit -q -am 'a manifest change'
push 1 "Cargo.toml among them" "a push to main that touches Cargo.toml without a receipt is refused" origin main
receipt "$($key HEAD)" gate
push 0 "" "with a gate receipt it passes" origin main
echo 'fn other() {}' >>platform/lib.rs
git commit -q -am 'a platform change'
push 0 "" "a push that touches only other code passes without a receipt" origin main
echo 'fn w() {}' >>crates/game/lib.rs
git commit -q -am 'another game change'
tested=$($key HEAD)
receipt "$tested" gate
# Someone else's docs-only change reaches main first; the rebase onto it
# changes no input.
git clone -q "$tmp/remote.git" "$tmp/other"
(
	cd "$tmp/other"
	git config core.hooksPath tools/hooks
	echo 'theirs' >>README.md
	git commit -q -am 'their docs'
	git push -q origin main
)
git fetch -q origin
git rebase -q origin/main
check "a rebase that changes no input keeps the key" [ "$($key HEAD)" = "$tested" ]
push 0 "" "so its receipt still counts" origin main

# pre-commit.
mkdir -p "$tmp/install/Conquests/Art" "$tmp/install/Conquests/Saves"
head -c 4096 /dev/urandom >"$tmp/install/Conquests/Art/picture.pcx"
head -c 4096 /dev/urandom >"$tmp/install/Conquests/Saves/mine.SAV"
head -c 100 /dev/urandom >"$tmp/install/Conquests/Art/small.txt"
# commit <expected status> <text in stderr or ""> <description> [env NAME=VALUE...]
commit() {
	local status=0 out want=$1 text=$2 what=$3
	shift 3
	out=$(env "$@" git commit -q -m test 2>&1) || status=$?
	if [[ $status != "$want" || ($text != "" && $out != *"$text"*) ]]; then
		fail "$what: exit $status, said: $out"
	else
		ok "$what"
	fi
	# What a refused commit staged goes again, as it came.
	if ((status)); then git reset -q; fi
}
ln -s "$tmp" re
git add -f re
commit 1 "re: under re/" "a re link is refused"
git add -f re
commit 1 "re: a symbolic link" "and named a link"
rm re
mkdir -p build && echo 'object' >build/out.o
git add -f build/out.o
commit 1 "build/out.o: under re/, build*/" "a path under build/ is refused"
ln -s lib.rs crates/game/link.rs
git add crates/game/link.rs
commit 1 "crates/game/link.rs: a symbolic link" "a link elsewhere is refused"
rm crates/game/link.rs
head -c 307200 /dev/zero >crates/game/big.bin
git add crates/game/big.bin
commit 0 "" "a binary of exactly 300 KiB passes"
printf '\0' >>crates/game/big.bin
git add crates/game/big.bin
commit 1 "crates/game/big.bin: a binary of 307201 bytes, over 300 KiB" "one byte over the limit is refused"
rm crates/game/big.bin
cp "$tmp/install/Conquests/Art/picture.pcx" crates/game/picture.pcx
git add crates/game/picture.pcx
commit 1 "crates/game/picture.pcx: a copy of the game install's Conquests/Art/picture.pcx" \
	"a file copied from the install is refused" CIV3_DIR="$tmp/install"
git add crates/game/picture.pcx
commit 0 "" "and passes where no install is found"
git rm -q crates/game/picture.pcx
git commit -q -m 'no picture'
echo '/crates/game/lib.rs' >>.gitignore
git add .gitignore
commit 1 "crates/game/lib.rs: a tracked file that .gitignore matches" "a .gitignore that ignores a tracked file is refused"
git checkout -q -- .gitignore
head -c 307201 /dev/urandom >saves/big.SAV
cp "$tmp/install/Conquests/Saves/mine.SAV" saves/mine.SAV
cp "$tmp/install/Conquests/Art/small.txt" crates/game/small.txt
echo 'fn v() {}' >>crates/game/lib.rs
git add -A
commit 0 "" "an ordinary commit passes: a large save, a player's save from the install, a small file like one of the install's" \
	CIV3_DIR="$tmp/install"

# The agents' PreToolUse hook. agent <expected status> <command line>
agent() {
	local status=0 out json
	json=$(printf '%s' "$2" | sed -e 's/\\/\\\\/g' -e 's/"/\\"/g' -e 's/\t/\\t/g' | awk '{printf "%s%s", (NR > 1 ? "\\n" : ""), $0}')
	out=$(printf '{"session_id":"s","hook_event_name":"PreToolUse","tool_name":"Bash","tool_input":{"command":"%s","description":"x"}}' "$json" |
		"$repo/tools/hooks/agent-bash.sh" 2>&1) || status=$?
	if [[ $status != "$1" || ($1 == 0 && -n $out) || ($1 == 2 && $out != Refused:*) ]]; then
		fail "agent hook on: $2: exit $status, said: $out"
	else
		ok "agent hook $([[ $1 == 2 ]] && echo refuses || echo passes): ${2//$'\n'/\\n}"
	fi
}
for refused in \
	'git commit --no-verify -m x' \
	'git commit -n -m x' \
	'git commit -nm x' \
	'git commit -anm x' \
	'git commit -C HEAD -n' \
	'git commit --no-verif -m x' \
	'cd /tmp && git commit -q -n' \
	'git -C dir commit --no-verify' \
	'/usr/bin/git commit -n' \
	'git push --no-verify origin main' \
	'git merge --no-verify work' \
	'git -c core.hooksPath=/dev/null commit -m x' \
	'git -c CORE.HOOKSPATH=x push' \
	'git --config-env=core.hooksPath=HOOKS commit -m x' \
	'git config core.hooksPath /dev/null' \
	'git config --local core.hooksPath x' \
	'git config --unset core.hooksPath' \
	'git config set core.hooksPath x' \
	'git config unset core.hooksPath' \
	'GIT_CONFIG_COUNT=1 GIT_CONFIG_KEY_0=core.hooksPath GIT_CONFIG_VALUE_0=x git commit -m x' \
	"bash -c 'git commit -n -m x'" \
	"sh -lc 'git push --no-verify'" \
	'env FOO=1 git commit -n -m x' \
	'echo $(git commit -n -m x)' \
	'git status | cat; git commit -n' \
	"$(printf 'git status\ngit commit --no-verify -m x')"; do
	agent 2 "$refused"
done
for passed in \
	'git commit -m "-n"' \
	'git commit -mn' \
	'git commit -m x -- -n' \
	'git commit -F message.txt' \
	'git commit --amend --no-edit' \
	'git commit -m "do not use --no-verify"' \
	'git push -n origin main' \
	'git merge -n work' \
	'git config --get core.hooksPath' \
	'git config core.hooksPath' \
	'git config get core.hooksPath' \
	'git config user.name x' \
	'echo git commit --no-verify' \
	'grep -n -- --no-verify AGENTS.md' \
	'head -n 5 file && sed -n 1,5p file' \
	'tools/hooks/install.sh' \
	'# git commit -n' \
	"printf 'a\\tb\\n' \"quoted \\\\ text\"" \
	"$(printf 'cat > notes <<EOF\ngit commit --no-verify\nEOF\ngit status')" \
	"$(printf 'cat <<-\x27END\x27\n\tgit push --no-verify\n\tEND')"; do
	agent 0 "$passed"
done

# A check that fails refuses nothing: exit 2 would stop every command.
mkdir "$tmp/broken"
cp "$repo/tools/hooks/agent-bash.sh" "$tmp/broken/"
echo 'BEGIN {' >"$tmp/broken/agent-bash.awk"
status=0
echo '{"tool_input":{"command":"git commit -n"}}' | "$tmp/broken/agent-bash.sh" 2>/dev/null || status=$?
check "a broken check refuses nothing (exit 1)" [ "$status" = 1 ]

# install.sh: the hooks path in the repository's own configuration; a setting
# someone set otherwise stays.
inst=$tmp/install-sh
mkdir -p "$inst/tools"
cp -R "$repo/tools/hooks" "$inst/tools/hooks"
git -C "$inst" init -q -b main
"$inst/tools/hooks/install.sh" 2>"$tmp/install.err"
check "install.sh sets core.hooksPath" [ "$(git -C "$inst" config core.hooksPath)" = tools/hooks ]
git -C "$inst" config core.hooksPath custom/hooks
"$inst/tools/hooks/install.sh" 2>"$tmp/install.err"
check "install.sh leaves a setting someone set" [ "$(git -C "$inst" config core.hooksPath)" = custom/hooks ]
check "and says so" grep -q 'core.hooksPath is custom/hooks here' "$tmp/install.err"
"$inst/tools/hooks/install.sh" --quiet 2>"$tmp/install.err"
check "but not with --quiet" [ ! -s "$tmp/install.err" ]

if ((failures)); then
	echo "$failures failed"
	exit 1
fi
echo "all passed"
