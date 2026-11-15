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
	run=$(dirname "$repo")
	root=/home/user/civ3-tests
	export CIV3_REPO=$repo CIV3_DIR=$root/game
	export XDG_CACHE_HOME=$root/cache
	export CARGO_TARGET_DIR=$root/cache/cargo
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
		cargo build --release --locked --manifest-path tools/tester/Cargo.toml -p civ3-golden
		exec "$CARGO_TARGET_DIR/release/civ3-golden" golden lock "Boat $mode in $run" -- \
			bash "$0" --worker "$mode" "$@"
	fi
	if [[ $mode == check ]]; then
		for compiler in clang gcc; do
			cc=clang cxx=clang++
			if [[ $compiler == gcc ]]; then cc=gcc cxx=g++; fi
			build=$run/build-$compiler
			cmake -S . -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo \
				-DCMAKE_C_COMPILER="$cc" -DCMAKE_CXX_COMPILER="$cxx" \
				-DCIV3_DIR="$CIV3_DIR" -DRECOMP_TARGET="$CARGO_TARGET_DIR"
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
		cargo build --release --locked --manifest-path tools/tester/Cargo.toml -p civ3-tester
		tester=$CARGO_TARGET_DIR/release/civ3-tester
		if [[ $mode == all ]]; then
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
if [[ -z $sandbox || ! $mode =~ ^(setup|check|tester|all)$ ]]; then
	echo "usage: tools/tests/boat.sh <sandbox-id> <setup|check|tester|all> [test arguments]" >&2
	exit 2
fi
shift 2
repo=$(cd "$(dirname "$0")/../.." && pwd)
scratch=$(mktemp -d)
trap 'rm -rf "$scratch"' EXIT
root=/home/user/civ3-tests

boat resume "$sandbox" --ttl 7200 > /dev/null
boat extend "$sandbox" --ttl 7200 > /dev/null
if [[ $mode == setup ]]; then
	boat ssh "$sandbox" bash -s <<'REMOTE'
set -euo pipefail
sudo apt-get update
sudo env DEBIAN_FRONTEND=noninteractive apt-get install -y \
	build-essential clang cmake ninja-build git rsync pkg-config nasm ccache gdb \
	libfreetype-dev libvulkan-dev libx11-dev libxext-dev libxrandr-dev \
	libxcursor-dev libxi-dev libxfixes-dev libxss-dev libxtst-dev \
	libwayland-dev libxkbcommon-dev libegl1-mesa-dev libgl1-mesa-dev \
	libasound2-dev libpulse-dev libudev-dev libdbus-1-dev glslang-tools
mkdir -p /home/user/civ3-tests/runs /home/user/civ3-tests/cache
cargo --version
REMOTE
	game=${CIV3_DIR:-$repo/game_gog}
	tar -C "$game" -czf "$scratch/game.tar.gz" .
	boat scp "$scratch/game.tar.gz" "$sandbox:$root/game.tar.gz"
	boat ssh "$sandbox" "mkdir -p $root/game && tar -xzf $root/game.tar.gz -C $root/game && rm $root/game.tar.gz"
	exit
fi

cd "$repo"
# tar must not recurse into an untracked directory or follow a game-install link.
git ls-files --cached --others --exclude-standard -z | while IFS= read -r -d '' file; do
	if [[ -f $file || -L $file ]]; then printf '%s\0' "$file"; fi
done > "$scratch/files"
tar --null --no-recursion -czf "$scratch/source.tar.gz" -T "$scratch/files"
tag=$(date -u +%Y%m%dT%H%M%SZ)
run=$(boat ssh "$sandbox" "mkdir -p $root/runs && mktemp -d $root/runs/$tag-XXXXXX")
results=$repo/build-boat/$(basename "$run")
mkdir -p "$results"
{
	git rev-parse HEAD
	git status --short
	sha256sum "$scratch/source.tar.gz"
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
status=0
boat ssh "$sandbox" "bash -o pipefail -c $(printf '%q' "$command 2>&1 | tee $log")" || status=$?
boat scp --recursive "$sandbox:$run/results/." "$results/" || status=1
printf 'Boat results: %s\n' "$results"
exit "$status"
}
