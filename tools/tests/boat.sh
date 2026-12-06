#!/usr/bin/env bash
# Explicit remote testing: local development stays in this checkout. Each run
# uploads a frozen source tree, never the local builds or reverse-engineering files.
{
set -euo pipefail

if [[ ${1:-} == --remote || ${1:-} == --worker ]]; then
	phase=$1
	mode=$2
	shift 2
	repo=$(cd "$(dirname "$0")/../.." && pwd)
	run=${CIV3R_BOAT_RUN:-$(dirname "$repo")}
	root=/home/user/civ3-tests
	stable_cargo_reports() {
		local name file
		for name in civ3-golden libciv3_golden; do
			file=$CARGO_TARGET_DIR/release/$name.d
			if [[ -f $file ]]; then touch -d @0 "$file"; fi
		done
	}
	export CIV3_REPO=$repo CIV3_DIR=$root/game
	# Nothing the sandbox runs opens a window or a sound device.
	export SDL_VIDEO_DRIVER=offscreen SDL_AUDIO_DRIVER=dummy
	export XDG_CACHE_HOME=$root/cache
	export XDG_STATE_HOME=$run/state
	export CARGO_TARGET_DIR=$root/cache/cargo
	registry=${CARGO_HOME:-$HOME/.cargo}/registry
	export CARGO_HOME=$root/bootstrap-cargo
	mkdir -p "$registry" "$XDG_STATE_HOME"
	if [[ ! -e $CARGO_HOME/registry ]]; then
		mkdir -p "$CARGO_HOME"
		ln -s "$registry" "$CARGO_HOME/registry"
	fi
	CIV3R_JOBS=$(getconf _NPROCESSORS_ONLN)
	export CIV3R_JOBS
	export CIV3R_GOLDEN_WORK=$run/work
	mkdir -p "$CIV3R_GOLDEN_WORK" "$run/results"
	cd "$repo"
	if [[ $phase == --remote ]]; then
		exec 9>"$root/run.lock"
		flock 9
		export CIV3R_BOAT_LOCK_FD=9
		mkdir -p "$root/source"
		rsync -rlpc --delete "$repo/" "$root/source/"
		# Build caches default CIV3_DIR to the source's game_gog, and the gate
		# reads the install from there.
		ln -sfn "$root/game" "$root/source/game_gog"
		export CIV3R_BOAT_RUN=$run
		cd "$root/source"
		printf 'Frozen source: %s/src; build source: %s/source\n' "$run" "$root"
		cargo build --release --locked --manifest-path tools/tester/Cargo.toml -p civ3-golden
		stable_cargo_reports
		exec "$CARGO_TARGET_DIR/release/civ3-golden" golden lock "Boat $mode in $run" -- \
			bash "$root/source/tools/tests/boat.sh" --worker "$mode" "$@"
	fi
	golden=$CARGO_TARGET_DIR/release/civ3-golden
	if [[ $mode == gate ]]; then
		status=0
		"$golden" golden gate "$@" "$root/build" || status=$?
		shopt -s nullglob
		for receipt in "$XDG_STATE_HOME/civ3-receipts/"*.gate; do
			cp "$receipt" "$run/results/receipt.txt"
		done
		shopt -u nullglob
		exit "$status"
	elif [[ $mode == verify ]]; then
		# The game's target directory, apart from the tester's (CARGO_TARGET_DIR).
		build=$root/build
		cargo build --release --locked -p civ3-main --target-dir "$build"
		CIV3_GAME=$build/release/Civ3Remaster cargo test --workspace --release --locked --target-dir "$build"
		"$golden" golden verify --no-build "$@" "$build"
	fi
	exit
fi

sandbox=${1:-}
mode=${2:-}
if [[ -z $sandbox || ! $mode =~ ^(setup|gate|verify|collect)$ ]]; then
	echo "usage: tools/tests/boat.sh <sandbox-id> <setup|gate|verify> [test arguments]" >&2
	echo "       tools/tests/boat.sh <sandbox-id> collect <run>" >&2
	exit 2
fi
shift 2
repo=$(cd "$(dirname "$0")/../.." && pwd)
scratch=$(mktemp -d)
trap 'rm -rf "$scratch"' EXIT
root=/home/user/civ3-tests

boat resume "$sandbox" --ttl 7200 > /dev/null
boat extend "$sandbox" --ttl 7200 > /dev/null
# A resumed sandbox's home is swapped for the restored copy once its files
# have copied in; a build running across the swap keeps paths into the old
# copy, which later builds can't read.
until [[ $(boat info "$sandbox" --json | jq -r .sandbox.hydrated) == true ]]; do sleep 5; done

# A passing remote `golden gate` receipt counts locally when its key matches
# what was uploaded.
install_receipt() {
	local results=$1 uploaded receipt key receipts
	uploaded=$(sed -n 's/^inputs: //p' "$results/source.txt")
	receipt=$results/receipt.txt
	[[ -f $receipt ]] || return 0
	key=$(sed -n 's/^key = //p' "$receipt")
	if [[ -n $uploaded && $key == "$uploaded" ]]; then
		receipts=${XDG_STATE_HOME:-$HOME/.local/state}
		mkdir -p "$receipts/civ3-receipts"
		cp "$receipt" "$receipts/civ3-receipts/$key.gate"
		printf 'Receipt: %s\n' "$receipts/civ3-receipts/$key.gate"
	else
		printf 'boat.sh: the receipt of %s is for inputs %s, not those uploaded (%s): not kept\n' \
			"$receipt" "${key:-unknown}" "${uploaded:-unknown}" >&2
	fi
}

# Follows the run's job until it ends, then brings its results back and exits
# with its status. The job runs detached from this client, so a client that
# is stopped or loses its connection loses nothing: `collect` picks it up.
collect() {
	local results=$1 run pid state status=0
	run=$(sed -n 's/^remote: //p' "$results/source.txt")
	pid=$(cat "$results/process")
	if [[ ! $pid =~ ^[0-9]+$ ]]; then
		echo "boat.sh: no job was started for $results" >&2
		exit 1
	fi
	state=$(boat exec "$sandbox" --status "$pid" --json | jq -r .status)
	if [[ $state == running ]]; then
		boat exec "$sandbox" --attach "$pid" --json |
			jq -j --unbuffered 'select(.type == "stdout" or .type == "stderr") | .data' || true
		state=$(boat exec "$sandbox" --status "$pid" --json | jq -r .status)
	fi
	if [[ $state == running ]]; then
		printf 'boat.sh: the job is still running; collect it later with tools/tests/boat.sh %s collect %s\n' \
			"$sandbox" "$(basename "$results")" >&2
		exit 75
	fi
	boat scp --recursive "$sandbox:$run/results/." "$results/" || status=1
	if [[ ! -f $results/exit-status ]]; then
		echo "boat.sh: the job left no exit status (killed, or the sandbox stopped)" >&2
		status=1
	elif ((status == 0)); then
		status=$(cat "$results/exit-status")
	fi
	if ((status == 0)); then install_receipt "$results"; fi
	printf 'Boat results: %s\n' "$results"
	exit "$status"
}
if [[ $mode == collect ]]; then
	collect "$repo/build-boat/${1:?usage: tools/tests/boat.sh <sandbox-id> collect <run>}"
fi
if [[ $mode == setup ]]; then
	boat ssh "$sandbox" bash -s <<'REMOTE'
set -euo pipefail
sudo apt-get update
sudo env DEBIAN_FRONTEND=noninteractive apt-get install -y \
	build-essential cmake git rsync pkg-config gdb strace \
	libvulkan-dev libx11-dev libxext-dev libxrandr-dev \
	libxcursor-dev libxi-dev libxfixes-dev libxss-dev libxtst-dev \
	libwayland-dev libxkbcommon-dev libegl1-mesa-dev libgl1-mesa-dev \
	libasound2-dev libpulse-dev libudev-dev libdbus-1-dev
# SDL3 3.4, which the game links through pkg-config and the system has no
# package of: built once into /usr/local, so that the builds need no CMake.
if ! pkg-config --atleast-version=3.4 sdl3; then
	sdl=$(mktemp -d)
	git clone --quiet --depth 1 --branch release-3.4.18 https://github.com/libsdl-org/SDL.git "$sdl"
	cmake -S "$sdl" -B "$sdl/build" -DCMAKE_BUILD_TYPE=Release -DSDL_TESTS=OFF -DSDL_EXAMPLES=OFF
	cmake --build "$sdl/build" --parallel "$(getconf _NPROCESSORS_ONLN)"
	sudo cmake --install "$sdl/build"
	sudo ldconfig
	rm -rf "$sdl"
fi
mkdir -p /home/user/civ3-tests/runs /home/user/civ3-tests/cache
# The gate's toolchain: stable builds the game and checks its formatting.
rustup toolchain install stable --profile minimal --component rustfmt --no-self-update
cargo --version
REMOTE
	game=${CIV3_DIR:-$repo/game_gog}
	COPYFILE_DISABLE=1 tar -C "$game" -czf "$scratch/game.tar.gz" .
	boat scp "$scratch/game.tar.gz" "$sandbox:$root/game.tar.gz"
	boat ssh "$sandbox" "mkdir -p $root/game && tar -xzf $root/game.tar.gz -C $root/game && rm $root/game.tar.gz"
	exit
fi

cd "$repo"
git ls-files --cached --others --exclude-standard -z | while IFS= read -r -d '' file; do
	if [[ -f $file || -L $file ]]; then printf '%s\0' "$file"; fi
done > "$scratch/files"
COPYFILE_DISABLE=1 tar --null --no-recursion -czf "$scratch/source.tar.gz" -T "$scratch/files"
inputs=$(tools/hooks/inputs-tree.sh --worktree)
tag=$(date -u +%Y%m%dT%H%M%SZ)
run=$(boat ssh "$sandbox" "mkdir -p $root/runs && mktemp -d $root/runs/$tag-XXXXXX")
results=$repo/build-boat/$(basename "$run")
mkdir -p "$results"
{
	git rev-parse HEAD
	git status --short
	sha256sum "$scratch/source.tar.gz"
	printf 'inputs: %s\n' "$inputs"
	printf 'command:'
	printf ' %q' "$mode" "$@"
	printf '\nremote: %s\n' "$run"
} > "$results/source.txt"
printf '%s\n' "$sandbox" > "$repo/build-boat/sandbox-id"
git diff --binary HEAD > "$results/changes.patch"
boat scp "$scratch/source.tar.gz" "$sandbox:$run/source.tar.gz"
boat scp "$results/source.txt" "$sandbox:$run/source.txt"
boat ssh "$sandbox" "mkdir -p $run/src $run/results && tar -xzmf $run/source.tar.gz -C $run/src"
printf -v command '%q ' bash "$run/src/tools/tests/boat.sh" --remote "$mode" "$@"
printf -v log '%q' "$run/results/run.log"
printf -v exit_status '%q' "$run/results/exit-status"
boat exec "$sandbox" --detach --json -- bash -o pipefail -c \
	"$command 2>&1 | tee $log; s=\$?; echo \$s > $exit_status; exit \$s" | jq -r .processId > "$results/process"
collect "$results"
}
