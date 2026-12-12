#!/usr/bin/env bash
# The heavy lock's controls (tools/tester/crates/golden/src/heavy.rs) on a
# lock, register and drain marker of its own (CIV3R_HEAVY_DIR), never the
# machine's: the watchdog ends a holder when memory is under its floor, with
# its message; the disk floor refuses a run; `golden stop` makes a new run
# refuse and `golden resume` lets it through; heavy.sh's limit_jobs stops
# starting jobs while the runs drain; `golden stop --now` ends a holder, a
# process of its run that left its tree (on Linux only), and a waiter. It needs
# nothing of the game: tools/tests/tool.sh
# builds the golden master's tool. golden gate runs it.
set -euo pipefail
repo=$(cd "$(dirname "$0")/../.." && pwd)
tool=$("$repo/tools/tests/tool.sh" --path)
tmp=$(mktemp -d)
trap 'kill $(cat "$tmp"/*.pid 2>/dev/null) 2>/dev/null || true; rm -rf "$tmp"' EXIT
# Not a run of the machine's lock, even when one runs this (golden gate); no
# limit unless a case sets one, so that the machine's own state decides
# nothing.
unset CIV3R_HEAVY CIV3R_HEAVY_OWNER CIV3R_HEAVY_PID
export CIV3R_HEAVY_DIR=$tmp CIV3R_MEM_FLOOR_MB=0 CIV3R_MEM_PRESSURE=0 CIV3R_DISK_FLOOR_MB=0
drain=$tmp/civ3r-heavy-$(id -u).drain
failures=0

fail() {
	echo "FAIL: $*"
	failures=$((failures + 1))
}

# expect <exit status> <text in the output> <description> <command>...
expect() {
	local want=$1 text=$2 what=$3 status=0 out
	shift 3
	out=$("$@" 2>&1) || status=$?
	if [[ $status != "$want" || $out != *"$text"* ]]; then
		fail "$what: exit $status, said: $out"
	else
		echo "ok: $what"
	fi
}

wait_for_exit() {
	local k
	for ((k = 0; k < 100; k++)); do
		kill -0 "$1" 2>/dev/null || return 0
		# A container's PID 1 may never reap a detached child. Its zombie
		# still passes kill -0 even though it has exited.
		[[ $(ps -o stat= -p "$1") == Z* ]] && return 0
		sleep 0.1
	done
	return 1
}

# Until the register has an entry in `state`, for what runs `what`.
until_registered() {
	local k
	for ((k = 0; k < 100; k++)); do
		grep -qlx "state $1" "$tmp/civ3r-heavy-$(id -u).d"/* 2>/dev/null && return 0
		sleep 0.1
	done
	return 1
}

if [[ -r /proc/meminfo ]]; then
	expect 74 "the heavy lock's watchdog ended the run memory test: available memory (MemAvailable) stayed under the floor" \
		"the watchdog ends a holder under the memory floor" \
		env CIV3R_MEM_FLOOR_MB=100000000 "$tool" golden lock memory test -- bash -c "echo \$\$ >$tmp/memory.pid; exec sleep 60"
	wait_for_exit "$(cat "$tmp/memory.pid")" || fail "the watchdog left the run's process"
fi

expect 74 "refused to start a heavy run: " "the disk floor refuses a run" \
	env CIV3R_DISK_FLOOR_MB=100000000 "$tool" golden lock disk test -- true

expect 0 "the heavy runs are draining" "golden stop" "$tool" golden stop
expect 0 "draining: \`golden stop\` was asked by pid" "golden lock --status shows the drain" "$tool" golden lock --status
expect 75 "refused: the heavy runs are draining" "a run refuses while they drain" "$tool" golden lock drained -- true
expect 0 "heavy runs may start again" "golden resume" "$tool" golden resume
expect 0 "" "a run starts once they resume" "$tool" golden lock resumed -- true

cat >"$tmp/jobs.sh" <<EOF
repo=$repo
source "\$repo/tools/tests/heavy.sh"
limit_jobs
sleep 0.3 &
touch "$drain"
limit_jobs
echo "not stopped"
EOF
expect 75 "drained after starting 1 jobs" "limit_jobs stops starting jobs" bash "$tmp/jobs.sh"
"$tool" golden resume >/dev/null

# A holder whose run has a process that left its tree (a new session, its
# parent ended), and a waiter. Only Linux finds a run's processes outside the
# holder's tree (by /proc), and macOS has no setsid.
left=
if [[ -d /proc/self ]] && command -v setsid >/dev/null; then
	left="(setsid bash -c 'echo \$\$ >$tmp/left.pid; exec sleep 60' </dev/null >/dev/null 2>&1 &)"
fi
"$tool" golden lock holder -- bash -c "echo \$\$ >$tmp/holder.pid
	$left
	exec sleep 60" >/dev/null 2>&1 &
golden_holder=$!
until_registered holding || fail "the holder never held the lock"
"$tool" golden lock waiter -- touch "$tmp/waiter-ran" >/dev/null 2>&1 &
golden_waiter=$!
until_registered waiting || fail "the waiter never waited"
until [[ -s $tmp/holder.pid ]]; do sleep 0.1; done
procs=("$golden_holder" "$(cat "$tmp/holder.pid")" "$golden_waiter")
if [[ -n $left ]]; then
	until [[ -s $tmp/left.pid ]]; do sleep 0.1; done
	procs+=("$(cat "$tmp/left.pid")")
fi
expect 0 "ended: waiting pid $golden_waiter" "golden stop --now" "$tool" golden stop --now
for p in "${procs[@]}"; do
	wait_for_exit "$p" || fail "golden stop --now left pid $p: $(ps -o args= -p "$p")"
done
status=0
wait "$golden_holder" || status=$?
((status != 0)) || fail "the ended holder exited 0"
# stop marks the drain before signalling. If the holder's lock is released
# before the signal reaches the waiter, acquire can refuse with DRAINED (75).
waited=0
wait "$golden_waiter" || waited=$?
((waited == 143 || waited == 75)) || fail "the waiter exited $waited (expected SIGTERM or a drain refusal)"
[[ ! -e $tmp/waiter-ran ]] || fail "the waiter ran its command"
"$tool" golden resume >/dev/null
((failures == 0)) || exit 1
echo "ok: golden stop --now ended the holder (exit $status), its run${left:+ (a process that left its tree too)} and the waiter (exit $waited)"
