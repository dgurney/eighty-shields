#!/usr/bin/env bash
# The agents' Stop hook: refuses to let an agent end its turn while a build, a
# test or a heavy run that its session started still runs or waits for the heavy
# lock (AGENTS.md, "Don't end a turn"; docs/testing.md, "The stop hook").
# .claude/settings.json runs it as `stop-hook.sh claude`, .codex/hooks.json as
# `stop-hook.sh codex`, with the hook's input on stdin. It exits 2 with the runs
# on stderr to refuse, and 0 with no output to let the turn end.
#
# A process is the session's when its environment names the session (Claude
# Code gives every command it runs CLAUDE_CODE_SESSION_ID, Codex
# CODEX_THREAD_ID; read from /proc on Linux, which setsid and nohup leave
# alone), when it descends from Claude Code's process (CLAUDE_PID; Codex serves
# many sessions from one process), or when its entry in the heavy lock's
# register names the session (tools/tester/crates/golden/src/heavy.rs). The
# working directory decides nothing: sessions share checkouts. An entry whose
# pid another process has now (its start time differs) is the ended one's.
#
# It needs nothing built, only bash (3.2 too), ps and, on Linux, grep.

case ${1:-} in
claude) var=CLAUDE_CODE_SESSION_ID root=${CLAUDE_PID:-} ;;
codex) var=CODEX_THREAD_ID root= ;;
*)
	echo "usage: stop-hook.sh claude|codex < the hook's input" >&2
	exit 1
	;;
esac

input=$(cat)
re='"session_id"[[:space:]]*:[[:space:]]*"([^"]+)"'
[[ $input =~ $re ]] || exit 0
session=${BASH_REMATCH[1]}

# Indexed by pid (sparse): bash 3.2 has no associative arrays.
parent=() etime=() args=()
while read -r pid ppid time rest; do
	parent[pid]=$ppid etime[pid]=$time args[pid]=$rest
done < <(ps -eo pid=,ppid=,etime=,args= -ww)

skip=()
p=$$
while [[ -n $p && $p -gt 1 ]]; do
	skip[p]=1
	p=${parent[p]:-}
done

script_re='^[^ ]*(sh|python[0-9.]*)( -[^ ]*)* ([^ ]*/)?tools/tests/[^/ ]+\.(sh|py)( |$)'
cargo_re=' (build|b|test|t|run|r) '
is_run() {
	local exe=${1%% *}
	case ${exe##*/} in
	ninja | ctest | civ3-tester | civ3-golden | recomp) return 0 ;;
	cmake) [[ " $1 " == *" --build "* ]] ;;
	cargo) [[ " $1 " =~ $cargo_re ]] ;;
	*) [[ $1 =~ $script_re ]] ;;
	esac
}

owned() {
	if [[ -r /proc/$1/environ ]] && grep -qzxF "$var=$session" "/proc/$1/environ" 2>/dev/null; then
		return 0
	fi
	[[ -n $root ]] || return 1
	local p=${parent[$1]:-}
	while [[ -n $p && $p -gt 1 ]]; do
		[[ $p == "$root" ]] && return 0
		p=${parent[p]:-}
	done
	return 1
}

# When a process started, as heavy.rs records it in the register: field 22
# of /proc/<pid>/stat on Linux, ps's lstart elsewhere.
started() {
	local stat
	if [[ -r /proc/$1/stat ]]; then
		stat=$(<"/proc/$1/stat") || return 0
		# shellcheck disable=SC2086 # the fields after the command's name
		set -- ${stat##*) }
		echo "${20}"
	else
		ps -o lstart= -p "$1" 2>/dev/null | {
			read -r stat
			echo "$stat"
		}
	fi
}

found=() lines=()
note() {
	found[$1]=1
	local text=$2
	((${#text} > 300)) && text="${text:0:300}..."
	lines+=("  pid $1, running ${etime[$1]:-briefly}, $text")
}

# STOP_HOOK_REGISTER is for tools/tests/stop_hook_test.sh.
register=${STOP_HOOK_REGISTER:-/tmp/civ3r-heavy-$(id -u).d}
for f in "$register"/*; do
	[[ -f $f ]] || continue
	name=${f##*/}
	pid=${name%%.*}
	[[ $pid =~ ^[0-9]+$ ]] || continue
	if ! kill -0 "$pid" 2>/dev/null; then
		# Its process ended without removing it, killed perhaps.
		rm -f "$f"
		continue
	fi
	[[ $name == "$pid" && -z ${skip[pid]:-} ]] || continue
	state= start= what= cwd= mine=
	while read -r key value; do
		case $key in
		state) state=$value ;;
		start) start=$value ;;
		what) what=$value ;;
		cwd) cwd=$value ;;
		session) [[ $value == "$session" ]] && mine=1 ;;
		esac
	done <"$f"
	if [[ -n $start && $start != "$(started "$pid")" ]]; then
		rm -f "$f"
		continue
	fi
	if [[ -n $mine ]] || owned "$pid"; then
		[[ $state == holding ]] && state="holding the heavy lock" || state="waiting for the heavy lock"
		note "$pid" "$state: $what (in $cwd)"
	fi
done

# Only the outermost process of a run: ninja under `cmake --build`, cargo's
# compilers, the tester under a script.
runs=()
for pid in "${!args[@]}"; do
	[[ -z ${skip[pid]:-} && -z ${found[pid]:-} ]] && is_run "${args[pid]}" && owned "$pid" && runs[pid]=1
done
for pid in "${!runs[@]}"; do
	p=${parent[pid]:-}
	while [[ -n $p && $p -gt 1 && -z ${runs[p]:-}${found[p]:-} ]]; do
		p=${parent[p]:-}
	done
	[[ -n $p && $p -gt 1 ]] || note "$pid" "${args[pid]}"
done

((${#lines[@]})) || exit 0
{
	echo "This session's runs are still going, so the turn can't end yet:"
	printf '%s\n' "${lines[@]}"
	echo "Wait for each to end: with the harness's wait for a background task you started, or in the foreground with \`tail --pid=<pid> -f /dev/null\` and a long timeout. Stop one that is no longer needed (\`kill <pid>\`)."
} >&2
exit 2
