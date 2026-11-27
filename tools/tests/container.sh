#!/usr/bin/env bash
# Builds and tests in a Fedora 45 container: arm64 under qemu-user (needs
# qemu-user-static's binfmt handler), amd64 natively. Both images come from
# the same repositories, so images built on the same day have the same
# package versions (`rpms` lists them) and the golden master's hashes from the
# two architectures can be compared.
#
#   tools/tests/container.sh <arm64|amd64> image            # build the image (once)
#   tools/tests/container.sh <arm64|amd64> rpms             # its package versions
#   tools/tests/container.sh <arm64|amd64> guest            # guest_test (rc/guest.h's host paths)
#   tools/tests/container.sh amd64 tester [args]            # civ3-tester [args]: its reference needs an x86-64 CPU
#   tools/tests/container.sh <arm64|amd64> golden           # build the game, ctest, the golden master
#   tools/tests/container.sh <arm64|amd64> verify [args]    # build the game and verify committed session hashes
#   tools/tests/container.sh <arm64|amd64> shell
#
# The checkout is copied (with uncommitted changes, without what git
# ignores) to $CIV3_CONTAINER_DIR/<arch>/src before each command (default
# ~/.cache/civ3-container), and everything is built there. The install
# (CIV3_DIR, default game_gog/) is mounted read-only. QEMU_CPU picks the emulated
# CPU (e.g. cortex-a72, which has neither LSE nor LSE2); JOBS defaults to 8.
#
# guest, tester and golden run under the host's lock for heavy work
# (tools/tests/heavy.sh), taken here on the host: they wait for another heavy
# run, and other runs wait for them. The lock isn't mounted into the
# container, whose pids and uid aren't the host's and would be meaningless in
# the host's register of the lock; the tools inside take a lock of the
# container's own, which nothing else waits for. image doesn't take it: it
# downloads and installs packages, which takes the network and one CPU, not
# the machine. The container is named and runs as this script's child, and
# the script removes it when it ends, also on SIGTERM or SIGINT: ending
# `podman run` doesn't end its container, and the lock's watchdog and
# `golden stop --now` end a run by signalling its processes. A drain without
# --now stops a container's run only when it ends.
# Bash reads a script as it runs it: as one command, this one is read
# whole first, so that editing it during a run does not change the run.
{
set -euo pipefail

arch=${1:-}
cmd=${2:-}
extra=
case $arch in
arm64) ;;
amd64) extra=nasm ;; # FFmpeg's x86 assembly
*) arch= ;;
esac
if [[ -z $arch || -z $cmd ]]; then
	sed -n '8,13s/^# //p' "$0" >&2
	exit 2
fi
repo=$(cd "$(dirname "$0")/../.." && pwd)
root=${CIV3_CONTAINER_DIR:-${XDG_CACHE_HOME:-$HOME/.cache}/civ3-container}/$arch
case $cmd in
guest | tester | golden | verify)
	# Under the lock, which runs this again with the same arguments.
	civ3r_writes=("$root")
	source "$repo/tools/tests/heavy.sh"
	;;
esac
shift 2
image=localhost/civ3-dev:$arch
mkdir -p "$root/src" "$root/home"

if [[ $cmd == image ]]; then
	# The repositories are named because some base images also enable
	# updates-testing. The Containerfile copies nothing, so the build
	# context is an empty directory.
	context=$(mktemp -d)
	trap 'rm -rf "$context"' EXIT
	podman build --arch "$arch" -t "$image" -f - "$context" <<EOF
FROM registry.fedoraproject.org/fedora:45
RUN dnf -y --repo=fedora --repo=updates --setopt=install_weak_deps=False distro-sync && \
    dnf -y --repo=fedora --repo=updates --setopt=install_weak_deps=False install \
      gcc-c++ cmake ninja-build git make cargo rust SDL3-devel freetype-devel nettle-devel \
      pkgconf-pkg-config glslang rsync diffutils which procps-ng findutils file gdb-minimal $extra && \
    dnf clean all
EOF
	exit
fi

case $cmd in
rpms) script='rpm -qa --qf "%{NAME} %{VERSION}-%{RELEASE}\n" | sort' ;;
guest)
	# The flags of the CMake build (RelWithDebInfo, CMakeLists.txt), without
	# configuring the game.
	script='g++ -std=c++20 -O2 -g -DNDEBUG -ffp-contract=off -Wall -Wextra -Iruntime/include -Iplatform/include \
		runtime/test/guest_test.cpp runtime/src/cpu.cpp platform/host/log.cpp -o /work/guest_test -pthread &&
		/work/guest_test' ;;
tester)
	if [[ $arch != amd64 ]]; then
		echo "the tester runs the original code on the CPU: amd64 only" >&2
		exit 2
	fi
	script='cargo run --release --locked --manifest-path tools/tester/Cargo.toml -p civ3-tester -- -j "$JOBS" "$@"' ;;
golden)
	script='cmake -S . -B /work/build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCIV3_DIR=/game &&
		ninja -C /work/build -j "$JOBS" && ctest --test-dir /work/build --output-on-failure &&
		tools/tests/tool.sh golden /work/build' ;;
verify)
	script='cmake -S . -B /work/build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCIV3_DIR=/game &&
		ninja -C /work/build -j "$JOBS" Civ3Remaster &&
		tools/tests/tool.sh golden verify --no-build "$@" /work/build' ;;
shell) script='exec bash' ;;
*)
	echo "unknown command: $cmd" >&2
	exit 2
	;;
esac

# What git ignores stays out of the copy: the game link, which points into
# the host, the host's build trees and cargo's, and the reverse-engineering
# files.
sync="rsync -a --delete --exclude=/.git --filter=':- .gitignore' /repo/ /work/src/"
tty=()
[[ -t 0 ]] && tty=(-it)
name=civ3-$arch-$$
trap 'podman rm -f -t 0 "$name" >/dev/null 2>&1 || true' EXIT
trap 'exit 143' TERM
trap 'exit 130' INT
# Without CIV3R_HEAVY_OWNER: podman's own processes outside the container
# (conmon, its pause process) outlive this one, and the lock ends what has it
# in its environment.
run=(env -u CIV3R_HEAVY_OWNER podman run --rm --name "$name" "${tty[@]}" --arch "$arch" --security-opt label=disable
	-v "$repo:/repo:ro" -v "$(realpath "${CIV3_DIR:-$repo/game_gog}"):/game:ro" -v "$root:/work"
	-e HOME=/work/home -e XDG_CACHE_HOME=/work/cache -e CIV3_DIR=/game -e JOBS="${JOBS:-8}"
	${QEMU_CPU:+-e QEMU_CPU="$QEMU_CPU"} -w /work/src "$image" bash -c "$sync && $script" bash "$@")
if ((${#tty[@]})); then
	"${run[@]}"
else
	# In the background, so that a signal runs the traps at once rather than
	# when podman ends.
	"${run[@]}" &
	wait $!
fi
exit
}
