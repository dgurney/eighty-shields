# The machine's lock for heavy work (tools/tester/crates/golden/src/heavy.rs),
# sourced by each script that runs the game's sessions, before anything else it
# does: the script runs again under the lock, at the lowest priority, unless
# it already holds it (a script another one runs). One heavy run at a time
# takes every CPU; another waits for it.
#
# It also gives limit_jobs, which waits while the script has civ3r_jobs
# (CIV3R_JOBS, by default one per CPU) jobs in the background: the outermost
# script runs its sessions that many at a time, and a script it runs plays
# its own one after another, so that the run never has more games than CPUs.

civ3r_jobs=${CIV3R_JOBS:-$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 4)}

if [[ ${CIV3R_HEAVY_PID:-} != "$$" ]]; then
	exec "$repo/tools/tests/tool.sh" golden lock "$(basename "$0") $*" -- "$BASH" "$0" "$@"
fi

limit_jobs() {
	# Refill a slot as soon as its child ends. The caller collects failures;
	# a failed child must not stop scheduling the remaining sessions.
	while (($(jobs -rp | wc -l) >= civ3r_jobs)); do
		if ((BASH_VERSINFO[0] > 4 || BASH_VERSINFO[0] == 4 && BASH_VERSINFO[1] >= 3)); then
			wait -n || true
		else
			# macOS's system Bash predates wait -n.
			sleep 0.2
		fi
	done
}
