# The stack audit's sessions (docs/re/stack.md, "The runs") and how one of
# them is played, for tools/tests/stack-audit.sh and stack-bisect.sh, which
# source it, so that a bisect plays a session as the runs it bisects did.
# It needs $repo, $build (a stack audit build), $tool (`tool.sh --path`) and
# CIV3_DIR. The audits' poison options are the game's, from the environment;
# their logs are the mode's alone, each session's its own.
unset CIV3R_STACK_AUDIT CIV3R_HEAP_AUDIT STACK_AUDIT_DIR HEAP_AUDIT_DIR

# load-<save>'s script: the save loaded, then saved again.
audit_load="wait idle;click 287 425;wait idle;click 287 425;wait idle;click 622 557;wait idle"
audit_load+=";click 726 232;wait idle;key ctrl+s;wait idle;key RETURN;wait idle;quit"

# Writes the sessions to the file $1, a line each as `golden list` prints
# them: the golden master's, then load-<save> for each save of saves/. Sets
# audit_golden to the golden master's names, with a space around each.
audit_sessions() {
	"$tool" golden list >"$1"
	audit_golden=" $(cut -f1 "$1" | tr '\n' ' ')"
	local save name
	for save in "$repo"/saves/*.[Ss][Aa][Vv]; do
		name=${save##*/}
		printf 'load-%s\tsaves/%s\tsave=saves/%s\tscript=%s\n' "${name%.*}" "$name" "$name" "$audit_load" >>"$1"
	done
}

# audit_play <mode> <name> <files> <dir>: plays the session `name` (its line's
# <files>, the save of a load-<save>) into <dir>/result: the saved games it
# makes as saves/<name>.SAV (the golden master's sessions' autosaves as
# `golden` names them) and its hashes as golden.txt. The mode is what the
# run is for:
#
# - `logs`, the audit's tables: the stack audit's log as <name>.tsv and the
#   heap audit's as heap/<name>.tsv, and the memory hashes with the others;
# - `verdict`, the poison experiment's and the bisect's: what tells whether
#   a poison changed the game (AGENTS.md, "The game, not its memory"), the
#   value and screen hashes and the saves, and neither the logs, which the
#   runtime then keeps no per-byte detail for (rc/audit.h), nor the memory
#   hashes, which poison changes wherever it writes.
audit_play() {
	local mode=$1 name=$2 files=$3 dir=$4
	mkdir -p "$dir/result/heap" "$dir/result/saves"
	if [[ $audit_golden == *" $name "* ]]; then
		local memory=() stack= heap=
		if [[ $mode == logs ]]; then
			memory=(--memory) stack=$dir/result heap=$dir/result/heap
		fi
		# Empty, the variables name no folder (play.rs).
		if ! CIV3_DIR=$CIV3_DIR STACK_AUDIT_DIR=$stack HEAP_AUDIT_DIR=$heap \
			"$tool" golden "${memory[@]}" --sessions="$name" "$build" "$dir/result/saves" >"$dir/golden.txt"; then
			echo "${0##*/}: $name: the session failed" >&2
			return 1
		fi
		mv "$dir/golden.txt" "$dir/result/golden.txt"
		return
	fi
	# From an overlay whose "Latest Save" is the save, which the session saves
	# again, under another name: the one game it must save.
	mkdir -p "$dir/overlay/Conquests/Saves/Audit"
	cp "$repo/$files" "$dir/overlay/Conquests/Saves/Audit/audit.SAV"
	printf '[Conquests]\r\nLatest Save=C:\\Civ3\\Conquests\\Saves\\Audit\\audit\r\n' \
		>"$dir/overlay/Conquests/conquests.ini"
	local logs=()
	if [[ $mode == logs ]]; then
		logs=(CIV3R_STACK_AUDIT="$dir/result/$name.tsv" CIV3R_HEAP_AUDIT="$dir/result/heap/$name.tsv")
	fi
	if ! env SDL_VIDEO_DRIVER=offscreen SDL_AUDIO_DRIVER=dummy CIV3R_HEADLESS=1 CIV3R_DETERMINISTIC=1 \
		CIV3R_OVERLAY="$dir/overlay" CIV3R_SCRIPT="$audit_load" CIV3_DIR="$CIV3_DIR" "${logs[@]}" \
		"$build/Civ3Remaster" >"$dir/log" 2>&1; then
		tail -20 "$dir/log" >&2
		echo "${0##*/}: $name: the game failed" >&2
		return 1
	fi
	local found
	mapfile -t found < <(find "$dir/overlay/Conquests/Saves" -path '*/Saves/Auto' -prune -o -iname '*.sav' \
		! -name audit.SAV -print)
	if ((${#found[@]} != 1)); then
		echo "${0##*/}: $name: expected one saved game, found ${#found[@]}" >&2
		return 1
	fi
	cp "${found[0]}" "$dir/result/saves/$name.SAV"
	: >"$dir/result/golden.txt"
}
