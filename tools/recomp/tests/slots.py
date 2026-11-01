"""The limit on the processes that the tests run at once, shared with the
game's test scripts (tools/tests/slots.sh): CIV3R_JOBS slots (by default the
number of CPUs) for every run of the user on the machine together, so that
two tester runs, or a tester run beside golden-check.sh, do not each take
all the CPUs. A slot is a directory under CIV3R_SLOTS (by default
$TMPDIR/civ3r-slots-<uid>) that mkdir takes atomically, holding the pid of
the process that has it; one whose process is gone (a run that was killed)
is taken back. The protocol is slots.sh's, so either takes the other's.
"""

from __future__ import annotations

import contextlib
import os
import shutil
import sys
import time


def _jobs() -> int:
    return int(os.environ.get("CIV3R_JOBS") or os.cpu_count() or 4)


def _root() -> str:
    return os.environ.get("CIV3R_SLOTS") or os.path.join(os.environ.get("TMPDIR") or "/tmp",
                                                         f"civ3r-slots-{os.getuid()}")


def _alive(pid: int) -> bool:
    try:
        os.kill(pid, 0)
    except ProcessLookupError:
        return False
    except PermissionError:
        return True
    return True


@contextlib.contextmanager
def slot():
    """Holds one of the machine's slots while the block runs, waiting for
    one to be free."""
    root = _root()
    os.makedirs(root, exist_ok=True)
    while True:
        for k in range(_jobs()):
            path = os.path.join(root, str(k))
            try:
                os.mkdir(path)
            except FileExistsError:
                # A slot taken a moment ago has no pid yet: it is in use.
                try:
                    with open(os.path.join(path, "pid")) as f:
                        pid = int(f.read())
                except (OSError, ValueError):
                    continue
                if not _alive(pid):
                    stale = f"{path}.stale.{os.getpid()}"
                    with contextlib.suppress(OSError):
                        os.rename(path, stale)
                        shutil.rmtree(stale, ignore_errors=True)
                continue
            # Another process that found the slot's last owner gone may have
            # moved the slot aside since: it is not ours, and we try again.
            try:
                with open(os.path.join(path, "pid"), "w") as f:
                    f.write(f"{os.getpid()}\n")
            except FileNotFoundError:
                continue
            try:
                yield
            finally:
                shutil.rmtree(path, ignore_errors=True)
            return
        time.sleep(0.2)


@contextlib.contextmanager
def whole_run(what: str):
    """Holds the machine's one lock for a run of the whole suite while the
    block runs, waiting for it to be free: two whole runs at once each take
    several times as long, as they share the slots, and neither tells more
    than the one alone. `what` says whose run it is to a run that waits.
    A lock whose process is gone is taken back, as a slot is."""
    root = _root()
    os.makedirs(root, exist_ok=True)
    path = os.path.join(root, "whole-run")
    said = False
    while True:
        try:
            os.mkdir(path)
        except FileExistsError:
            try:
                with open(os.path.join(path, "pid")) as f:
                    pid, holder = f.read().split("\n", 1)
                pid = int(pid)
            except (OSError, ValueError):
                time.sleep(0.2)
                continue
            if not _alive(pid):
                stale = f"{path}.stale.{os.getpid()}"
                with contextlib.suppress(OSError):
                    os.rename(path, stale)
                    shutil.rmtree(stale, ignore_errors=True)
                continue
            if not said:
                print(f"waiting for another run of the whole suite to end: {holder.strip()} (pid {pid}); "
                      f"--filter runs only the tests you need, without waiting", file=sys.stderr)
                said = True
            time.sleep(5)
            continue
        try:
            with open(os.path.join(path, "pid"), "w") as f:
                f.write(f"{os.getpid()}\n{what}, since {time.strftime('%H:%M')}\n")
        except FileNotFoundError:
            continue  # moved aside by a process that found its last owner gone
        try:
            yield
        finally:
            shutil.rmtree(path, ignore_errors=True)
        return
