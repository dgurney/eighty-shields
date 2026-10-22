# The limit on game sessions that the test scripts run at once, sourced by
# each script that starts the game (golden.sh, stack-audit.sh). It holds for
# every script of the user on the machine together, not per script: those
# start all their sessions at once, and they nest (golden-check.sh runs four
# golden.sh, stack-poison.sh several stack-audit.sh, each of which runs
# golden.sh beside its own), so that without it a few runs started side by
# side oversubscribe the CPUs, each takes far longer and all of them
# together no less.
#
#   in_slot <command> [<argument>...]
#
# runs the command once one of CIV3R_JOBS slots is free (by default the
# number of CPUs), and returns its status. A slot is a directory under
# CIV3R_SLOTS (by default $TMPDIR/civ3r-slots-<uid>) that mkdir takes
# atomically, holding the pid of the command that has it; one whose command
# is gone (a run that was killed) is taken back. No flock: macOS lacks it.

civ3r_jobs=${CIV3R_JOBS:-$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 4)}
civ3r_slots=${CIV3R_SLOTS:-${TMPDIR:-/tmp}/civ3r-slots-$(id -u)}

in_slot() {
	mkdir -p "$civ3r_slots"
	local k slot pid status
	while :; do
		for ((k = 0; k < civ3r_jobs; k++)); do
			slot=$civ3r_slots/$k
			if mkdir "$slot" 2>/dev/null; then
				"$@" &
				pid=$!
				echo "$pid" >"$slot/pid"
				status=0
				wait "$pid" || status=$?
				rm -rf "$slot"
				return "$status"
			fi
			# A slot taken a moment ago has no pid yet: it is in use.
			pid=$(cat "$slot/pid" 2>/dev/null) || continue
			if ! kill -0 "$pid" 2>/dev/null; then
				mv "$slot" "$slot.stale.$$" 2>/dev/null && rm -rf "$slot.stale.$$"
			fi
		done
		sleep 1
	done
}
