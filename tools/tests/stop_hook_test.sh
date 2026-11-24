#!/usr/bin/env bash
# tools/hooks/stop-hook.sh against made-up processes and sessions: it refuses
# for a run of its own session (by environment, by descent from the agent's
# process, by the heavy lock's register) and names it, and lets the turn end for
# another session's run, a register entry whose process ended or whose pid
# another process has now, and no run.
# ctest runs it (CMakeLists.txt).
set -euo pipefail
repo=$(cd "$(dirname "$0")/../.." && pwd)
hook=$repo/tools/hooks/stop-hook.sh
tmp=$(mktemp -d)
pids=()
trap 'stop_all; rm -rf "$tmp"' EXIT
export STOP_HOOK_REGISTER=$tmp/register
mkdir "$STOP_HOOK_REGISTER"
failures=0

# Starts a process in the background, with no agent's session in its
# environment but the assignments given, and waits until it runs as `name`.
start() {
	local name=$1
	shift
	env -u CLAUDE_CODE_SESSION_ID -u CODEX_THREAD_ID "$@" >/dev/null 2>&1 &
	last=$!
	pids+=("$last")
	until [[ $(ps -o args= -p "$last") == *"$name"* ]]; do
		sleep 0.05
	done
}

# Ends the processes started and theirs.
stop_all() {
	((${#pids[@]})) || return 0
	local tree=("${pids[@]}") i=0
	while ((i < ${#tree[@]})); do
		tree+=($(pgrep -P "${tree[i]}" || true))
		i=$((i + 1))
	done
	kill "${tree[@]}" 2>/dev/null || true
	wait 2>/dev/null || true
	pids=()
}

# expect <exit status> <text in stderr or ""> <description> <provider> <session> [agent pid]
expect() {
	local status=0 out
	out=$(printf '{"session_id": "%s", "hook_event_name": "Stop", "stop_hook_active": true}' "$5" |
		env -u CLAUDE_PID ${6:+CLAUDE_PID=$6} "$hook" "$4" 2>&1 >/dev/null) || status=$?
	if [[ $status != "$1" || ($2 != "" && $out != *"$2"*) || ($1 == 0 && -n $out) ]]; then
		echo "FAIL: $3: exit $status, said: $out"
		failures=$((failures + 1))
	else
		echo "ok: $3"
	fi
}

# Whether `exec -a` names a process as `ps` shows it. Under qemu-user's binfmt
# handler without its preserve-argv[0] flag (tools/tests/container.sh's arm64)
# `ps` shows `qemu-aarch64-static /usr/bin/sleep 60` instead, and a multi-call
# coreutils won't run as another name: the cases of a made-up ninja can't run.
named=
bash -c 'exec -a civ3r-probe sleep 5' >/dev/null 2>&1 &
probe=$!
# Until it is neither this script's fork nor the bash before its exec.
self=$(ps -o args= -p $$)
while args=$(ps -o args= -p "$probe") && [[ $args == "$self" || $args == *"exec -a"* ]]; do
	sleep 0.05
done
[[ $args == civ3r-probe* ]] && named=1
kill "$probe" 2>/dev/null || true
wait "$probe" 2>/dev/null || true
[[ -n $named ]] || echo "skip: \`exec -a\` doesn't name a process here (${args:-it ended}), so the cases of a made-up ninja don't run"

expect 0 "" "no run" claude s1

if [[ -n $named && -d /proc/self ]]; then
	start ninja CLAUDE_CODE_SESSION_ID=s1 bash -c 'exec -a ninja sleep 60'
	ninja=$last
	expect 2 "pid $ninja, running" "the session's ninja" claude s1
	expect 0 "" "another session's ninja" claude s2
	expect 0 "" "Codex's session of the same name" codex s1
	stop_all

	start sleep CODEX_THREAD_ID=c1 bash -c 'exec sleep 60'
	expect 0 "" "a process that is no run" codex c1
	start ninja CODEX_THREAD_ID=c1 bash -c 'exec -a ninja sleep 60'
	expect 2 "ninja 60" "a Codex session's ninja" codex c1
	stop_all
fi

# The agent's process starts a script of tools/tests, which starts ninja: only
# the script is named.
if [[ -n $named ]]; then
	mkdir -p "$tmp/tools/tests"
	printf 'exec -a ninja sleep 60 &\nwait\n' >"$tmp/tools/tests/fake.sh"
	start "wait" bash -c "bash $tmp/tools/tests/fake.sh & wait"
	agent=$last
	# Not `grep -q`: it exits at the match while `ps` still writes, and under
	# pipefail the SIGPIPE that ends `ps` fails the pipeline (macOS's `ps` writes
	# more than a pipe holds).
	until ps -eo args= | grep '^ninja 60' >/dev/null; do
		sleep 0.05
	done
	expect 2 "tools/tests/fake.sh" "a script the agent's process started" claude s1 "$agent"
	out=$(echo '{"session_id": "s1"}' | CLAUDE_PID=$agent "$hook" claude 2>&1 || true)
	if [[ $out == *"ninja 60"* ]]; then
		echo "FAIL: a run under another is named: $out"
		failures=$((failures + 1))
	fi
	expect 0 "" "another agent's script" claude s1 1
	stop_all
fi

start sleep bash -c 'exec sleep 60'
printf 'state waiting\nwhat golden check build\ncwd /x\nsince 0\nsession s3\n' >"$STOP_HOOK_REGISTER/$last"
expect 2 "waiting for the heavy lock: golden check build" "the session's waiter for the lock" claude s3
expect 0 "" "another session's waiter for the lock" claude s4
printf 'state holding\nwhat golden check build\ncwd /x\nsince 0\nsession s3\n' >"$STOP_HOOK_REGISTER/$last"
expect 2 "holding the heavy lock" "the session's holder of the lock" claude s3
if [[ -r /proc/$last/stat ]]; then
	stat=$(</proc/$last/stat)
	# shellcheck disable=SC2086 # the fields after the command's name
	set -- ${stat##*) }
	start=${20}
else
	start=$(ps -o lstart= -p "$last" | sed 's/^ *//; s/ *$//')
fi
printf 'state holding\nstart %s\nwhat golden check build\ncwd /x\nsince 0\nsession s3\n' "$start" >"$STOP_HOOK_REGISTER/$last"
expect 2 "holding the heavy lock" "the holder of the lock, with its start time" claude s3
printf 'state holding\nstart 1\nwhat golden check build\ncwd /x\nsince 0\nsession s3\n' >"$STOP_HOOK_REGISTER/$last"
expect 0 "" "a register entry whose pid another process has now" claude s3
if [[ -e $STOP_HOOK_REGISTER/$last ]]; then
	echo "FAIL: the entry of a pid used again is left"
	failures=$((failures + 1))
fi
stop_all
expect 0 "" "a register entry whose process ended" claude s3
if [[ -e $STOP_HOOK_REGISTER/$last ]]; then
	echo "FAIL: the ended process's entry is left"
	failures=$((failures + 1))
fi

((failures == 0))
