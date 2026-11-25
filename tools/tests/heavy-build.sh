# Builds under the machine's lock for heavy work (tools/tests/heavy.sh), for
# the scripts that build the game and then do something else with it, such as
# run.sh, which plays it: only their build holds the lock, so that it gets the
# lock's watchdog, disk floor and drain and doesn't run beside a heavy run. A
# build with nothing to do doesn't wait for the lock. Sourced after setting
# repo (the checkout's root).
#
#   heavy_configure <build dir> <cmake arguments>...   configure runs the recompiler
#   heavy_ninja <build dir> [ninja arguments]...

heavy_configure() {
	local dir=$1
	shift
	"$repo/tools/tests/tool.sh" golden lock --writes "$dir" "$(basename "$0"): configure $dir" -- cmake "$@"
}

heavy_ninja() {
	local dir=$1
	shift
	if [[ $(ninja -C "$dir" -n "$@" 2>/dev/null) == *"ninja: no work to do."* ]]; then
		return 0
	fi
	if [[ -n ${CIV3R_JOBS:-} ]]; then
		set -- -j "$CIV3R_JOBS" "$@"
	fi
	"$repo/tools/tests/tool.sh" golden lock --writes "$dir" "$(basename "$0"): ninja -C $dir${*:+ $*}" -- ninja -C "$dir" "$@"
}
