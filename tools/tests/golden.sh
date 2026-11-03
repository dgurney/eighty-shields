#!/usr/bin/env bash
# Golden-master check: replays scripted sessions, most of them over saved
# games, in deterministic mode and prints game-state hashes, of memory and
# by value, with a hash of the screen at each, and a hash of each game the
# game saves itself during a session (its autosaves). Identical
# builds give identical output; a change in game behaviour (e.g. after a recompiler fix, or
# when a recompiled function is replaced by hand-written code) changes it.
# The state hashes cover guest memory (including rendered DIB sections), so
# they are only comparable between runs on the same machine and library
# versions. The value hashes cover the game's state as its typed views
# declare it, by value (civ3/state/value_hash.cpp), which does not depend on
# where memory is. A saved game is the game's state without most of that, so a
# function that allocates or lays out memory differently while the game
# behaves the same changes the state hashes but not the save. It is not free of
# memory noise either: some records carry memory the game never initialised
# (docs/re/saves.md, "What varies").
# The screen hashes cover what the game drew, which neither holds; its text
# is drawn with FreeType, so they too are of one machine.
#
#   tools/tests/golden.sh [--watch[=<session>,...]] [--sessions=<session>,...] [build dir [save dir]] > hashes.txt
#   tools/tests/golden.sh --list
#   diff baseline.txt hashes.txt
#
# With --watch first, the sessions play one at a time in a window, with
# sound, at the speed of a game played (CIV3R_WATCH), and --watch=battles,victory
# plays only those. They play the same game and print the same hashes.
# With a save dir, the saves are kept there as <session>.SAV, for
# tools/tests/savediff.py to show where they differ from a baseline's.
# With VALUE_DUMP_DIR set, each session writes the values its value hashes
# hash, with their paths, to <dir>/<session>/<n>_values.txt, for diffing.
# With GOLDEN_UNSET=ignore, a save hashes without the bytes the game saves
# without having set them (savediff.py --hash --unset, docs/re/saves.md,
# "What varies"), which a heap that lays out memory otherwise changes.
#
# The sessions are in tools/tests/golden-sessions.sh. With --sessions=<name>,...
# (before the build dir), only those play; --list prints each session on a
# line, without playing: its name, the files its results depend on (this
# script, the saves it plays) and its arguments, tab-separated, which
# stack-audit.sh keeps its logs by.
#
# The sessions that load a save open it from a folder of its own, so that the
# install's saves don't affect the hashes. The sessions only save by
# autosaving: the Save dialog opens on the install's Saves folder, whose
# listing would affect them.
#
# With STACK_AUDIT_DIR set, each session of a stack audit build writes its log
# there as <session>.tsv (tools/tests/stack-audit.sh), and with HEAP_AUDIT_DIR
# its heap audit's log there as <session>.tsv.
# With VALUE_COVERAGE_DIR set, each session writes its hashed memory and what
# its value hashes cover to <dir>/<session> (CIV3R_STATE_DUMP,
# CIV3R_VALUE_COVERAGE), for `python -m recomp value-coverage`; with HEAP_AUDIT_DIR
# on a stack audit build, the live heap blocks as well.
# With COVERAGE_DIR set, each session of a coverage build writes its counts
# there as <session>.tsv (tools/tests/coverage.sh).
# With SHADOW_DIR set, each session of a shadow build compares the functions
# that CIV3R_SHADOW names with their originals and writes the report there
# as <session>.txt (tools/tests/shadow.sh), and with RANGES_DIR too, the
# ranges record of its hand-written functions' inputs there as <session>.json
# (tools/tests/ranges.sh).
#
# Needs CIV3_DIR (the Civ3 Complete install the build was made from). Nothing in the install is
# modified: the save and all of the game's writes live in a temporary overlay.
# The sessions run at the same time, each in its own overlay, as many at once
# as there are CPUs, under the machine's lock for heavy work
# (tools/tests/heavy.sh). Each worker hashes its session's saves before
# taking another session; the final report stays in the sessions' order.
# Bash reads a script as it runs it: as one command, this one is read
# whole first, so that editing it during a run does not change the run.
{
set -euo pipefail

repo=$(cd "$(dirname "$0")/../.." && pwd)
# Under the lock, which runs this again with the same arguments, so before
# they are parsed; listing the sessions plays none and needs no lock.
case " $* " in
*" --list "*) ;;
*) source "$repo/tools/tests/heavy.sh" ;;
esac

watch= only= list=
while (($#)); do
	case $1 in
	--watch) watch=, ;;
	--watch=*) watch=",${1#--watch=}," ;;
	--sessions=*) only=",${1#--sessions=}," ;;
	--list) list=1 ;;
	*) break ;;
	esac
	shift
done
build=${1:-build}
saves=${2:-}

# The sessions, in golden-sessions.sh's order: each one's arguments
# (session_*[k]), and the line that --list prints for it.
session_name=() session_hashes=() session_save=() session_autosaves=() session_seed=() session_seeded=()
session_removes=() session_script=() session_line=()
session() {
	local name=$1 hashes=$2 save= autosaves=1 seed= seeded= removes= script= arg args=
	shift 2
	for arg; do
		case $arg in
		save=*) save=${arg#save=} ;;
		autosaves=*) autosaves=${arg#autosaves=} ;;
		seed=*) seed=${arg#seed=} ;;
		seeded=*) seeded=${arg#seeded=} ;;
		removes=*) removes=${arg#removes=} ;;
		script=*) script=${arg#script=} ;;
		*)
			echo "golden.sh: $name: unknown argument ${arg%%=*}" >&2
			exit 2
			;;
		esac
		args+=$'\t'$arg
	done
	session_name+=("$name") session_hashes+=("$hashes") session_save+=("$save") session_autosaves+=("$autosaves")
	session_seed+=("$seed") session_seeded+=("$seeded") session_removes+=("$removes") session_script+=("$script")
	session_line+=("$name"$'\t'"tools/tests/golden.sh tools/tests/savediff.py${save:+ $save}${seed:+ $seed}"$'\t'"$hashes$args")
}
source "$repo/tools/tests/golden-sessions.sh"
for name in ${only//,/ }; do
	if [[ " ${session_name[*]} " != *" $name "* ]]; then
		echo "golden.sh: no session $name" >&2
		exit 2
	fi
done
if [[ -n $list ]]; then
	printf '%s\n' "${session_line[@]}"
	exit 0
fi

: "${CIV3_DIR:?set CIV3_DIR to the Civilization III Complete install}"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

sha256() {
	if command -v sha256sum >/dev/null; then sha256sum "$1"; else shasum -a 256 "$1"; fi | cut -d' ' -f1
}

save_hash() {
	if [[ ${GOLDEN_UNSET:-} == ignore ]]; then
		python3 "$repo/tools/tests/savediff.py" --hash --unset "$1"
	else
		sha256 "$1"
	fi
}

# Whether --sessions or --watch left the session `name` out.
skipped() {
	[[ -n $only && $only != *",$1,"* ]] || [[ -n $watch && $watch != , && $watch != *",$1,"* ]]
}

# Plays the session k in $work/<name>: in the background, or watched, one
# after another.
play() {
	skipped "${session_name[$1]}" && return
	if [[ -z $watch ]]; then
		limit_jobs
		play_report "$1" &
	else
		play_report "$1"
	fi
}

play_report() {
	play_session "$1"
	# Hash saves while other sessions run, within the same job limit. Keep
	# the output per session so its order does not depend on completion.
	report "$1" >"$work/${session_name[$1]}.hashes"
	printf '%s\n' "$failed" >"$work/${session_name[$1]}.status"
}

# Plays the session's script over its save, unless it has none, with an
# overlay that starts with the autosaves of the years `seeded` (copies of
# `seed`) where it has them.
play_session() {
	local name=${session_name[$1]} save=${session_save[$1]} script=${session_script[$1]}
	local seed=${session_seed[$1]} seeded=${session_seeded[$1]} dir=$work/${session_name[$1]} display year
	# The overlay's own conquests.ini keeps the install's preferences out of the
	# run, and its "Latest Save" opens the Load dialog in a folder that holds only
	# this save, so the install's saves don't affect the hashes either. An empty
	# Hall of Fame (a line per score) hides the install's, and an empty
	# campaigns' record, which the game cannot map and so makes anew as it
	# starts (#165), the install's.
	mkdir -p "$dir/overlay/Conquests"
	[[ -n ${VALUE_DUMP_DIR:-} ]] && mkdir -p "$VALUE_DUMP_DIR/$name"
	[[ -n ${VALUE_COVERAGE_DIR:-} ]] && mkdir -p "$VALUE_COVERAGE_DIR/$name"
	: >"$dir/overlay/Conquests/HighScores.cv3"
	: >"$dir/overlay/Conquests/CampaignRecord.hof"
	if [[ -n $save ]]; then
		mkdir -p "$dir/overlay/Conquests/Saves/Golden"
		cp "$repo/$save" "$dir/overlay/Conquests/Saves/Golden/golden.SAV"
		printf '[Conquests]\r\nLatest Save=C:\\Civ3\\Conquests\\Saves\\Golden\\golden\r\n' \
			>"$dir/overlay/Conquests/conquests.ini"
	else
		printf '[Conquests]\r\n' >"$dir/overlay/Conquests/conquests.ini"
	fi
	# The autosaves the overlay starts with, of these years AD.
	if [[ -n $seeded ]]; then
		mkdir -p "$dir/overlay/Conquests/Saves/Auto"
		for year in $seeded; do
			cp "$repo/$seed" "$dir/overlay/Conquests/Saves/Auto/Conquests Autosave $year AD.SAV"
		done
	fi
	display=(SDL_VIDEO_DRIVER=offscreen SDL_AUDIO_DRIVER=dummy)
	if [[ -n $watch ]]; then
		# The scripts click where the game's screen is 1024x768, as on the
		# offscreen display, whatever the window.
		printf '[Display]\nGameWidth=1024\nGameHeight=768\n' >"$dir/civ3remaster.ini"
		display=(CIV3R_WATCH=1 "CIV3R_SETTINGS=$dir/civ3remaster.ini")
	fi
	if ! env "${display[@]}" CIV3R_DETERMINISTIC=1 \
		CIV3R_OVERLAY="$dir/overlay" CIV3R_SCRIPT="$script" CIV3_DIR="$CIV3_DIR" \
		${STACK_AUDIT_DIR:+"CIV3R_STACK_AUDIT=$STACK_AUDIT_DIR/$name.tsv"} \
		${HEAP_AUDIT_DIR:+"CIV3R_HEAP_AUDIT=$HEAP_AUDIT_DIR/$name.tsv"} \
		${COVERAGE_DIR:+"CIV3R_COVERAGE=$COVERAGE_DIR/$name.tsv"} \
		${SHADOW_DIR:+"CIV3R_SHADOW_LOG=$SHADOW_DIR/$name.txt"} \
		${RANGES_DIR:+"CIV3R_RANGES=$RANGES_DIR/$name.json"} \
		${VALUE_DUMP_DIR:+"CIV3R_VALUE_DUMP=$VALUE_DUMP_DIR/$name"} \
		${VALUE_COVERAGE_DIR:+"CIV3R_VALUE_COVERAGE=$VALUE_COVERAGE_DIR/$name"} \
		${VALUE_COVERAGE_DIR:+"CIV3R_STATE_DUMP=$VALUE_COVERAGE_DIR/$name"} \
		"$build/Civ3Remaster" >"$dir/log" 2>&1; then
		echo "the game failed" >"$dir/error"
	fi
}

# Prints the hashes of the session k that play() ran: its state hashes, of
# which there must be as many as it expects, each with its value and screen
# hashes, then
# those of its autosaves, of which there must be as many as it expects, and
# of the Hall of Fame and the campaigns' record that it left, but an empty
# one. A session that went otherwise prints what it has and fails, as does
# one that left the autosave it should have removed.
failed=0
report() {
	local name=${session_name[$1]} hashes=${session_hashes[$1]} expected=${session_autosaves[$1]}
	local removes=${session_removes[$1]} dir=$work/${session_name[$1]} found autosaves k
	skipped "$name" && return
	if [[ -e $dir/error ]]; then
		tail -20 "$dir/log" >&2
		echo "golden.sh: $name: $(cat "$dir/error")" >&2
		failed=1
		return
	fi
	found=$(grep -o '\(state\|value\|screen\) hash [0-9a-f]*' "$dir/log" || true)
	[[ -n $found ]] && sed "s/^/$name: /" <<<"$found"
	if [[ $(grep -c 'state hash' <<<"$found") -ne $hashes || $(grep -c 'value hash' <<<"$found") -ne $hashes ||
		$(grep -c 'screen hash' <<<"$found") -ne $hashes ]]; then
		tail -20 "$dir/log" >&2
		echo "golden.sh: $name: expected $hashes state, value and screen hashes" >&2
		failed=1
		return
	fi
	shopt -s nullglob
	autosaves=("$dir"/overlay/Conquests/Saves/Auto/*.SAV)
	shopt -u nullglob
	if [[ ${#autosaves[@]} -ne $expected ]]; then
		echo "golden.sh: $name: expected $expected autosaves, found ${#autosaves[@]}" >&2
		failed=1
		return
	fi
	for k in "${!autosaves[@]}"; do
		echo "$name: save $(save_hash "${autosaves[k]}") ${autosaves[k]##*/}"
		if [[ -n $saves ]]; then
			mkdir -p "$saves"
			if ((expected == 1)); then
				cp "${autosaves[k]}" "$saves/$name.SAV"
			else
				cp "${autosaves[k]}" "$saves/$name-$k.SAV"
			fi
		fi
	done
	for k in HighScores.cv3 CampaignRecord.hof; do
		[[ -s $dir/overlay/Conquests/$k ]] && echo "$name: file $(sha256 "$dir/overlay/Conquests/$k") $k"
	done
	if [[ -n $removes && -e $dir/overlay/Conquests/Saves/Auto/$removes ]]; then
		echo "golden.sh: $name: $removes is still there" >&2
		failed=1
	fi
	return 0
}

for k in "${!session_name[@]}"; do
	play "$k"
done
wait
for k in "${!session_name[@]}"; do
	name=${session_name[k]}
	skipped "$name" && continue
	if [[ ! -f $work/$name.status ]]; then
		echo "golden.sh: $name: session did not finish reporting" >&2
		failed=1
		continue
	fi
	cat "$work/$name.hashes"
	[[ $(<"$work/$name.status") == 0 ]] || failed=1
done
exit $failed
exit
}
