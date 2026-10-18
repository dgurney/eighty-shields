"""Hand-written functions that take the place of recompiled ones
(docs/ARCHITECTURE.md, "Hand-written functions").

civ3/overrides.toml lists them by name, with the function's entry in each
release (variants.py) and what the tester's overrides suite needs to call it
(tests/gen_overrides.py). For an overridden function the recompiler emits no
body: its name is `<prefix>_<name>`, which direct calls, tail jumps and the
dispatch table (and so rc::call_indirect) reach, and civ3/ defines it.
An entry with `recompiled = true` is a recompiled function that hand-written
code calls: it keeps its body, under the name `<prefix>_<name>`.
"""

from __future__ import annotations

import re
import tomllib
from dataclasses import dataclass

from .cfg import Program, RecompileError

# Results visible to the caller besides esp and the callee-saved registers:
# eax, or edx:eax for 64-bit results.
RETURNS = ("eax", "edx:eax")
_NAME = re.compile(r"[A-Za-z_][A-Za-z0-9_]*")


@dataclass(frozen=True)
class Override:
    name: str
    entry: int
    args: tuple[str, ...]  # the tester's argument kinds (tests/gen_overrides.py)
    returns: str
    recompiled: bool = False  # called by hand-written code, not hand-written


def load(path: str, release: str) -> dict[int, Override]:
    """The overrides of one release, by entry. A function a release does not
    have (one its compiler inlined) has no address for it and is not
    overridden there."""
    with open(path, "rb") as f:
        table = tomllib.load(f)
    out: dict[int, Override] = {}
    for name, spec in table.items():
        # A name like `0066b520` would be the generated name of a function.
        if not isinstance(spec, dict) or not _NAME.fullmatch(name) or re.fullmatch(r"[0-9a-f]{8}", name):
            raise RecompileError(f"{path}: [{name}] is not a C identifier with a table of keys")
        recompiled = spec.get("recompiled", False)
        if recompiled is not True and recompiled is not False:
            raise RecompileError(f"{path}: [{name}] has recompiled = {recompiled!r}, not true or false")
        # A recompiled function is not called by the tester.
        unknown = set(spec) - {"steam", "gog", "recompiled"} - (set() if recompiled else {"args", "returns"})
        if unknown:
            raise RecompileError(f"{path}: [{name}] has unknown keys {', '.join(sorted(unknown))}")
        returns = spec.get("returns", "eax")
        if returns not in RETURNS:
            raise RecompileError(f"{path}: [{name}] returns {returns!r}, not one of {', '.join(RETURNS)}")
        entry = spec.get(release)
        if entry is None:
            continue
        if entry in out:
            raise RecompileError(f"{path}: [{name}] and [{out[entry].name}] are both {entry:08x}")
        out[entry] = Override(name, entry, tuple(spec.get("args", ())), returns, recompiled)
    return out


def check(prog: Program, overrides: dict[int, Override]):
    """Refuses overrides whose calling convention a hand-written function
    cannot keep: it reads and writes the Cpu at its entry and return only.
    A recompiled function that hand-written code calls must likewise take
    and return nothing in the flags and return to its caller. Runs after
    emit.analyze_flags and emit.analyze_returns."""
    owners: dict[int, set[int]] = {}  # instruction -> functions whose CFG has it
    for va, fn in prog.functions.items():
        for b in fn.blocks.values():
            for ins in b.insns:
                owners.setdefault(ins.ip, set()).add(va)
    for va, ov in sorted(overrides.items()):
        fn = prog.functions.get(va)
        if fn is None:
            raise RecompileError(f"override {ov.name}: {va:08x} is not the entry of a function")
        why = None
        if ov.recompiled:
            if va in prog.flag_entry_funcs:
                why = f"reads {', '.join(sorted(prog.flag_entry_funcs[va]))} on entry"
            elif va in prog.flag_return_funcs:
                why = "returns a result in the flags"
            elif any(f == va for f, _ in prog.far_rets) or va in prog.return_frames:
                why = "does not always return to its caller"
            if why:
                raise RecompileError(f"recompiled {ov.name}: {va:08x} {why}, which a hand-written caller "
                                     "cannot handle")
            continue
        if va in prog.flag_entry_funcs:
            why = f"reads {', '.join(sorted(prog.flag_entry_funcs[va]))} on entry"
        elif va in prog.flag_return_funcs:
            why = "returns a result in the flags"
        elif any(f == va for f, _ in prog.far_rets):
            why = "returns through another stack slot than its caller's"
        elif va in prog.return_frames:
            why = "can be left by a callee's return through another stack slot"
        elif fn.resumes:
            why = "has resume points that non-local jumps enter"
        else:
            # Code of the function that another function's CFG also holds:
            # that copy would stay recompiled.
            shared = sorted({f for b in fn.blocks.values() for ins in b.insns for f in owners[ins.ip]} - {va})
            if shared:
                why = f"shares code with {', '.join(f'{f:08x}' for f in shared[:4])}"
        if why:
            raise RecompileError(f"override {ov.name}: {va:08x} {why}, which a hand-written function cannot do")
