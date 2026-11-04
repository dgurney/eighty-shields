"""Tester options that need neither state modules nor a native build."""

from __future__ import annotations

import hashlib
import os


def default_build_dir(root: str, name: str) -> str:
    """Where a checkout's tester builds by default: in the user's cache
    directory, outside the checkout (whose build/ is CMake's), one per
    checkout so that worktrees do not share objects or specs."""
    cache = os.environ.get("XDG_CACHE_HOME") or os.path.join(os.path.expanduser("~"), ".cache")
    root = os.path.realpath(root)
    tag = hashlib.sha256(root.encode()).hexdigest()[:8]
    return os.path.join(cache, "civ3-difftest", f"{os.path.basename(root)}-{tag}", name)


def check_tracing(long_ok: bool):
    """Called by the CLIs before costly preparation, and by Build.run for
    callers that use the harness directly."""
    if long_ok:
        return
    if "DIFFTEST_TRACE" in os.environ:
        raise SystemExit("instruction tracing (DIFFTEST_TRACE) requires --long")
    try:
        fill_traces = int(os.environ.get("DIFFTEST_FILL_TRACES") or "0")
    except ValueError:
        raise SystemExit("DIFFTEST_FILL_TRACES must be an integer") from None
    if fill_traces > 0:
        raise SystemExit("fill tracing (DIFFTEST_FILL_TRACES > 0) requires --long")
