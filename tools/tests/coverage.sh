#!/usr/bin/env bash
# Builds the game with its code's coverage counted (rustc's
# -Cinstrument-coverage, and civ3_coverage, which has the game write its
# counters as it exits) in a cargo target directory of its own, runs the
# golden master's sessions on it and reports which of the game's functions
# they reached.
#
#   tools/tests/coverage.sh [--mp] [--sessions=<list>] <target dir> <out>
#
# Per-session raw profiles are kept in <out>/<session>.profraw (for --mp,
# <out>/<session>-<game>.profraw), and hashes in <out>/golden.txt (or
# <out>/mp.txt for --mp). Then:
#   <out>/coverage.profdata  merged profile across the run
#   <out>/report.txt         file-level coverage report for crates/ and platform/
#   <out>/functions.txt      function-level coverage report for crates/ and
#                            platform/, with demangled Rust names
#   <out>/coverage.lcov      the same functions with their first lines
#   <out>/addresses.txt      reached/unreached functions matched to original
#                            addresses and tools/tests/unreached.txt
#
# The profiles are read with llvm-profdata and llvm-cov of the LLVM that the
# build's rustc uses (the same major version): rustup's llvm-tools component
# (`rustup component add llvm-tools`) or an installed LLVM. Names are
# demangled with rustfilt where it is installed, else llvm-cxxfilt or c++filt.
#
# Needs CIV3_DIR (or game_gog in the checkout) to play sessions.
# Bash reads a script as it runs it: as one command, this one is read
# whole first, so that editing it during a run does not change the run.
{
set -euo pipefail

mp=
sessions=()
while [[ ${1:-} == --* ]]; do
	case $1 in
	--mp) mp=1; shift ;;
	--sessions=*) sessions+=("$1"); shift ;;
	*) echo "usage: $0 [--mp] [--sessions=<list>] <target dir> <out>" >&2; exit 2 ;;
	esac
done
build=${1:?usage: $0 [--mp] [--sessions=<list>] <target dir> <out>}
out=${2:?usage: $0 [--mp] [--sessions=<list>] <target dir> <out>}
repo=$(cd "$(dirname "$0")/../.." && pwd)
mkdir -p "$build" "$out"
build=$(cd "$build" && pwd)
out=$(cd "$out" && pwd)
CIV3_DIR=${CIV3_DIR:-$repo/game_gog}
export CIV3_DIR

# The game's build for the host, named as a target, with the flags of the
# host target's configuration: they reach the game alone, not its build
# scripts or the golden master's tool, whose counters would be left wherever
# they run. The paths in the counters' records are relative to the checkout,
# whichever it is.
host=$(rustc -vV | sed -n 's/^host: //p')
cd "$repo"
source tools/tests/heavy-build.sh
heavy_cargo build --release --locked -p civ3-main --target "$host" --target-dir "$build" \
	--config "target.$host.rustflags = [\"-Cinstrument-coverage\", \"--cfg\", \"civ3_coverage\", \"--remap-path-prefix=$repo=.\"]"
exe=$build/$host/release/Civ3Remaster
if ! grep -q __llvm_profile_runtime < <(nm "$exe"); then
	echo "coverage.sh: $exe counts no coverage" >&2
	exit 1
fi

# The LLVM tools that read the profiles of the build's rustc: its LLVM's major
# version, from rustup's llvm-tools beside it, or an LLVM of that version.
llvm=$(rustc -vV | sed -n 's/^LLVM version: \([0-9]*\).*/\1/p')
rust_tools=$(rustc --print sysroot)/lib/rustlib/$host/bin
llvm_tool() {
	local c
	for c in "$rust_tools/$1" "$1-$llvm" "$1"; do
		if command -v "$c" >/dev/null &&
			[[ $("$c" --version 2>/dev/null | sed -n 's/.*LLVM version \([0-9]*\).*/\1/p' | head -n 1) == "$llvm" ]]; then
			command -v "$c"
			return
		fi
	done
	echo "coverage.sh: no $1 of LLVM $llvm, rustc's (rustup component add llvm-tools, or install LLVM $llvm)" >&2
	return 1
}
profdata=$(llvm_tool llvm-profdata)
cov=$(llvm_tool llvm-cov)

rm -f "$out"/*.profraw "$out/coverage.profdata" "$out/report.txt" "$out/functions.txt" "$out/coverage.lcov" \
	"$out/addresses.txt"

if [[ -n $mp ]]; then
	COVERAGE_DIR=$out "$repo/tools/tests/tool.sh" golden mp ${sessions[@]+"${sessions[@]}"} "$exe" >"$out/mp.txt"
else
	COVERAGE_DIR=$out "$repo/tools/tests/tool.sh" golden ${sessions[@]+"${sessions[@]}"} "$exe" >"$out/golden.txt"
fi

shopt -s nullglob
raws=()
for raw in "$out"/*.profraw; do
	# A game that ended without writing its profile leaves an empty file.
	[[ -s $raw ]] && raws+=("$raw")
done
shopt -u nullglob
if ((${#raws[@]} == 0)); then
	echo "coverage.sh: no profile was written to $out" >&2
	exit 1
fi
"$profdata" merge -sparse "${raws[@]}" -o "$out/coverage.profdata"

demangler=()
for d in rustfilt "$(dirname "$cov")/llvm-cxxfilt" llvm-cxxfilt c++filt; do
	if command -v "$d" >/dev/null; then
		# Without the legacy scheme's hashes and the crates' disambiguators
		# that some demanglers print.
		demangler=(-Xdemangler=bash -Xdemangler=-c
			"-Xdemangler=$(printf '%q' "$(command -v "$d")") | sed -E 's/::h[0-9a-f]{16}\$//; s/\\[[0-9a-f]+\\]//g'")
		break
	fi
done
sources=("$repo/crates" "$repo/platform")
# The build names its sources relative to the checkout (--remap-path-prefix).
common=(--compilation-dir="$repo" "$exe" -instr-profile="$out/coverage.profdata")
"$cov" report ${demangler[@]+"${demangler[@]}"} "${common[@]}" "${sources[@]}" >"$out/report.txt"
"$cov" report ${demangler[@]+"${demangler[@]}"} --show-functions "${common[@]}" "${sources[@]}" >"$out/functions.txt"
"$cov" export -format=lcov -skip-expansions "${common[@]}" "${sources[@]}" >"$out/coverage.lcov"

python3 -I -B - "$repo" "$out/coverage.lcov" "$out/addresses.txt" <<'PY'
import re
import sys
from pathlib import Path

repo = Path(sys.argv[1]).resolve()
lcov_path = Path(sys.argv[2])
addr_out = Path(sys.argv[3])


def relative(p):
    """A source path of the profile as a path in the checkout."""
    path = Path(p).resolve()
    try:
        return path.relative_to(repo).as_posix()
    except ValueError:
        return path.as_posix()


# Each function's first line and whether it ran: `llvm-cov export
# -format=lcov` gives SF:<file>, then FN:<line>,<name> and FNDA:<count>,<name>.
# A generic function has a record for each of its instances.
reached_at = {}
cur = None
first_lines = {}
for line in lcov_path.read_text(encoding="utf-8", errors="replace").splitlines():
    if line.startswith("SF:"):
        cur = relative(line[3:])
        first_lines = {}
    elif line.startswith("FN:") and cur:
        number, name = line[3:].split(",", 1)
        first_lines[name] = int(number)
    elif line.startswith("FNDA:") and cur:
        count, name = line[5:].split(",", 1)
        if name in first_lines:
            key = (cur, first_lines[name])
            reached_at[key] = reached_at.get(key, False) or int(count) > 0
    elif line == "end_of_record":
        cur = None

# The inventory of unreached functions (tools/tests/unreached.txt): an
# address, a name and its files, then its disposition on the next line.
inventory = {}
unreached_path = repo / "tools/tests/unreached.txt"
if unreached_path.is_file():
    last_addr = None
    for line in unreached_path.read_text(encoding="utf-8", errors="replace").splitlines():
        if not line or line.startswith("#"):
            continue
        if line.startswith("0x"):
            parts = line.split(None, 2)
            if len(parts) >= 2:
                last_addr = parts[0].lower()
                inventory[last_addr] = [parts[1], parts[2] if len(parts) > 2 else "", ""]
        elif line.startswith("\t") and last_addr in inventory:
            inventory[last_addr][2] = line.strip().split(":", 1)[0].split()[0]

# Original addresses in the comments just above a function's definition (its
# documentation, then its attributes), in the game's crates and the platform's
# code outside their tests and test helpers. An address on several functions
# (a trait's method and its implementation) is the one the profile has.
addr_re = re.compile(r"\b0x(?:00[4-6][0-9a-f]{5}|100[0-9a-f]{5})\b", re.IGNORECASE)
fn_re = re.compile(r"^(\s*)(?:pub(?:\([^)]*\))?\s+)?(?:(?:const|async|unsafe|default)\s+)*(?:extern\s+\"[^\"]*\"\s+)?fn\s+([A-Za-z_]\w*)")
impl_re = re.compile(r"^(\s*)(?:unsafe\s+)?impl\b(?:\s*<.*?>)?\s+(?:.*?\bfor\s+)?(?:&(?:'\w+\s+)?(?:mut\s+)?)?([\w:]+)")
code_addrs = {}
for root_name in ("crates", "platform"):
    for path in sorted((repo / root_name).rglob("*.rs")):
        rel = path.relative_to(repo).as_posix()
        if any(part in ("target", "tests", "testing") for part in Path(rel).parts) or path.stem in ("build", "testing", "tests"):
            continue
        pending = []
        impls = []
        for number, line in enumerate(path.read_text(encoding="utf-8", errors="replace").splitlines(), 1):
            stripped = line.strip()
            if not stripped:
                pending = []
                continue
            indent = len(line) - len(line.lstrip())
            # An impl block's items are indented under it; its end is not.
            if not stripped.startswith(("//", "#")):
                while impls and indent <= impls[-1][0]:
                    impls.pop()
            if stripped.startswith("//"):
                found = [a.lower() for a in addr_re.findall(stripped)]
                if found:
                    pending = pending + found
                continue
            if stripped.startswith("#["):
                continue
            im = impl_re.match(line)
            if im and stripped.endswith("{"):
                impls.append((indent, im.group(2).split("::")[-1]))
                pending = []
                continue
            fm = fn_re.match(line)
            if fm and pending:
                name = fm.group(2)
                if impls and indent > impls[-1][0]:
                    name = f"{impls[-1][1]}::{name}"
                for a in pending:
                    code_addrs.setdefault(a, []).append((name, rel, number))
            pending = []

all_addrs = sorted(set(code_addrs) | set(inventory))
lines_out = ["# address\tname\treached\tdisposition\tlocation"]
addr_reached = addr_total = inv_reached = inv_unreached = 0
for a in all_addrs:
    if a in code_addrs:
        places = code_addrs[a]
        name, rel, number = next((p for p in places if (p[1], p[2]) in reached_at), places[0])
        hit = reached_at.get((rel, number))
        loc = f"{rel}:{number}"
    else:
        name, loc, _ = inventory[a]
        hit = None
    disp = inventory[a][2] if a in inventory else ""
    status = "yes" if hit is True else ("no" if hit is False else "folded/unknown")
    if hit is not None:
        addr_total += 1
        addr_reached += hit
    if a in inventory:
        if hit is True:
            inv_reached += 1
        else:
            inv_unreached += 1
    lines_out.append(f"{a}\t{name}\t{status}\t{disp}\t{loc}")

addr_out.write_text("\n".join(lines_out) + "\n", encoding="utf-8")
for top in ("crates", "platform"):
    functions = [hit for (rel, _), hit in reached_at.items() if rel.startswith(top + "/")]
    print(f"{top + '/':10} functions: {sum(functions)}/{len(functions)} reached")
print(f"original-address functions matched: {addr_reached}/{addr_total} reached ({len(all_addrs)} total identities)")
if inventory:
    print(f"unreached.txt inventory: {inv_reached} reached in this run, {inv_unreached} not reached")
PY
echo
echo "Summary (see $out/report.txt, $out/functions.txt, $out/addresses.txt):"
tail -n 3 "$out/report.txt"
exit
}
