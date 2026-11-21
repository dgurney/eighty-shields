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
		# Cargo rewrites these reports on a warm build without changing their
		# bytes. Fixed output times keep bootstrap bookkeeping from invalidating
		# an otherwise identical audit; their contents remain in its identity.
		for name in civ3-golden libciv3_golden civ3-tester; do
			file=$CARGO_TARGET_DIR/release/$name.d
			if [[ -f $file ]]; then touch -d @0 "$file"; fi
		done
	}
	export CIV3_REPO=$repo CIV3_DIR=$root/game
	export XDG_CACHE_HOME=$root/cache
	export CARGO_TARGET_DIR=$root/cache/cargo
	# Bootstrap Cargo's mutable access database must not change the original
	# registry home's metadata while a verification audit keys its config paths.
	registry=${CARGO_HOME:-$HOME/.cargo}/registry
	export CARGO_HOME=$root/bootstrap-cargo
	# A fresh sandbox has no registry yet, and the link must not dangle.
	mkdir -p "$registry"
	if [[ ! -e $CARGO_HOME/registry ]]; then
		mkdir -p "$CARGO_HOME"
		ln -s "$registry" "$CARGO_HOME/registry"
	fi
	CIV3R_JOBS=$(getconf _NPROCESSORS_ONLN)
	export CIV3R_JOBS
	export CMAKE_BUILD_PARALLEL_LEVEL=$CIV3R_JOBS
	export CIV3R_GOLDEN_WORK=$run/work
	mkdir -p "$CIV3R_GOLDEN_WORK" "$run/results"
	cd "$repo"
	if [[ $phase == --remote ]]; then
		# Keep the shared Cargo binaries stable, then take the machine's usual
		# heavy-run lock for the whole job, including its builds.
		exec 9>"$root/run.lock"
		flock 9
		export CIV3R_BOAT_LOCK_FD=9
		# A queued snapshot can predate the previous run's Cargo outputs. Installing
		# its contents under run.lock makes changed files newer than those outputs.
		# Keep the archive immutable, and use checksums at one stable source path:
		# changed bytes with old timestamps are copied, while omitting -t leaves
		# identical files' timestamps alone for Cargo's cache.
		mkdir -p "$root/source"
		rsync -rlpc --delete "$repo/" "$root/source/"
		export CIV3R_BOAT_RUN=$run
		cd "$root/source"
		printf 'Frozen source: %s/src; build source: %s/source\n' "$run" "$root"
		cargo build --release --locked --manifest-path tools/tester/Cargo.toml -p civ3-golden
		stable_cargo_reports
		exec "$CARGO_TARGET_DIR/release/civ3-golden" golden lock "Boat $mode in $run" -- \
			bash "$root/source/tools/tests/boat.sh" --worker "$mode" "$@"
	fi
	forward=()
	for arg in "$@"; do
		case $arg in
		--profile) export CIV3R_PROFILE=$run/results/profile ;;
		--native-profile) export CIV3R_NATIVE_PROFILE=$run/results/profile-native ;;
		--state-proof) export CIV3R_STATE_PROOF=$run/results/state-proof ;;
		--prefix-crosscheck) export CIV3R_PREFIX_REPLAY=1 CIV3R_PREFIX_CROSSCHECK=1 ;;
		--call-scribble) export CIV3R_CALL_SCRIBBLE=1 ;;
		--no-call-scribble) export CIV3R_CALL_SCRIBBLE=0 ;;
		*) forward+=("$arg") ;;
		esac
	done
	set -- "${forward[@]}"
	# A Clang build of the sandbox's, at `dir`, with the given options.
	sandbox_build() {
		local build=$root/$1 fresh=()
		shift
		if [[ -f $build/CMakeCache.txt ]] && ! rg -Fqx "CMAKE_HOME_DIRECTORY:INTERNAL=$repo" "$build/CMakeCache.txt"; then fresh=(--fresh); fi
		cmake "${fresh[@]}" -S "$repo" -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo \
			-DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ \
			-DCIV3_DIR="$CIV3_DIR" -DRECOMP_TARGET="$CARGO_TARGET_DIR" "$@"
		cmake --build "$build" --parallel "$CIV3R_JOBS"
	}
	if [[ $mode == ranges ]]; then
		sandbox_build build-ranges -DCIV3_SHADOW=ON
		tools/tests/ranges.sh "$root/build-ranges" "$run/results/ranges" "--merged=$run/results/ranges.bin" "$@"
	elif [[ $mode == shadow ]]; then
		# The shadow check needs a shadow build, which ranges' is.
		sandbox_build build-ranges -DCIV3_SHADOW=ON
		tools/tests/shadow.sh "$root/build-ranges" "$run/results/shadow" "$@"
	elif [[ $mode == kept ]]; then
		sandbox_build build-audit -DCIV3_STACK_AUDIT=ON -DCIV3_OVERRIDES=OFF
		status=0
		tools/tests/kept.sh "$root/build-audit" || status=$?
		cp tools/tester/data/kept.toml "$run/results/kept.toml"
		exit "$status"
	elif [[ $mode == check ]]; then
		builds=$run
		if [[ ${1:-} == --reuse-builds=* ]]; then
			builds=${1#--reuse-builds=}
			shift
		fi
		for compiler in clang gcc; do
			cc=clang cxx=clang++
			if [[ $compiler == gcc ]]; then cc=gcc cxx=g++; fi
			build=$builds/build-$compiler
			fresh=()
			if [[ -f $build/CMakeCache.txt ]] && ! rg -Fqx "CMAKE_HOME_DIRECTORY:INTERNAL=$repo" "$build/CMakeCache.txt"; then fresh=(--fresh); fi
			cmake "${fresh[@]}" -S "$repo" -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo \
				-DCMAKE_C_COMPILER="$cc" -DCMAKE_CXX_COMPILER="$cxx" \
				-DCIV3_DIR="$CIV3_DIR" -DRECOMP_TARGET="$CARGO_TARGET_DIR" \
				-DCIV3_SHADOW=OFF -DCIV3_STACK_AUDIT=OFF -DCIV3_COVERAGE=OFF
			cmake --build "$build" --parallel "$CIV3R_JOBS" --target all Civ3RemasterWithout
			ctest --test-dir "$build" --output-on-failure -j "$CIV3R_JOBS"
			status=0
			cargo run --release --locked --manifest-path tools/tester/Cargo.toml -p civ3-golden -- \
				golden check --no-build "--keep=$run/golden-$compiler" "$build" "$@" || status=$?
			mkdir -p "$run/results/golden-$compiler"
			cp "$run/golden-$compiler/"*.txt "$run/results/golden-$compiler/"
			if ((status)); then exit "$status"; fi
		done
	else
		if [[ $mode == verified ]]; then
			# SSH gets a new systemd session cgroup each time. Keep a stable
			# resource identity while this foreground job stays under both locks.
			sudo mkdir -p /sys/fs/cgroup/civ3-tests
			printf '%s\n' "$$" | sudo tee /sys/fs/cgroup/civ3-tests/cgroup.procs > /dev/null
		fi
		cargo build --release --locked --manifest-path tools/tester/Cargo.toml -p civ3-tester
		stable_cargo_reports
		tester=$CARGO_TARGET_DIR/release/civ3-tester
		if [[ $mode == verified ]]; then
			python3 -B tools/tests/verify.py --repo "$repo" --game "$CIV3_DIR" --tester "$tester" \
				--cache "$root/cache/verification" --scratch "$root/verified-work" --out "$run/results/verified" "$@"
		elif [[ $mode == all ]]; then
			status=0
			"$tester" all --scratch "$run/work" "$@" || status=$?
			cp -a "$run/work/civ3-all/logs" "$run/results/all"
			exit "$status"
		else
			"$tester" "$@"
		fi
	fi
	exit
fi

sandbox=${1:-}
mode=${2:-}
if [[ -z $sandbox || ! $mode =~ ^(setup|check|tester|all|ranges|shadow|kept|verified|collect)$ ]]; then
	echo "usage: tools/tests/boat.sh <sandbox-id> <setup|check|tester|all|ranges|shadow|kept|verified> [test arguments]" >&2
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

# A passing run's receipt of `civ3-tester all` (all's logs, or verified's,
# also where it reused earlier evidence) counts here as a local run's
# (docs/testing.md, "Receipts") where its key is that of what was uploaded.
install_receipt() {
	local results=$1 uploaded receipt key receipts
	uploaded=$(sed -n 's/^inputs: //p' "$results/source.txt")
	for receipt in "$results/all/receipt.txt" "$results/verified/logs/receipt.txt"; do
		[[ -f $receipt ]] || continue
		key=$(sed -n 's/^key = //p' "$receipt")
		if [[ -n $uploaded && $key == "$uploaded" ]]; then
			receipts=${XDG_STATE_HOME:-$HOME/.local/state}
			mkdir -p "$receipts/civ3-receipts"
			cp "$receipt" "$receipts/civ3-receipts/$key.all"
			printf 'Receipt: %s\n' "$receipts/civ3-receipts/$key.all"
		else
			printf 'boat.sh: the receipt of %s is for inputs %s, not those uploaded (%s): not kept\n' \
				"$receipt" "${key:-unknown}" "${uploaded:-unknown}" >&2
		fi
	done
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
	build-essential clang cmake ninja-build git rsync pkg-config nasm ccache gdb strace \
	libfreetype-dev libvulkan-dev libx11-dev libxext-dev libxrandr-dev \
	libxcursor-dev libxi-dev libxfixes-dev libxss-dev libxtst-dev \
	libwayland-dev libxkbcommon-dev libegl1-mesa-dev libgl1-mesa-dev \
	libasound2-dev libpulse-dev libudev-dev libdbus-1-dev glslang-tools
mkdir -p /home/user/civ3-tests/runs /home/user/civ3-tests/cache
cargo --version
REMOTE
	game=${CIV3_DIR:-$repo/game_gog}
	# macOS's tar adds an AppleDouble ._ file beside each file with extended
	# attributes (com.apple.provenance), which the sandbox would unpack.
	COPYFILE_DISABLE=1 tar -C "$game" -czf "$scratch/game.tar.gz" .
	boat scp "$scratch/game.tar.gz" "$sandbox:$root/game.tar.gz"
	boat ssh "$sandbox" "mkdir -p $root/game && tar -xzf $root/game.tar.gz -C $root/game && rm $root/game.tar.gz"
	exit
fi

cd "$repo"
# tar must not recurse into an untracked directory or follow a game-install link.
git ls-files --cached --others --exclude-standard -z | while IFS= read -r -d '' file; do
	if [[ -f $file || -L $file ]]; then printf '%s\0' "$file"; fi
done > "$scratch/files"
# Without macOS's ._ files, which the build compiles and the tester reads as
# source (setup's tar, above).
COPYFILE_DISABLE=1 tar --null --no-recursion -czf "$scratch/source.tar.gz" -T "$scratch/files"
# The key of those files, which the sandbox's run takes of its copy of them.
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
# The files take the time they are extracted (-m), not the checkout's: the
# shared cargo target directory takes a source older than its last build for
# one it built, and would run an earlier run's tools.
boat ssh "$sandbox" "mkdir -p $run/src $run/results && tar -xzmf $run/source.tar.gz -C $run/src"
printf -v command '%q ' bash "$run/src/tools/tests/boat.sh" --remote "$mode" "$@"
printf -v log '%q' "$run/results/run.log"
printf -v exit_status '%q' "$run/results/exit-status"
boat exec "$sandbox" --detach --json -- bash -o pipefail -c \
	"$command 2>&1 | tee $log; s=\$?; echo \$s > $exit_status; exit \$s" | jq -r .processId > "$results/process"
collect "$results"
}
