# Builds under the machine's lock for heavy work (tools/tests/heavy.sh), for
# the scripts that build the game and then do something else with it, such as
# run.sh, which plays it: only their build holds the lock, so that it gets the
# lock's watchdog, disk floor and drain and doesn't run beside a heavy run. A
# build with nothing to compile doesn't wait for the lock: cargo tries it
# first under tools/tests/no-compile.sh, which refuses every compile. Sourced
# after setting repo (the checkout's root); cargo runs in the current
# directory.
#
#   heavy_cargo <cargo arguments>...

heavy_cargo() {
	if RUSTC_WRAPPER=$repo/tools/tests/no-compile.sh cargo "$@" --quiet >/dev/null 2>&1; then
		return 0
	fi
	if [[ -n ${CIV3R_JOBS:-} ]]; then
		set -- "$@" -j "$CIV3R_JOBS"
	fi
	"$repo/tools/tests/tool.sh" golden lock --writes "${CARGO_TARGET_DIR:-$repo/target}" \
		"$(basename "$0"): cargo $*" -- cargo "$@"
}
