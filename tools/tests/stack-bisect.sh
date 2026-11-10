#!/usr/bin/env bash
# Finds the reads that a poison of the stack or heap audit (docs/re/stack.md,
# "What the reads change"; docs/re/heap.md) changes a session through: plays
# one of tools/tests/stack-audit.sh's sessions on a stack audit build clean
# and poisoned, as `stack-audit.sh --verdict` does (tools/tests/audit-play.sh),
# and if the value and screen hashes or the saves differ, finds each reading
# instruction whose poisoning alone changes them, by limiting the poison to
# ranges of them (CIV3R_STACK_AUDIT_POISON_AT; for heap:, the calls that
# allocated the blocks read, CIV3R_HEAP_AUDIT_POISON_SITES):
#
#   tools/tests/stack-bisect.sh <build> <out> <session> <poison>
#
# The poison is one of stack-poison.sh's: stack:<byte>, registers:<byte> or
# heap:<byte>. The candidates are what the session's logs, clean and
# poisoned, list: the readers of dead stack, the merges' readers, or the
# allocating calls of the blocks read. They are split into as many ranges
# as there are CPUs, all played at once under the machine's lock for heavy
# work (tools/tests/heavy.sh), and each range that changes the session is
# split again, until a range is one reader, or none of its parts changes the
# session alone: then the reads change it only together, and the range is
# what it gives. The game being deterministic, a range changes the session or
# not, whatever else runs.
#
# Prints each reader or range with what it changed (its hash lines and saves
# that differ from the clean run's) and keeps the clean run's results in
# <out>/clean, the poisoned one's in <out>/poisoned and each reader's or
# range's in <out>/<from>-<to>, with `savediff` of its saves against the
# clean ones in savediff.txt. A poisoned game that plays longer than
# STACK_BISECT_TIMEOUT seconds (1200 by default) is stopped and counts as
# changed: the poison made it go otherwise, as it did #328's run that did not
# end. Needs CIV3_DIR. Exits 0 if the poison changes nothing, 1 if it does
# or a game failed.
# Bash reads a script as it runs it: as one command, this one is read
# whole first, so that editing it during a run does not change the run.
{
set -euo pipefail

repo=$(cd "$(dirname "$0")/../.." && pwd)
# Under the lock, which runs this again with the same arguments: before
# they are parsed.
source "$repo/tools/tests/heavy.sh"
source "$repo/tools/tests/audit-play.sh"
usage="usage: $0 <build> <out> <session> stack:<byte>|registers:<byte>|heap:<byte>"
if (($# != 4)); then
	echo "$usage" >&2
	exit 2
fi
build=$(cd "$1" && pwd) out=$2 session=$3 poison=$4
: "${CIV3_DIR:?set CIV3_DIR to the Civilization III Complete install}"
if ! grep -q '^CIV3_STACK_AUDIT:BOOL=ON' "$build/CMakeCache.txt"; then
	echo "stack-bisect.sh: $build is not a stack audit build (-DCIV3_STACK_AUDIT=ON)" >&2
	exit 2
fi
case $poison in
stack:* | registers:*) var=CIV3R_STACK_AUDIT_POISON value=$poison at=CIV3R_STACK_AUDIT_POISON_AT ;;
heap:*) var=CIV3R_HEAP_AUDIT_POISON value=${poison#heap:} at=CIV3R_HEAP_AUDIT_POISON_SITES ;;
*)
	echo "$usage" >&2
	exit 2
	;;
esac
limit=${STACK_BISECT_TIMEOUT:-1200}
mkdir -p "$out"
out=$(cd "$out" && pwd)
# What an earlier bisect kept there.
rm -rf "$out/clean" "$out/poisoned" "$out"/[0-9a-f]*-[0-9a-f]*
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

tool=$("$repo/tools/tests/tool.sh" --path)
audit_sessions "$work/sessions"
line=$(awk -F '\t' -v n="$session" '$1 == n' "$work/sessions")
if [[ -z $line ]]; then
	echo "stack-bisect.sh: no session $session (\`golden list\`, or load-<save> for a save of saves/)" >&2
	exit 2
fi
files=$(cut -f2 <<<"$line")
# What a game run under `timeout` needs of this shell.
export repo build tool CIV3_DIR audit_golden

# play <tag> <mode> [<from>-<to>]: plays the session into $work/<tag>, clean
# if the tag is, else poisoned (in the range, if one is given), and writes
# its outcome, the lines the verdict compares, there. A poisoned game stopped
# for its time has an outcome that says so.
play() {
	local tag=$1 mode=$2 range=${3:-} dir=$work/$1 set=() status=0
	if [[ $tag != clean* ]]; then
		set=("$var=$value")
		[[ -n $range ]] && set+=("$at=$range")
	fi
	mkdir -p "$dir"
	# Its own process group, so that the time limit stops the game too.
	env -u CIV3R_STACK_AUDIT_POISON -u CIV3R_HEAP_AUDIT_POISON -u CIV3R_STACK_AUDIT_POISON_AT \
		-u CIV3R_HEAP_AUDIT_POISON_SITES "${set[@]}" \
		timeout -k 10 "$([[ $tag == clean* ]] && echo 0 || echo "$limit")" \
		bash -c 'set -euo pipefail; source "$repo/tools/tests/audit-play.sh"; audit_play "$@"' stack-bisect.sh \
		"$mode" "$session" "$files" "$dir" </dev/null 2>"$dir.err" || status=$?
	if ((status == 124 || status == 137)); then
		echo "did not end in ${limit}s" >"$dir/outcome"
		return
	elif ((status)); then
		cat "$dir.err" >&2
		echo "stack-bisect.sh: $tag: the game failed" >&2
		return 1
	fi
	{
		grep -v ' state hash ' "$dir/result/golden.txt" || true
		# The golden master's sessions' hashes have their saves'.
		[[ $audit_golden == *" $session "* ]] && return
		local save
		for save in "$dir/result/saves"/*; do
			[[ -e $save ]] && echo "save ${save##*/} $(sha256sum <"$save" | cut -d' ' -f1)"
		done
	} >"$dir/outcome"
}

# Plays the tags given as "<tag> <mode> [<range>]" at once, as many at a
# time as there are CPUs; fails if one of them did.
play_all() {
	local pids=() spec failed=0 pid
	for spec in "$@"; do
		limit_jobs
		# shellcheck disable=SC2086 # the words of the spec
		play $spec &
		pids+=($!)
	done
	for pid in "${pids[@]}"; do
		wait "$pid" || failed=1
	done
	return $failed
}

# What the tag's outcome has that the clean one's has not.
changed() {
	diff --changed-group-format='%>' --unchanged-group-format='' "$work/clean/outcome" "$work/$1/outcome" || true
}

# Keeps the tag's results as <out>/<name>, with its saves' differences from
# the clean ones.
keep() {
	local tag=$1 name=$2 save other status
	mkdir -p "$out/$name"
	[[ -d $work/$tag/result ]] && cp -R "$work/$tag/result/." "$out/$name"
	cp "$work/$tag/outcome" "$out/$name"
	for save in "$out/$name/saves"/*; do
		[[ -e $save ]] || continue
		other=$work/clean/result/saves/${save##*/}
		[[ -f $other ]] && cmp -s "$other" "$save" && continue
		status=0
		"$tool" savediff "$other" "$save" >>"$out/$name/savediff.txt" 2>&1 || status=$?
	done
}

start=$SECONDS games=0
echo "$session under $poison: playing it clean and poisoned"
play_all "clean verdict" "poisoned verdict" "clean-logs logs" "poisoned-logs logs"
games=$((games + 4))
keep clean clean
keep poisoned poisoned
if [[ -z $(changed poisoned) ]]; then
	echo "$session under $poison: the hashes and saves are the same as without it"
	exit 0
fi
echo "$session under $poison changes:"
changed poisoned | sed 's/^/  /'

# The candidates, by address: 8 hex digits, so that their order as text is
# their order as numbers.
cands=()
# A poisoned game stopped for its time wrote no log.
for tag in clean-logs poisoned-logs; do
	log=$work/$tag/result/$session.tsv
	[[ $poison == heap:* ]] && log=$work/$tag/result/heap/$session.tsv
	[[ -f $log ]] || continue
	case $poison in
	stack:*) awk -F '\t' '$1 == "stack" && $2 == "dead" { print $4 }' "$log" ;;
	registers:*) awk -F '\t' '$1 == "register" && $2 == "merge" { print $4 }' "$log" ;;
	heap:*) awk -F '\t' '$1 == "heap" { print $7 }' "$log" ;;
	esac
done | sort -u >"$work/candidates"
mapfile -t cands <"$work/candidates"
n=${#cands[@]}
if ((n == 0)); then
	echo "stack-bisect.sh: the logs list nothing $poison poisons" >&2
	exit 1
fi
echo "$n candidates, from 0x${cands[0]} to 0x${cands[n - 1]}"

# The range of candidates [i, j): from the first to just after the last, so
# that one candidate's range is that instruction or call alone.
range() { printf '%x-%x' "$((16#${cands[$1]}))" "$((16#${cands[$2 - 1]} + 1))"; }

# Each range that changes the session, as "i j", split into as many parts as
# keep the CPUs busy, at least two. `owner` names the tag that played a
# range, for one whose parts change nothing alone: the first, all of them,
# has the poisoned run's, which poisoned every reader.
todo=("0 $n") level=0 found=0
declare -A owner=()
while ((${#todo[@]})); do
	level=$((level + 1))
	per=$(((civ3r_jobs + ${#todo[@]} - 1) / ${#todo[@]}))
	((per < 2)) && per=2
	specs=() parts=()
	for t in "${!todo[@]}"; do
		read -r i j <<<"${todo[t]}"
		m=$((j - i < per ? j - i : per))
		for ((q = 0; q < m; q++)); do
			a=$((i + (j - i) * q / m)) b=$((i + (j - i) * (q + 1) / m))
			parts+=("$t $a $b")
			specs+=("p$level-${#parts[@]} verdict $(range "$a" "$b")")
		done
	done
	echo "level $level: ${#parts[@]} ranges of the ${#todo[@]} that change it"
	play_all "${specs[@]}"
	games=$((games + ${#parts[@]}))
	next=()
	for t in "${!todo[@]}"; do
		any=0
		for k in "${!parts[@]}"; do
			read -r p a b <<<"${parts[k]}"
			((p == t)) || continue
			tag=p$level-$((k + 1))
			if [[ -z $(changed "$tag") ]]; then
				rm -rf "${work:?}/$tag"
				continue
			fi
			any=1
			if ((b - a > 1)); then
				next+=("$a $b")
				owner["$a $b"]=$tag
				continue
			fi
			found=$((found + 1))
			echo "0x${cands[a]} changes it alone:"
			changed "$tag" | sed 's/^/  /'
			keep "$tag" "$(range "$a" "$b")"
		done
		if ((!any)); then
			read -r i j <<<"${todo[t]}"
			tag=${owner["$i $j"]:-poisoned}
			found=$((found + 1))
			echo "0x${cands[i]} to 0x${cands[j - 1]} ($((j - i)) candidates) change it only together:"
			changed "$tag" | sed 's/^/  /'
			keep "$tag" "$(range "$i" "$j")"
		fi
	done
	todo=("${next[@]}")
done
echo "$session under $poison: $found readers or ranges, $games games, ran in $((SECONDS - start))s"
exit 1
exit
}
