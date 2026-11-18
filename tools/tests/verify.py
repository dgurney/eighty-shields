#!/usr/bin/env python3
"""Exact checkpoint evidence reuse. Called under Boat's heavy/run locks.

The identity deliberately covers complete input trees, rather than attempting
callee-level impact analysis. strace checks that the executed audit read no
unaccounted filesystem or network input. Unknown dependencies prevent reuse.
"""

import argparse
import ast
import concurrent.futures
import functools
import hashlib
import gzip
import os
from pathlib import Path
import re
import resource
import shutil
import stat
import subprocess
import time

SCHEMA = 2
# A checkpoint's files (docs/testing.md, "Verified checkpoints"), each of rows
# of tab-separated fields (write_rows). A receipt or manifest of an older
# schema (receipt.json, inputs.json) is never read: its entry doesn't match.
MANIFEST = "inputs.txt"
RECEIPT = "receipt.txt"
CHANGED = "changed-inputs.txt"
ESCAPES = str.maketrans({"\\": "\\\\", "\t": "\\t", "\n": "\\n", "\r": "\\r"})
UNESCAPES = {"\\": "\\", "t": "\t", "n": "\n", "r": "\r"}


def field(value):
    """A value as a row's field: a directory's list of names joined by "/",
    which no name holds, and None, which only a file's time can be, as "-".
    Each kind of entry has its types at fixed places, so the text is the
    value's alone."""
    kind = type(value)
    if kind is str:
        return value.translate(ESCAPES)
    if kind is int or kind is float:
        return repr(value)
    if value is None:
        return "-"
    if kind is bool:
        return "true" if value else "false"
    return "/".join(map(field, value))


def rows_bytes(rows):
    """Rows as lines of their fields, in the rows' order. Names that aren't
    UTF-8 keep their bytes (surrogateescape)."""
    return "".join("\t".join(map(field, row)) + "\n" for row in rows).encode("utf-8", "surrogateescape")


def write_rows(path, rows):
    path.write_bytes(rows_bytes(rows))


def read_rows(path):
    """write_rows's rows, each field as its text; ValueError for a file that
    isn't one, such as one cut short."""
    text = path.read_bytes().decode("utf-8", "surrogateescape")
    if text and not text.endswith("\n"):
        raise ValueError(f"{path} ends inside a row")

    def unescape(f):
        try:
            return re.sub(r"\\(.)", lambda m: UNESCAPES[m[1]], f)
        except KeyError:
            raise ValueError(f"{path} has an unknown escape") from None
    return [[unescape(f) for f in line.split("\t")] for line in text.split("\n")[:-1]]


def only(rows, name):
    """The fields of the one row called `name`, or None for none or several."""
    found = [row[1:] for row in rows if row[0] == name]
    return found[0] if len(found) == 1 else None


def resources():
    own = resource.getrusage(resource.RUSAGE_SELF)
    children = resource.getrusage(resource.RUSAGE_CHILDREN)
    return {"user_s": own.ru_utime + children.ru_utime,
            "system_s": own.ru_stime + children.ru_stime,
            "largest_process_rss_kib": max(own.ru_maxrss, children.ru_maxrss),
            "minor_faults": own.ru_minflt + children.ru_minflt,
            "major_faults": own.ru_majflt + children.ru_majflt}


def digest(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for block in iter(lambda: f.read(1024 * 1024), b""):
            h.update(block)
    return h.hexdigest()


def tree(roots, excluded=(), timed=(), values=()):
    """Content, names, links and permissions, plus requested file metadata."""
    out, files = {}, {}
    excluded, timed, values = set(excluded), set(timed), set(values)
    def times(p):
        if p in values or not timed or not any(parent in timed for parent in [p, *p.parents]):
            return []
        s = p.stat()
        return [s.st_atime_ns, s.st_mtime_ns, s.st_ctime_ns]

    def walk(path):
        if excluded and any(parent in excluded for parent in [path, *path.parents]):
            return
        try:
            s = path.lstat()
            mode = stat.S_IMODE(s.st_mode)
            if stat.S_ISLNK(s.st_mode):
                out[str(path)] = ["link", mode, os.readlink(path)]
            elif stat.S_ISDIR(s.st_mode):
                entries = sorted(path.iterdir())
                out[str(path)] = ["dir", mode, [p.name for p in entries if not any(p == x for x in excluded)], *times(path)]
                for p in entries:
                    walk(p)
            elif stat.S_ISREG(s.st_mode):
                files[path] = mode
            else:
                out[str(path)] = ["special", s.st_mode]
        except PermissionError:
            out[str(path)] = ["unreadable"]
        except FileNotFoundError:
            out[str(path)] = ["absent"]

    for root in roots:
        walk(root)

    def one(item):
        p, mode = item
        try:
            hashed = digest(p)
            # Compilers expand __TIMESTAMP__ from system headers too.
            return str(p), ["file", mode, hashed, None if p in values else p.stat().st_mtime_ns, *times(p)]
        except PermissionError:
            return str(p), ["unreadable"]

    # A future per header/doc file costs more CPU and RAM than the small reads.
    # Batch evenly across workers, and hash overlapping roots' files only once.
    files = list(files.items())
    workers = os.cpu_count()
    with concurrent.futures.ThreadPoolExecutor(max_workers=workers) as pool:
        for rows in pool.map(lambda chunk: [one(item) for item in chunk], [files[i::workers] for i in range(workers)]):
            out.update(rows)
    return out


def ancestor_metadata(roots, extra=()):
    """Key path lookup permissions, without allowing unaccounted child reads."""
    out = {}
    for path in sorted({p for root in roots for p in root.parents} | set(extra)):
        try:
            s = path.lstat()
            # Cargo/CMake resolve config and header paths through these parents.
            # Directory times, live /proc process counts, and unrelated result
            # directories do not change that lookup. Actual input trees below
            # them separately key names, bytes and required file times.
            out[str(path)] = ["metadata", s.st_mode, s.st_uid, s.st_gid]
            if stat.S_ISLNK(s.st_mode):
                out[str(path)].append(os.readlink(path))
        except FileNotFoundError:
            out[str(path)] = ["absent"]
    return out


def seccomp():
    return next(line.split(":", 1)[1].strip() for line in Path("/proc/self/status").read_text().splitlines() if line.startswith("Seccomp:"))


def identity(manifest, env, command):
    """The key of the inputs, the SHA-256 of their manifest, and the manifest:
    the machine's rows, then the environment's and the inputs' sorted."""
    try:
        terminal = os.open("/dev/tty", os.O_RDONLY | os.O_NONBLOCK)
    except OSError:
        controlling_terminal = False
    else:
        controlling_terminal = True
        os.close(terminal)
    # Per-core current MHz is an observation, not an instruction-set identity.
    cpu = Path("/proc/cpuinfo").read_text().split("\n\n")[0]
    cpu = "\n".join(line for line in cpu.splitlines() if not line.startswith("cpu MHz"))
    rows = [("schema", SCHEMA), ("command", *command), ("kernel", *os.uname()), ("cpu", cpu),
            ("affinity", *sorted(os.sched_getaffinity(0))),
            ("memory_bytes", os.sysconf("SC_PHYS_PAGES") * os.sysconf("SC_PAGE_SIZE")),
            ("controlling_terminal", controlling_terminal), ("seccomp", seccomp()),
            ("cgroup", Path("/proc/self/cgroup").read_text()), ("mounts", Path("/proc/self/mountinfo").read_text()),
            *(("environment", k, v) for k, v in sorted(env.items())),
            *(("input", path, *entry) for path, entry in sorted(manifest.items()))]
    encoded = rows_bytes(rows)
    return hashlib.sha256(encoded).hexdigest(), encoded


def evidence(path):
    return {str(p.relative_to(path)): digest(p) for p in sorted(path.rglob("*")) if p.is_file()}


def intact(entry, key):
    """Whether the cache entry's receipt is a complete one of `key`, with the
    manifest whose hash `key` is and the logs it lists."""
    try:
        receipt = read_rows(entry / RECEIPT)
        manifest = digest(entry / MANIFEST)
    except (OSError, ValueError):
        return False
    listed = sorted(tuple(row[1:]) for row in receipt if row[0] == "evidence")
    return (only(receipt, "schema") == [str(SCHEMA)] and only(receipt, "key") == [key] and manifest == key
            and only(receipt, "complete") == ["true"] and listed == sorted(evidence(entry / "logs").items()))


def trace_lines(path):
    pending = {}
    with path.open(errors="strict") as source:
        for line in source:
            line = line.rstrip("\n")
            m = re.match(r"\s*(\d+)\s+(.*)", line)
            pid, line = m.groups() if m else ("0", line)
            if line.startswith(("--- ", "+++ ")):
                continue  # guest fault handling is not a filesystem dependency
            if line.endswith("<unfinished ...>"):
                pending[pid] = line.removesuffix("<unfinished ...>")
                continue
            m = re.match(r"<\.\.\. \w+ resumed>(.*)", line)
            if m:
                line = pending.pop(pid, "UNRESOLVED") + m[1]
            yield pid, line
    if pending:
        yield "0", "UNRESOLVED unfinished dependency calls"


def dependencies(trace, manifest, outputs, after=None, initial_cwd=None, forbidden=()):
    """Every path lookup, including absent files, must fall within keyed trees."""
    unknown = set()
    written = set()
    created = set()
    cwd_by_pid = {}
    executable_by_pid = {}
    internal_sockets = set()
    internal_pipes = set()
    audited_pids = set()
    output_roots = set(outputs)
    forbidden_roots = set(forbidden)
    paths = re.compile(r'"(?:[^"\\]|\\.)*"')
    decode = functools.lru_cache(65536)(ast.literal_eval)
    writes = {"mkdir", "mkdirat", "unlink", "unlinkat", "rmdir", "rename", "renameat", "renameat2",
              "link", "linkat", "symlink", "symlinkat", "chmod", "fchmodat", "utimensat"}
    lookups = {"open", "openat", "openat2", "stat", "lstat", "stat64", "lstat64", "newfstatat", "statx", "statfs", "statfs64",
               "access", "faccessat", "faccessat2", "readlink", "readlinkat", "execve", "execveat", "chdir"}

    # Millions of one-use Cargo/temp paths must not retain their ancestor
    # objects for the whole trace. Common headers still fit the bounded caches.
    @functools.lru_cache(8192)
    def ancestry(path):
        return (path, *path.parents)

    @functools.lru_cache(8192)
    def output_tree(path):
        return any(p in output_roots for p in ancestry(path))

    def output(path):
        return output_tree(path) or any(p in created for p in ancestry(path))

    @functools.lru_cache(65536)
    def covered(path):
        return str(path) in manifest or any(manifest.get(str(p), [None])[0] in {"dir", "absent"} for p in path.parents)

    @functools.lru_cache(65536)
    def resolved(path):
        return path.resolve()

    def infrastructure(path):
        text = str(path)
        proc = re.fullmatch(r"/proc/([^/]+)/(?:cgroup|mountinfo)", text)
        return (text in {"/dev/null", "/dev/zero", "/dev/urandom", "/dev/random", "/proc/cpuinfo", f"/tmp/civ3r-heavy-{os.getuid()}.lock"}
                or re.fullmatch(r"/proc/(?:self|thread-self|\d+)/(?:stat|statm|status|maps|task|fd(?:/\d+)?)", text)
                or proc and (proc[1] in {"self", "thread-self"} or proc[1] in audited_pids))

    for pid, line in trace_lines(trace):
        audited_pids.add(pid)
        if line.startswith("UNRESOLVED"):
            unknown.add(line)
            continue
        name = line.split("(", 1)[0]
        if name in {"unshare", "setns"}:
            unknown.add("namespace change: " + line[:300])
            continue
        if name == "seccomp" and "SECCOMP_SET_MODE" in line or name == "prctl" and "PR_SET_SECCOMP" in line:
            unknown.add("opaque tracee seccomp policy: " + line[:300])
            continue
        if name in {"prctl", "seccomp"}:
            continue  # thread names and process controls are not pathnames
        if name in {"clone", "clone3", "fork", "vfork"}:
            if "CLONE_NEW" in line:
                unknown.add("namespace change: " + line[:300])
            child = re.search(r" = (\d+)$", line)
            if child:
                # A child's exec/chdir can appear before the parent's resumed
                # clone return. Do not overwrite that newer observation.
                cwd_by_pid.setdefault(child[1], cwd_by_pid.get(pid, initial_cwd))
                executable_by_pid.setdefault(child[1], executable_by_pid.get(pid))
            continue
        if name == "fchdir":
            dest = re.search(r"\d+<([^>]+)>", line)
            if dest and line.endswith(" = 0"):
                cwd_by_pid[pid] = Path(dest[1])
            else:
                unknown.add("unresolved directory change: " + line)
            continue
        if name == "socketpair" and re.search(r" = 0$", line):
            internal_sockets.update(re.findall(r"UNIX(?:-STREAM)?:\[(\d+)", line))
            continue
        if name in {"pipe", "pipe2"} and re.search(r" = 0$", line):
            internal_pipes.update(re.findall(r"pipe:\[(\d+)\]", line))
            continue
        if name in {"connect", "recvfrom", "recvmsg", "sendto", "sendmsg", "accept", "accept4"}:
            endpoint = re.search(r"UNIX(?:-STREAM)?:\[(\d+)", line)
            if name != "connect" and endpoint and endpoint[1] in internal_sockets:
                continue  # socketpair created inside this audited process tree
            absent = re.search(r'sun_path=("(?:[^"\\]|\\.)*")', line)
            if name == "connect" and " = -1 ENOENT " in line and absent:
                path = resolved(Path(decode(absent[1])))
                if covered(path) and any(manifest.get(str(p), [None])[0] == "absent" for p in [path, *path.parents]):
                    continue  # keyed absence, no external peer or data
            unknown.add("external resource: " + line[:300])
            continue
        if "(" not in line or name in {"socket", "socketpair", "bind", "listen", "getsockname", "getpeername", "setsockopt", "getsockopt", "shutdown"}:
            continue
        quoted = paths.findall(line)
        if not quoted:
            continue
        if name in {"execve", "execveat"} and re.search(r" = 0$", line):
            executable_by_pid[pid] = Path(decode(quoted[0])).name
        if name in {"statfs", "statfs64"} and executable_by_pid.get(pid) != "cargo":
            unknown.add("unhandled filesystem capacity dependency: " + line[:300])
            continue
        # Cargo util/flock.rs::is_on_nfs_mount reads only f_type. The mount
        # table in identity() accounts for it; free-space counters are unused.
        if name == "getcwd":
            cwd_by_pid[pid] = Path(decode(quoted[0]))
            continue  # current directory derives from traced exec/chdir
        if name not in lookups | writes:
            unknown.add("unhandled dependency call: " + line[:300])
            continue
        if name in {"symlink", "symlinkat"} and line.endswith(" = 0"):
            target, dest = map(decode, quoted[:2])
            directory = re.search(r"(?:AT_FDCWD|\d+)<([^>]+)>", line)
            base = Path(directory[1]) if directory else cwd_by_pid.get(pid, initial_cwd)
            dest = Path(dest) if Path(dest).is_absolute() else base / dest if base else None
            if dest is None:
                unknown.add("unresolved symlink destination: " + line[:300])
            else:
                target = Path(target) if Path(target).is_absolute() else dest.parent / target
                target = Path(os.path.normpath(target))
                if not output(target) and not covered(resolved(target)):
                    unknown.add("symlink target outside identity: " + str(target))
            quoted = quoted[1:]  # target text is not a pathname lookup
        # The first quoted argument is the pathname; exec's argv and readlink's
        # returned text are data. Rename/link have two path arguments.
        count = 2 if name.startswith(("rename", "link", "symlink")) else 1
        for literal in quoted[:count]:
            try:
                text = decode(literal)
            except (SyntaxError, ValueError):
                unknown.add("unparsed pathname: " + literal)
                continue
            if not text:  # AT_EMPTY_PATH operates on the annotated descriptor.
                continue
            path = Path(text)
            if not path.is_absolute():
                cwd = re.search(r"(?:AT_FDCWD|\d+)<([^>]+)>", line)
                parent = Path(cwd[1]) if cwd else cwd_by_pid.get(pid, initial_cwd)
                if parent is None:
                    unknown.add("relative pathname without directory: " + line[:300])
                    continue
                path = parent / path
            path = Path(os.path.normpath(path))
            if re.fullmatch(r"/dev/fd/\d+", str(path)):
                path = Path(f"/proc/{pid}/fd/{path.name}")
            if name in {"readlink", "readlinkat"} and str(path) in {"/proc/self/exe", f"/proc/{pid}/exe"} and len(quoted) > 1:
                executable = resolved(Path(decode(quoted[1])))
                if output(executable) or manifest.get(str(executable), [None])[0] == "file":
                    continue  # the traced executable, not an independent input
            if name == "chdir" and line.endswith(" = 0"):
                cwd_by_pid[pid] = path
            if name in {"mkdir", "mkdirat"} and re.search(r" = 0$", line) and Path("/tmp") in path.parents:
                created.add(path)
            # -yy supplies the actual opened inode's pathname, including when
            # a source/output symlink escapes its tree. Never accept just the
            # lexical prefix of an opened dependency.
            opened = re.search(r" = \d+<([^>]+)>$", line) if name in {"open", "openat", "openat2"} else None
            if opened:
                actual = Path(opened[1].removesuffix(" (deleted)"))
                if any(p in forbidden_roots for p in ancestry(actual)):
                    unknown.add("excluded evidence accessed: " + str(actual))
                writing = bool(re.search(r"O_(?:WRONLY|RDWR|CREAT|TRUNC)", line))
                pipe = re.fullmatch(r"pipe:\[(\d+)\]", str(actual))
                internal_pipe = pipe and pipe[1] in internal_pipes
                if not writing and not internal_pipe and not output(actual) and not infrastructure(actual) and not str(actual).startswith("/memfd:"):
                    known = manifest.get(str(actual))
                    if not known or known[0] not in {"file", "dir"}:
                        unknown.add("opened dependency is not hashed: " + str(actual))
            if infrastructure(path):
                continue  # virtual process paths must not query another live PID
            canonical = resolved(path)
            if any(p in forbidden_roots for p in ancestry(canonical)):
                unknown.add("excluded evidence accessed: " + str(canonical))
                continue
            if any(p in created for p in ancestry(path)):
                continue  # exclusively created test/compiler temporary trees
            changing = (name in writes or name in {"open", "openat", "openat2"} and re.search(r"O_(?:WRONLY|RDWR|CREAT|TRUNC)", line)) and not re.search(r" = -1 \w+ ", line)
            if after is not None and not changing and str(path) not in written and str(path) in manifest and manifest[str(path)] != after.get(str(path)):
                unknown.add("input changed after being read: " + str(path))
            if changing:
                written.add(str(path))
            if output_tree(path):
                continue  # fresh output trees, recreated by the audit
            if infrastructure(path):
                continue
            if str(path) in {"/dev/null", "/dev/zero", "/dev/urandom", "/dev/random"}:
                continue
            # Infrastructure reads its own process ancestry/resources; these
            # decide lock ownership and accounting, never test inputs.
            if re.fullmatch(r"/proc/(?:self|thread-self|\d+)/(?:stat|statm|status|maps|task|fd(?:/\d+)?)", str(path)):
                continue
            if str(path) == "/proc/cpuinfo":
                continue  # normalized instruction-set/CPU identity above
            if str(path) == f"/tmp/civ3r-heavy-{os.getuid()}.lock":
                continue
            if not covered(canonical):
                unknown.add("outside identity: " + str(path))
            elif changing:
                unknown.add("input tree written: " + str(path))
    return sorted(unknown)


def evict(cache, budget, keep):
    entries = sorted((p for p in cache.iterdir() if p.is_dir() and p.name != keep), key=lambda p: p.stat().st_mtime)
    size = lambda p: sum(f.stat().st_size for f in p.rglob("*") if f.is_file())
    total = sum(size(p) for p in cache.iterdir() if p.is_dir())
    for p in entries:
        if total <= budget:
            break
        total -= size(p)
        shutil.rmtree(p)
    kept = cache / keep
    if total > budget and kept.exists():
        shutil.rmtree(kept)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--repo", type=Path, required=True)
    parser.add_argument("--game", type=Path, required=True)
    parser.add_argument("--tester", type=Path, required=True)
    parser.add_argument("--dependencies", type=Path, required=True)
    parser.add_argument("--cache", type=Path, required=True)
    parser.add_argument("--scratch", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--fresh", action="store_true")
    parser.add_argument("--max-bytes", type=int, default=1024 ** 3)
    args = parser.parse_args()
    if not os.environ.get("CIV3R_HEAVY"):
        parser.error("run through tools/tests/boat.sh verified (the heavy lock is required)")
    start = time.monotonic()
    args.cache.mkdir(parents=True, exist_ok=True)
    args.out.mkdir(parents=True, exist_ok=True)
    env = {k: v for k, v in os.environ.items() if k in {
        "PATH", "HOME", "USER", "LOGNAME", "LANG", "TZ", "XDG_CACHE_HOME", "CARGO_HOME", "CARGO_TARGET_DIR", "RUSTUP_HOME",
        "CC", "CXX", "CFLAGS", "CXXFLAGS", "CPPFLAGS", "LDFLAGS", "CPATH", "LIBRARY_PATH", "CMAKE_BUILD_PARALLEL_LEVEL"}
        or k.startswith(("CIV3R_", "DIFFTEST_", "GOLDEN_", "RUST", "CARGO_", "LD_", "MALLOC_"))}
    env.update(CIV3_REPO=str(args.repo), CIV3_DIR=str(args.game), CIV3R_GOLDEN_WORK=str(args.scratch / "golden"),
               CIV3R_PROFILE=str(args.scratch / "profile"), CIV3R_NATIVE_PROFILE=str(args.scratch / "native-profile"),
               DBUS_SESSION_BUS_ADDRESS="disabled:", DBUS_SYSTEM_BUS_ADDRESS="disabled:",
               CARGO_NET_OFFLINE="true", LC_ALL="C.UTF-8", TZ="UTC", PYTHONDONTWRITEBYTECODE="1", SOURCE_DATE_EPOCH="0")
    # Boat puts its live monitor directory on PATH. Only the installed build
    # tools belong in this private audit, not the monitor's changing canary.
    env["PATH"] = "/usr/local/cargo/bin:/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin"
    env.pop("CIV3R_BOAT_RUN", None)
    env.pop("CIV3R_PREFIX_REPLAY", None)
    env.pop("CIV3R_PREFIX_CROSSCHECK", None)
    env.setdefault("CARGO_HOME", str(Path(env["HOME"]) / ".cargo"))
    registry = (Path(env["CARGO_HOME"]) / "registry").resolve()
    if "RUSTUP_HOME" not in env:
        sysroot = Path(subprocess.check_output(["rustc", "--print", "sysroot"], text=True, env=env).strip())
        env["RUSTUP_HOME"] = str(sysroot.parent.parent)
    env.update(HOME=str(args.scratch / "home"), TMPDIR=str(args.scratch / "tmp"), CARGO_HOME=str(args.scratch / "cargo"))
    env["CARGO_TARGET_DIR"] = str(args.scratch / "rust-target")
    # No prior HOME, temporary file or test output may become an unkeyed input.
    # This is the dedicated verification scratch tree, never the source/cache.
    for protected in [args.repo, args.game, args.dependencies, registry, args.cache, args.out]:
        if args.scratch.resolve() == protected.resolve() or args.scratch.resolve() in protected.resolve().parents:
            parser.error("verification scratch must not contain inputs, evidence or the cache")
    if args.scratch.exists():
        for child in args.scratch.iterdir():
            if child.is_dir() and not child.is_symlink():
                shutil.rmtree(child)
            else:
                child.unlink()
    for name in ["HOME", "TMPDIR"]:
        Path(env[name]).mkdir(parents=True, exist_ok=True)
    key_env = {k: v for k, v in env.items() if k not in {"CIV3R_HEAVY", "CIV3R_HEAVY_OWNER", "CIV3R_HEAVY_PID"}}
    # Rust's cgroups::quota / LLVM query presence and resource values, not these
    # files' times. kernfs_init_inode assigns new timestamps after inode eviction;
    # dropping dentries reproduced changed times with byte-identical controllers.
    values = [Path("/proc/sys/vm/overcommit_memory"), Path("/proc/sys/crypto/fips_enabled"),
              Path("/sys/devices/system/cpu/online"), Path("/sys/kernel/mm/transparent_hugepage/enabled")]
    roots = [args.repo, args.game, args.dependencies, Path("/usr"), Path("/etc"), Path("/bin"), Path("/lib"), Path("/lib64"),
             Path("/opt"), Path("/snap"), Path("/include"), registry, Path(env["XDG_CACHE_HOME"]),
             Path("/run/nscd"), Path("/var/run"), Path("/var/ssl"), Path("/dev/tty"), Path("/share"), Path("/rustc"), *values]
    # Rust/LLVM use these resource limits when choosing compiler parallelism.
    # Key actual values in every enclosing cgroup, not live accounting counters.
    for line in Path("/proc/self/cgroup").read_text().splitlines():
        hierarchy, controllers, member = line.split(":", 2)
        if hierarchy != "0" or controllers:
            parser.error("verification requires the Boat cgroup v2 hierarchy")
        group = Path("/sys/fs/cgroup") / member.lstrip("/")
        while group != Path("/sys/fs"):
            files = [group / name for name in ["cpu.max", "cpuset.cpus.effective", "memory.max", "memory.high", "cgroup.controllers"]]
            roots.extend(files)
            values.extend(files)
            group = group.parent
    roots.extend(Path(p).absolute() for p in env["PATH"].split(os.pathsep))
    # Cargo/rustup walk the working directory's ancestors for configuration.
    # Do not import Cargo's mutable global bookkeeping along with these files.
    for parent in args.repo.parents:
        roots.extend(parent / name for name in [".cargo/config", ".cargo/config.toml", "rust-toolchain", "rust-toolchain.toml", "SDL3Config.cmake", "sdl3-config.cmake"])
    roots = list(dict.fromkeys(roots))
    excluded = [args.cache, args.scratch, args.out, args.repo / "tools/tester/target"]
    command = [str(args.tester), "all", "--scratch", str(args.scratch), "--game", str(args.game), "--dependencies", str(args.dependencies)]
    timed = [args.repo, args.game, args.dependencies, registry]
    # Libraries inspect /tmp's permissions even with a private TMPDIR. Its
    # contents remain outside the input inventory and cannot be read as inputs.
    before = ancestor_metadata(roots, [Path("/tmp")]) | tree(roots, excluded, timed, values)
    key, _ = identity(before, key_env, command)
    entry = args.cache / key
    if not args.fresh and intact(entry, key):
        shutil.copytree(entry / "logs", args.out / "logs", dirs_exist_ok=True)
        wall = time.monotonic() - start
        receipt = [["status", "reused exact evidence"] if row[0] == "status" else row
                   for row in read_rows(entry / RECEIPT)
                   if row[0] not in {"verification_wall_s", "verification_resources"}]
        receipt += [("verification_wall_s", wall), *(("verification_resources", k, v) for k, v in resources().items())]
        write_rows(args.out / RECEIPT, receipt)
        print(f"PASS: reused exact evidence {key}; {wall:.1f}s; original {only(receipt, 'executed_at')[0]}")
        return 0
    # Cargo's access-time/GC database and locks are mutable bookkeeping. Seed a
    # clean private Cargo home from the keyed registry instead of treating those
    # databases as immutable toolchain inputs or accepting untraced user config.
    shutil.copytree(registry, Path(env["CARGO_HOME"]) / "registry", symlinks=True)
    trace = args.out / "dependencies.trace"
    # Filter in the kernel: stopping every guest-page mprotect/getrusage only to
    # discard it in strace makes the audit far slower than the selected trace.
    cmd = ["strace", "--seccomp-bpf", "-f", "-qq", "-yy", "-s", "65536", "-e", "signal=none", "-e", "trace=%file,%network,%process,fchdir,pipe,pipe2,prctl,seccomp", "-o", str(trace), *command]
    status = subprocess.run(cmd, cwd=args.repo, env=env, stdin=subprocess.DEVNULL).returncode
    logs = args.scratch / "civ3-all/logs"
    if logs.exists():
        shutil.copytree(logs, args.out / "logs", dirs_exist_ok=True)
        for name in ["profile", "native-profile"]:
            folder = args.scratch / name
            if folder.exists():
                shutil.copytree(folder, args.out / "logs" / name)
    after = ancestor_metadata(roots, [Path("/tmp")]) | tree(roots, excluded, timed, values)
    # The shared Cargo/FFmpeg cache can gain derived outputs during the audit.
    # The final manifest keys their exact bytes too; source, assets, system and
    # frozen dependency inputs must remain byte-identical throughout.
    mutable = Path(env["XDG_CACHE_HOME"])
    stable = lambda m: {p: v for p, v in m.items() if not (Path(p) == mutable or mutable in Path(p).parents)}
    problems = dependencies(trace, before, [args.scratch, args.out, mutable, args.repo / "tools/tester/target"], after, args.repo, [args.cache])
    if seccomp() != "0":
        problems.append("opaque inherited seccomp policy")
    stable_before, stable_after = stable(before), stable(after)
    if stable_before != stable_after:
        changed = {p: [stable_before.get(p), stable_after.get(p)] for p in stable_before.keys() | stable_after.keys()
                   if stable_before.get(p) != stable_after.get(p)}
        write_rows(args.out / CHANGED, [(when, p, *(listed or ["unlisted"])) for p in sorted(changed)
                                        for when, listed in zip(["before", "after"], changed[p])])
        problems.extend("stable input changed: " + p for p in sorted(changed)[:20])
    key, manifest = identity(after, key_env, command)
    if logs.exists():
        with trace.open("rb") as src, gzip.open(args.out / "logs/dependencies.trace.gz", "wb", compresslevel=1) as dest:
            shutil.copyfileobj(src, dest, length=1024 * 1024)
        trace.unlink()
    provenance = args.out.parent.parent / "source.txt"
    complete = status == 0 and not problems
    wall = time.monotonic() - start
    outcome = "executed now" if status == 0 else "not covered"
    receipt = [("schema", SCHEMA), ("key", key), ("status", outcome), ("complete", complete), ("exit_status", status),
               *(("unresolved", p) for p in problems),
               ("executed_at", time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime())), ("original_run", str(args.out)),
               ("source_provenance", provenance.read_text() if provenance.exists() else "local input manifest"),
               ("wall_s", wall), *(("evidence", p, h) for p, h in evidence(args.out / "logs").items()),
               *(("resources", k, v) for k, v in resources().items())]
    (args.out / MANIFEST).write_bytes(manifest)
    write_rows(args.out / RECEIPT, receipt)
    if complete:
        entry = args.cache / key
        tmp = args.cache / f"pending-{os.getpid()}"
        tmp.mkdir()
        shutil.copytree(args.out / "logs", tmp / "logs")
        shutil.copy(args.out / MANIFEST, tmp / MANIFEST)
        shutil.copy(args.out / RECEIPT, tmp / RECEIPT)
        if entry.exists():
            shutil.rmtree(entry)
        tmp.rename(entry)
        evict(args.cache, args.max_bytes, key)
    print(f"{'PASS' if status == 0 else 'FAIL'}: {outcome}; reusable={complete}; {wall:.1f}s")
    for problem in problems[:20]:
        print("no reusable evidence: " + problem)
    return status


if __name__ == "__main__":
    raise SystemExit(main())
