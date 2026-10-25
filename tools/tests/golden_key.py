#!/usr/bin/env python3
"""Prints the key of a build's golden.sh results (golden-check.sh), or
those of its stack audit's sessions (stack-audit.sh): a hash of everything
they depend on, so that a check can take them from an earlier one whose
key was the same instead of playing the sessions again.

    tools/tests/golden_key.py <build> <install> <mode> [<file>...]
    tools/tests/golden_key.py --sessions <build> <install> <mode> <listing> [<file>...]

The results depend on the game the build plays and on what plays and
hashes it:
- the build's executable without its debug information (and build ID,
  which hashes that information too), which a change to code that the
  build does not compile leaves as it was;
- the install: its executables, and the size and time of every other file;
- the mode, a string: golden.sh's unset-bytes mode (GOLDEN_UNSET), the
  audits' poison options;
- the other files that play the sessions, the given ones;
- the shared libraries the executable loads (SDL and FreeType draw what the
  memory hashes see, libm computes) and the CPU's features, which pick
  their code;
- for golden.sh's results, all of saves/, golden.sh and
  golden-sessions.sh, which play the sessions, and savediff.py, which
  hashes the saves.

With --sessions, it prints a key per session of the listing, a file with
a line per session as golden.sh --list prints them: its name, the files
its results depend on (space-separated, relative to the repository) and
the rest of its definition, tab-separated. A session's key is of the
above but golden.sh's files, the line, and the files it names, so that a
session added or changed leaves the others' keys as they were. Each is
printed as "<name> <key>", in the listing's order.
"""

from __future__ import annotations

import hashlib
import os
import platform
import re
import shutil
import subprocess
import sys
import tempfile

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))


def file_hash(path: str) -> str:
    with open(path, "rb") as f:
        return hashlib.file_digest(f, "sha256").hexdigest()


def code_hash(exe: str) -> str:
    """The executable's hash without its debug information."""
    with tempfile.TemporaryDirectory() as d:
        out = os.path.join(d, "exe")
        if shutil.which("objcopy"):
            subprocess.run(["objcopy", "--strip-debug", "--remove-section=.note.gnu.build-id", exe, out],
                           check=True)
        else:
            # macOS: the debug information is in the objects, the symbols
            # that point there in the executable.
            subprocess.run(["strip", "-S", "-o", out, exe], check=True, capture_output=True)
        return file_hash(out)


def libraries(exe: str) -> list[str]:
    if shutil.which("ldd"):
        out = subprocess.run(["ldd", exe], check=True, capture_output=True, text=True).stdout
        return sorted({m.group(1) for m in re.finditer(r"(?:=>\s*)?(/\S+)\s+\(0x", out)})
    out = subprocess.run(["otool", "-L", exe], check=True, capture_output=True, text=True).stdout
    return sorted({line.split()[0] for line in out.splitlines()[1:] if line.strip().startswith("/")})


def cpu_features() -> str:
    try:
        with open("/proc/cpuinfo") as f:
            return next((line for line in f if line.startswith(("flags", "Features"))), "")
    except FileNotFoundError:
        out = subprocess.run(["sysctl", "-n", "machdep.cpu.brand_string", "hw.optional"],
                             capture_output=True, text=True)
        return platform.machine() + out.stdout


def common(build: str, install: str, mode: str, files: list[str]) -> list[str]:
    exe = os.path.join(build, "Civ3Remaster")
    lines = [f"mode={mode}", f"code {code_hash(exe)}"]
    for d, dirs, names in os.walk(install, followlinks=True):
        dirs.sort()
        for f in sorted(names):
            p = os.path.join(d, f)
            rel = os.path.relpath(p, install)
            if f.lower().endswith((".exe", ".dll")):
                lines.append(f"install {rel} {file_hash(p)}")
            else:
                st = os.stat(p)
                lines.append(f"install {rel} {st.st_size} {st.st_mtime_ns}")
    for f in files:
        lines.append(f"{os.path.relpath(f, REPO)} {file_hash(f)}")
    for lib in libraries(exe):
        lines.append(f"library {lib} {file_hash(lib)}")
    lines.append(f"cpu {cpu_features().strip()}")
    return lines


def key(lines: list[str]) -> str:
    return hashlib.sha256("\n".join(lines).encode()).hexdigest()


def main() -> int:
    if len(sys.argv) >= 6 and sys.argv[1] == "--sessions":
        build, install, mode, listing = sys.argv[2:6]
        lines = ["audit session 1"] + common(build, install, mode, sys.argv[6:])
        with open(listing) as f:
            for line in f.read().splitlines():
                name, files = line.split("\t")[:2]
                own = [f"session {line}"]
                for p in files.split():
                    own.append(f"file {p} {file_hash(os.path.join(REPO, p))}")
                print(name, key(lines + own))
        return 0
    if len(sys.argv) < 4 or sys.argv[1] == "--sessions":
        print(__doc__, file=sys.stderr)
        return 2
    build, install, mode = sys.argv[1:4]
    tests = os.path.join(REPO, "tools", "tests")
    files = [os.path.join(tests, f) for f in ("golden.sh", "golden-sessions.sh", "savediff.py")] + sys.argv[4:]
    lines = ["golden results 1"] + common(build, install, mode, files)
    saves = os.path.join(REPO, "saves")
    for f in sorted(os.listdir(saves)):
        lines.append(f"saves/{f} {file_hash(os.path.join(saves, f))}")
    print(key(lines))
    return 0


if __name__ == "__main__":
    sys.exit(main())
