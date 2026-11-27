#!/usr/bin/env bash
# Runs the golden master's sessions on a build configured with -DCIV3_COVERAGE=ON
# (docs/ARCHITECTURE.md, "Testing aids") using compiler coverage instrumentation
# (Clang -fprofile-instr-generate -fcoverage-mapping or GCC --coverage).
#
#   tools/tests/coverage.sh [--mp] [--sessions=<list>] <build> <out>
#
# Per-session raw profiles are kept in <out>/<session>.profraw (Clang) or
# <out>/<session>/ (GCC), and hashes in <out>/golden.txt (or <out>/mp.txt for
# --mp). On Clang builds, llvm-profdata and llvm-cov produce:
#   <out>/coverage.profdata  merged profile across the run
#   <out>/report.txt         file-level coverage report for civ3/ and jgl/
#   <out>/functions.txt      function-level coverage report for civ3/ and jgl/
#   <out>/addresses.txt      reached/unreached functions matched to original
#                            addresses and tools/tests/unreached.txt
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
	*) echo "usage: $0 [--mp] [--sessions=<list>] <build> <out>" >&2; exit 2 ;;
	esac
done
build=${1:?usage: $0 [--mp] [--sessions=<list>] <build> <out>}
out=${2:?usage: $0 [--mp] [--sessions=<list>] <build> <out>}
repo=$(cd "$(dirname "$0")/../.." && pwd)
build=$(cd "$build" && pwd)
CIV3_DIR=${CIV3_DIR:-$repo/game_gog}
export CIV3_DIR
if [[ ! -f $build/CMakeCache.txt ]] || ! grep -q '^CIV3_COVERAGE:BOOL=ON' "$build/CMakeCache.txt"; then
	echo "coverage.sh: $build is not a coverage build (-DCIV3_COVERAGE=ON)" >&2
	exit 2
fi
mkdir -p "$out"
out=$(cd "$out" && pwd)
rm -f "$out"/*.profraw "$out/coverage.profdata" "$out/report.txt" "$out/functions.txt" "$out/addresses.txt"

if [[ -n $mp ]]; then
	COVERAGE_DIR=$out "$repo/tools/tests/tool.sh" golden mp "${sessions[@]}" "$build" >"$out/mp.txt"
else
	COVERAGE_DIR=$out "$repo/tools/tests/tool.sh" golden "${sessions[@]}" "$build" >"$out/golden.txt"
fi

compiler=$(sed -n 's/^CIV3_CXX_COMPILER_ID:INTERNAL=//p' "$build/CMakeCache.txt")
if [[ $compiler == *Clang* ]]; then
	shopt -s nullglob
	raws=("$out"/*.profraw)
	shopt -u nullglob
	if ((${#raws[@]} == 0)); then
		echo "coverage.sh: no .profraw files written to $out" >&2
		exit 1
	fi
	llvm-profdata merge -sparse "${raws[@]}" -o "$out/coverage.profdata"
	demangler=()
	if command -v c++filt >/dev/null 2>&1; then
		demangler=(-Xdemangler=c++filt)
	fi
	llvm-cov report "${demangler[@]}" --compilation-dir="$build" \
		"$build/Civ3Remaster" -instr-profile="$out/coverage.profdata" \
		"$repo/civ3" "$repo/jgl" >"$out/report.txt"
	llvm-cov report "${demangler[@]}" --compilation-dir="$build" --show-functions \
		"$build/Civ3Remaster" -instr-profile="$out/coverage.profdata" \
		"$repo/civ3" "$repo/jgl" >"$out/functions.txt"
	python3 -B - "$repo" "$out/functions.txt" "$out/addresses.txt" <<'PY'
import re
import sys
from pathlib import Path

repo = Path(sys.argv[1]).resolve()
funcs_path = Path(sys.argv[2])
addr_out = Path(sys.argv[3])

# Parse `llvm-cov report --show-functions` plain-text output.
# Section headers look like `File '<path>':` followed by rows:
#   <demangled name>  <regions> <missed> <cover%> <lines> <missed> <cover%> ...
cur_rel = None
reached_by_file_ident = {}
reached_by_ident = {}
file_totals = {"civ3": [0, 0], "jgl": [0, 0]}  # [executed, total]
row_re = re.compile(
    r"^(?P<name>.+?)\s+(?P<regions>\d+)\s+(?P<missed>\d+)\s+[\d.]+%\s+(?P<lines>\d+)\s+(?P<missed_lines>\d+)\s+[\d.]+%"
)

for raw in funcs_path.read_text(encoding="utf-8", errors="replace").splitlines():
    line = raw.rstrip()
    if not line or line.startswith("-") or line.startswith("Name ") or line.startswith("TOTAL"):
        continue
    if line.startswith("File '") and line.endswith("':"):
        p = Path(line[6:-2])
        try:
            cur_rel = p.resolve().relative_to(repo).as_posix()
        except ValueError:
            cur_rel = p.as_posix()
        continue
    m = row_re.match(line)
    if not m or cur_rel is None:
        continue
    name = m.group("name").strip()
    regions = int(m.group("regions"))
    missed = int(m.group("missed"))
    executed = regions > 0 and missed < regions
    if cur_rel.endswith(".cpp"):
        bucket = "jgl" if cur_rel.startswith("jgl/") else "civ3"
        file_totals[bucket][0] += int(executed)
        file_totals[bucket][1] += 1
    # Extract base identifier before '(' and after last '::' (or file prefix for static).
    base = name.split("(", 1)[0]
    if ":" in base and "::" not in base:
        base = base.rsplit(":", 1)[-1]
    parts = [p.strip() for p in base.split("::") if p.strip() and p.strip() != "(anonymous namespace)"]
    if not parts:
        continue
    leaf = parts[-1]
    reached_by_file_ident[(cur_rel, leaf)] = reached_by_file_ident.get((cur_rel, leaf), False) or executed
    reached_by_ident[leaf] = reached_by_ident.get(leaf, False) or executed
    if len(parts) >= 2:
        joined = "_".join(parts[-2:])
        reached_by_file_ident[(cur_rel, joined)] = reached_by_file_ident.get((cur_rel, joined), False) or executed
        reached_by_ident[joined] = reached_by_ident.get(joined, False) or executed

# Load original-address inventory from tools/tests/unreached.txt.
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
            disp = line.strip().split(":", 1)[0].split()[0]
            inventory[last_addr][2] = disp

# Scan source comments in civ3/ and jgl/ for original hex addresses near definitions.
addr_re = re.compile(r"\b0x(?:00[4-6][0-9a-f]{5}|100[0-9a-f]{5})\b", re.IGNORECASE)
def_re = re.compile(r"^\s*(?:[\w:*&<>~]+\s+)+([A-Za-z_]\w*)\s*\(")
code_addrs = {}
for root_name in ("civ3", "jgl"):
    for path in sorted((repo / root_name).rglob("*.cpp")):
        if "/test/" in path.as_posix():
            continue
        lines = path.read_text(encoding="utf-8", errors="replace").splitlines()
        pending = []
        for line in lines:
            stripped = line.strip()
            if stripped.startswith("//"):
                found = [a.lower() for a in addr_re.findall(stripped)]
                if found:
                    pending = found
                continue
            if not stripped:
                pending = []
                continue
            if pending:
                dm = def_re.match(line)
                if dm and dm.group(1) not in ("if", "for", "while", "switch", "return"):
                    ident = dm.group(1)
                    rel = path.relative_to(repo).as_posix()
                    for a in pending:
                        code_addrs.setdefault(a, (ident, rel))
                    pending = []

all_addrs = sorted(set(code_addrs) | set(inventory))
lines_out = ["# address\tname\treached\tdisposition\tlocation"]
addr_reached = 0
addr_total = 0
inv_reached = 0
inv_unreached = 0
for a in all_addrs:
    if a in code_addrs:
        ident, loc = code_addrs[a]
    else:
        ident, loc, _ = inventory[a]
    disp = inventory[a][2] if a in inventory else ""
    hit = reached_by_file_ident.get((loc, ident))
    if hit is None:
        hit = reached_by_ident.get(ident)
    status = "yes" if hit is True else ("no" if hit is False else "folded/unknown")
    if hit is not None:
        addr_total += 1
        if hit:
            addr_reached += 1
    if a in inventory:
        if hit is True:
            inv_reached += 1
        else:
            inv_unreached += 1
    lines_out.append(f"{a}\t{ident}\t{status}\t{disp}\t{loc}")

addr_out.write_text("\n".join(lines_out) + "\n", encoding="utf-8")
print(f"civ3/ .cpp functions: {file_totals['civ3'][0]}/{file_totals['civ3'][1]} reached")
print(f"jgl/  .cpp functions: {file_totals['jgl'][0]}/{file_totals['jgl'][1]} reached")
print(f"original-address functions matched: {addr_reached}/{addr_total} reached ({len(all_addrs)} total identities)")
if inventory:
    print(f"unreached.txt inventory: {inv_reached} reached in this run, {inv_unreached} not reached")
PY
	echo
	echo "Summary (see $out/report.txt, $out/functions.txt, $out/addresses.txt):"
	tail -n 3 "$out/report.txt"
else
	echo "coverage.sh: GCC .gcda profiles written per session under $out/<session>/"
	echo "Use a Clang -DCIV3_COVERAGE=ON build for merged llvm-cov reports."
fi
exit
}
