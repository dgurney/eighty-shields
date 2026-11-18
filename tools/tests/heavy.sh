# The machine's lock for heavy work (tools/tester/crates/golden/src/heavy.rs),
# sourced by each script that runs the game's sessions or builds, before
# anything else it does: the script runs again under the lock, at the lowest
# priority, unless it already holds it (a script another one runs). One heavy
# run at a time takes every CPU; another waits for it. `golden lock` stays as
# the script's parent, with the lock's watchdog, and CIV3R_HEAVY_PID names it;
# where an ancestor held the lock already it became the script, so that
# CIV3R_HEAVY_PID is the script's own pid. A script that sets civ3r_writes (an
# array of directories) before sourcing this has the disk floor checked on
# their filesystems too.
#
# It also gives limit_jobs, which waits while the script has civ3r_jobs
# (CIV3R_JOBS, by default one per CPU) jobs in the background: the outermost
# script runs its sessions that many at a time, and a script it runs plays
# its own one after another, so that the run never has more games than CPUs.
# While the heavy runs drain (`golden stop`), limit_jobs starts nothing more:
# it waits for the running jobs and ends the script with status 75.

civ3r_jobs=${CIV3R_JOBS:-$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 4)}
# CIV3R_HEAVY_DIR is for tools/tests/heavy_test.sh.
civ3r_drain=${CIV3R_HEAVY_DIR:-/tmp}/civ3r-heavy-$(id -u).drain
civ3r_started=0

if [[ ${CIV3R_HEAVY_PID:-} != "$$" && ${CIV3R_HEAVY_PID:-} != "$PPID" ]]; then
	civ3r_lock=()
	for civ3r_dir in ${civ3r_writes[@]+"${civ3r_writes[@]}"}; do
		civ3r_lock+=(--writes "$civ3r_dir")
	done
	exec "$repo/tools/tests/tool.sh" golden lock ${civ3r_lock[@]+"${civ3r_lock[@]}"} "$(basename "$0") $*" -- "$BASH" "$0" "$@"
fi

limit_jobs() {
	if [[ -e $civ3r_drain ]]; then
		wait || true
		echo "$(basename "$0"): drained after starting $civ3r_started jobs, which have ended; \`golden resume\` lets heavy runs start again" >&2
		exit 75
	fi
	civ3r_started=$((civ3r_started + 1))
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
