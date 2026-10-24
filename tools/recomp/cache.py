"""The recompiler's output, kept for other build directories and checkouts
(`python -m recomp --cache <dir>`, cmake/Recompile.cmake).

An output depends only on what the recompiler reads: its own code and data
(tools/recomp/*.py, tools/recomp/data/, and tools/uv.lock for the decoder's
version), the Python that runs it, the files its arguments name, and its
options. Each output is kept by a hash of all of these, file contents
rather than their paths or times, so a build directory configured with the
same inputs as another, in any checkout, takes the other's output instead
of recompiling. The outputs last used are kept, up to LIMIT bytes.
"""

from __future__ import annotations

import hashlib
import io
import os
import sys
import tarfile
import tempfile

TOOLS = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LIMIT = 2 << 30


def _recompiler_files() -> list[str]:
    pkg = os.path.join(TOOLS, "recomp")
    files = [os.path.join(pkg, f) for f in os.listdir(pkg) if f.endswith(".py")]
    files += [os.path.join(d, f) for d, _, fs in os.walk(os.path.join(pkg, "data")) for f in fs]
    return sorted(files) + [os.path.join(TOOLS, "uv.lock")]


def _file_hash(path: str) -> str:
    with open(path, "rb") as f:
        return hashlib.file_digest(f, "sha256").hexdigest()


def key(files: dict[str, str | None], options: list[str]) -> str:
    """The key of an output: `files` are the arguments that name files (by
    argument, None for one not given), `options` the others."""
    h = hashlib.sha256(b"recomp cache 1\n")
    h.update(f"{sys.version}\n".encode())
    for path in _recompiler_files():
        h.update(f"{os.path.relpath(path, TOOLS)} {_file_hash(path)}\n".encode())
    for arg, path in sorted(files.items()):
        h.update(f"{arg} {_file_hash(path) if path else '-'}\n".encode())
    for o in options:
        h.update(f"{o}\n".encode())
    return h.hexdigest()


def restore(cache: str, k: str, out: str) -> str | None:
    """Writes the output kept as `k` to `out`; returns the summary line its
    run printed, or None if it is not kept."""
    path = os.path.join(cache, k + ".tar.gz")
    try:
        with tarfile.open(path, "r:gz") as tar:
            tar.extractall(out, filter="data")
    except FileNotFoundError:
        return None
    os.utime(path)
    with open(os.path.join(out, ".summary")) as f:
        line = f.read().strip()
    os.unlink(os.path.join(out, ".summary"))
    return line


def keep(cache: str, k: str, out: str, line: str):
    """Keeps the output in `out`, whose run printed `line`, as `k`, and drops
    the outputs used longest ago beyond LIMIT."""
    os.makedirs(cache, exist_ok=True)
    fd, tmp = tempfile.mkstemp(dir=cache, prefix=k + ".", suffix=".tmp")
    try:
        with os.fdopen(fd, "wb") as f, tarfile.open(fileobj=f, mode="w:gz", compresslevel=3) as tar:
            for name in sorted(os.listdir(out)):
                tar.add(os.path.join(out, name), name)
            data = (line + "\n").encode()
            info = tarfile.TarInfo(".summary")
            info.size = len(data)
            tar.addfile(info, io.BytesIO(data))
        # Atomic: a build reading it never sees it half written.
        os.replace(tmp, os.path.join(cache, k + ".tar.gz"))
    except BaseException:
        os.unlink(tmp)
        raise
    kept = sorted((e for e in os.scandir(cache) if e.name.endswith(".tar.gz")),
                  key=lambda e: e.stat().st_mtime, reverse=True)
    total = 0
    for e in kept:
        total += e.stat().st_size
        if total > LIMIT and e.name != k + ".tar.gz":
            os.unlink(e.path)
