"""The machine's lock for heavy work: a tester run, or a script of the game's
tests (tools/tests/heavy.sh). One holds it at a time, for the whole run, and
uses every CPU itself (CIV3R_JOBS of them, by default all); another waits for
it to end. Two side by side would each take all the CPUs and finish no sooner
together than one after the other. The holder runs at the lowest priority
(nice 19), so the machine stays usable while it runs.

The lock is an flock on LOCK, which the kernel releases when the last
process holding it ends, however it ends: nothing is left behind for a later
run to clean up. The holder's children inherit it (its descriptor's number
is in CIV3R_HEAVY), so a script that another script runs, or a tester run
that a script starts, goes on under its parent's lock rather than waiting
for it. A Python parent's subprocess closes descriptors it isn't told to
pass on, so a child whose ancestor holds the lock (the pid that
CIV3R_HEAVY_OWNER names, the holder's pid that the lock's file names) holds
it too, without the descriptor; it would otherwise wait for its own parent
for ever.

As a program, for the shell scripts (Windows has no flock and runs neither):

    python3 heavy.py <what> -- <command> [<argument>...]

takes the lock, unless the process already holds it, and runs the command in
its place (exec), with the lock.
"""

from __future__ import annotations

import contextlib
import os
import sys
import time

try:
    import fcntl
except ImportError:  # Windows
    fcntl = None

LOCK = f"/tmp/civ3r-heavy-{os.getuid()}.lock" if hasattr(os, "getuid") else ""
ENV = "CIV3R_HEAVY"


def _parent(pid: int) -> int:
    """The parent of process `pid`, 0 if it can't be told."""
    try:
        with open(f"/proc/{pid}/stat") as f:
            return int(f.read().rsplit(")", 1)[1].split()[1])
    except (OSError, IndexError, ValueError):
        pass
    try:
        import subprocess
        return int(subprocess.run(["ps", "-o", "ppid=", "-p", str(pid)], capture_output=True,
                                  text=True).stdout.strip() or 0)
    except (OSError, ValueError):
        return 0


def _ancestor_holds() -> bool:
    """Whether the process CIV3R_HEAVY_OWNER names is an ancestor of this one
    and the lock's file names it as the holder."""
    owner = os.environ.get(ENV + "_OWNER", "")
    if not owner.isdigit() or not LOCK:
        return False
    try:
        with open(LOCK) as f:
            if f"(pid {owner}," not in f.read():
                return False
    except OSError:
        return False
    pid = os.getppid()
    while pid > 1:
        if pid == int(owner):
            return True
        pid = _parent(pid)
    return False


def jobs() -> int:
    """The processes a heavy run runs at once: CIV3R_JOBS, or one per CPU
    this process may run on."""
    if os.environ.get("CIV3R_JOBS"):
        return int(os.environ["CIV3R_JOBS"])
    return len(os.sched_getaffinity(0)) if hasattr(os, "sched_getaffinity") else os.cpu_count() or 4


def held() -> bool:
    """Whether this process has the lock from its parent: CIV3R_HEAVY names
    an open descriptor of the lock's file. A name alone (a process started
    from a holder's environment but without its descriptors) is not the
    lock."""
    fd = os.environ.get(ENV, "")
    if not fd.isdigit() or not LOCK:
        return False
    try:
        a, b = os.fstat(int(fd)), os.stat(LOCK)
    except OSError:
        return _ancestor_holds()
    return (a.st_dev, a.st_ino) == (b.st_dev, b.st_ino) or _ancestor_holds()


def acquire(what: str) -> int | None:
    """Takes the lock for `what` (said to a run that waits for it), unless
    this process holds it already, and lowers this process's priority. The
    descriptor, which children inherit; None if there was nothing to take."""
    if fcntl is None or held():
        return None
    fd = os.open(LOCK, os.O_RDWR | os.O_CREAT, 0o600)
    try:
        fcntl.flock(fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
    except BlockingIOError:
        holder = os.pread(fd, 4096, 0).decode(errors="replace").strip() or "unknown"
        print(f"waiting for the machine's heavy run to end: {holder}", file=sys.stderr, flush=True)
        fcntl.flock(fd, fcntl.LOCK_EX)
    os.ftruncate(fd, 0)
    os.pwrite(fd, f"{what} (pid {os.getpid()}, since {time.strftime('%H:%M')})\n".encode(), 0)
    os.set_inheritable(fd, True)
    os.environ[ENV] = str(fd)
    os.environ[ENV + "_OWNER"] = str(os.getpid())
    with contextlib.suppress(OSError):
        os.nice(19 - os.nice(0))
    return fd


def release(fd: int | None):
    """Lets go of the lock that acquire took (None: it took none)."""
    if fd is not None:
        os.environ.pop(ENV, None)
        os.environ.pop(ENV + "_OWNER", None)
        os.close(fd)


@contextlib.contextmanager
def hold(what: str):
    """Holds the lock while the block runs (acquire)."""
    fd = acquire(what)
    try:
        yield
    finally:
        release(fd)


def main(argv: list[str]) -> int:
    if len(argv) < 3 or argv[1] != "--":
        print(__doc__, file=sys.stderr)
        return 2
    acquire(argv[0])
    # The command is this process (exec): the script knows by its own pid
    # that it runs under the lock now.
    os.environ[ENV + "_PID"] = str(os.getpid())
    os.execvp(argv[2], argv[2:])


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
