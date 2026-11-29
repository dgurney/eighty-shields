#!/usr/bin/env bash
# Exercises the CMake launcher and golden workers on a private slot pool.
set -euo pipefail
slot=$1
repo=$(cd "$(dirname "$0")/../.." && pwd)
golden=$("$repo/tools/tests/tool.sh" --path)
tmp=$(mktemp -d)
cleanup() {
	local pid
	for pid in $(jobs -pr); do kill "$pid" 2>/dev/null || true; done
	if [[ -s $tmp/child.pid ]]; then kill "$(cat "$tmp/child.pid")" 2>/dev/null || true; fi
	rm -rf "$tmp"
}
trap cleanup EXIT
unset CIV3R_HEAVY CIV3R_HEAVY_OWNER CIV3R_HEAVY_PID
export CIV3R_SLOT_DIR=$tmp/pool CIV3R_SLOTS=2 CIV3R_SLOT_MEM_FLOOR_MB=0
export CIV3R_HEAVY_DIR=$tmp CIV3R_MEM_FLOOR_MB=0 CIV3R_MEM_PRESSURE=0 CIV3R_DISK_FLOOR_MB=0
export CIV3R_GOLDEN_WORK=$tmp

ready() {
	local i
	for ((i = 0; i < 300; ++i)); do
		[[ -e $1 ]] && return
		sleep 0.02
	done
	echo "timed out waiting for $1" >&2
	return 1
}

blocked() {
	sleep 0.2
	if [[ -e $1 ]]; then
		echo "admitted too early: $1" >&2
		return 1
	fi
}

hold='touch "$1"; while [ ! -e "$2" ]; do sleep 0.02; done'

# Only two separate jobs can run before the barrier opens.
for i in {1..8}; do "$slot" sh -c "$hold" sh "$tmp/running-$i" "$tmp/release" & done
count=0
for ((i = 0; i < 300; ++i)); do
	markers=( "$tmp"/running-* )
	count=${#markers[@]}
	((count >= 2)) && break
	sleep 0.02
done
(( count == 2 ))
sleep 0.2
markers=( "$tmp"/running-* )
(( ${#markers[@]} == 2 ))
touch "$tmp/release"
wait
markers=( "$tmp"/running-* )
(( ${#markers[@]} == 8 ))

# Force a larger-budget job into slot one, then free slot zero.
CIV3R_SLOTS=1 "$slot" sh -c "$hold" sh "$tmp/zero" "$tmp/zero-release" &
zero=$!
ready "$tmp/zero"
"$slot" sh -c "$hold" sh "$tmp/one" "$tmp/one-release" &
one=$!
ready "$tmp/one"
touch "$tmp/zero-release"
wait "$zero"

# A whole-pool job waits for slot one and then excludes larger-budget jobs.
CIV3R_SLOTS=1 "$slot" --slots=all sh -c "$hold" sh "$tmp/all" "$tmp/all-release" &
all=$!
blocked "$tmp/all"
touch "$tmp/one-release"
wait "$one"
ready "$tmp/all"
"$slot" touch "$tmp/after-all" &
single=$!
blocked "$tmp/after-all"
CIV3R_SLOTS=0 "$slot" true
touch "$tmp/all-release"
wait "$all" "$single"
[[ -f $tmp/after-all ]]

[[ $("$slot" --slots=all --lto printf '%s\n' -flto=auto) == -flto=2 ]]
[[ $("$slot" --slots=all --lto printf '%s\n' -flto=thin) == $'-flto=thin\n-flto-jobs=2' ]]
CIV3R_SLOTS=0 "$slot" --slots=all --lto sh -c '[ "$1" = -flto=auto ]' sh -flto=auto

# An exec'd child keeps the slot after its parent is killed. Killing the
# last holder makes it available immediately.
export CIV3R_SLOTS=1
"$slot" sh -c 'sh -c "echo \$\$ > \"$1\"; exec sleep 60" & wait' sh "$tmp/child.pid" &
parent=$!
ready "$tmp/child.pid"
child=$(cat "$tmp/child.pid")
kill -KILL "$parent"
wait "$parent" 2>/dev/null || true
"$slot" touch "$tmp/after-kill" &
single=$!
blocked "$tmp/after-kill"
kill -KILL "$child"
rm "$tmp/child.pid"
ready "$tmp/after-kill"
wait "$single"

# A first request takes the freed slot ahead of a single one that waited
# longer.
"$slot" sh -c "$hold" sh "$tmp/held" "$tmp/held-release" &
held=$!
ready "$tmp/held"
"$slot" touch "$tmp/plain" &
plain=$!
blocked "$tmp/plain"
"$slot" --first sh -c "$hold" sh "$tmp/first" "$tmp/first-release" &
first=$!
blocked "$tmp/first"
touch "$tmp/held-release"
wait "$held"
ready "$tmp/first"
blocked "$tmp/plain"
touch "$tmp/first-release"
wait "$first" "$plain"
[[ -f $tmp/plain ]]

if [[ $(uname) == Linux ]]; then
	export CIV3R_SLOTS=2 CIV3R_SLOT_MEM_FLOOR_MB=99999999999
	"$slot" sh -c "$hold" sh "$tmp/low-memory" "$tmp/memory-release" &
	first=$!
	ready "$tmp/low-memory"
	"$slot" touch "$tmp/after-memory" &
	second=$!
	blocked "$tmp/after-memory"
	CIV3R_SLOT_MEM_FLOOR_MB=0 "$slot" true
	touch "$tmp/memory-release"
	wait "$first" "$second"
	[[ -f $tmp/after-memory ]]

	# A normal link can run alone under sustained low memory.
	"$slot" --slots=2 sh -c "$hold" sh "$tmp/low-link" "$tmp/link-release" &
	link=$!
	ready "$tmp/low-link"
	CIV3R_SLOT_MEM_FLOOR_MB=0 "$slot" touch "$tmp/after-link" &
	single=$!
	blocked "$tmp/after-link"
	touch "$tmp/link-release"
	wait "$link" "$single"
	[[ -f $tmp/after-link ]]
fi

export CIV3R_SLOTS=1 CIV3R_SLOT_MEM_FLOOR_MB=0 CIV3_REPO=$tmp
mkdir -p "$tmp/tools/tests" "$tmp/build"
printf '%s\n' 'session one 0 autosaves=0 script=quit' >"$tmp/tools/tests/golden-sessions.txt"
cat >"$tmp/build/Civ3Remaster" <<'EOF'
#!/bin/sh
touch "$SLOT_TEST_PLAYED"
EOF
chmod +x "$tmp/build/Civ3Remaster"
export SLOT_TEST_PLAYED=$tmp/played

# A real golden worker waits on the C launcher, and the heavy drain
# cancels its wait without making the stand-alone launcher honor the drain.
"$slot" sh -c "$hold" sh "$tmp/golden-blocked" "$tmp/golden-release" &
blocker=$!
ready "$tmp/golden-blocked"
"$golden" golden "$tmp/build" >"$tmp/golden.log" 2>&1 &
runner=$!
ready "$tmp/civ3r-heavy-$(id -u).d/$runner"
blocked "$SLOT_TEST_PLAYED"
"$golden" golden stop
result=0
wait "$runner" || result=$?
if [[ $result != 75 ]]; then cat "$tmp/golden.log" >&2; exit 1; fi
touch "$tmp/golden-release"
wait "$blocker"
"$slot" true
"$golden" golden resume
"$golden" golden "$tmp/build"
[[ -f $SLOT_TEST_PLAYED ]]
