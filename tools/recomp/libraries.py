"""The statically linked libraries of Civ3Conquests.exe (data/areas.toml):
the code their entries reach, or the runs of code areas.toml gives them,
which the progress report counts apart (report.py), and the libraries
that are dropped rather than rewritten, which the recompiler leaves out
(docs/ARCHITECTURE.md, "Dropped libraries").

A library is dropped once each of its entries is either in overrides.toml
with `dropped = true` or one that areas.toml says nothing reaches
(`unreachable`), which keeps only a body that traps. Its other functions
are then unreachable, unless code outside it calls them past its entries
or takes their addresses, which dropped() refuses.
"""

from __future__ import annotations

import os
import tomllib
from dataclasses import dataclass

import iced_x86 as ix

from .cfg import Program, RecompileError
from .variants import DATA

AREAS = os.path.join(DATA, "areas.toml")


@dataclass
class Library:
    name: str
    title: str
    issue: int | None
    functions: set[int]
    entries: list[int]
    # Functions of it that code outside it calls, which are not entries.
    leaks: dict[int, set[int]]
    # The entries that nothing reaches (`unreachable`), among `entries`.
    unreachable: set[int]


@dataclass
class Dropped:
    """What the recompiler leaves out of the dropped libraries: functions
    it emits nothing for, and unreachable entries it emits a trap for."""
    gone: set[int]
    traps: set[int]


def load_areas() -> dict:
    with open(AREAS, "rb") as f:
        return tomllib.load(f)


def edges(prog: Program, fn) -> set[int]:
    """The functions `fn` calls or tail-jumps to directly."""
    return set(fn.calls) | {b.target for b in fn.blocks.values() if b.kind in ("tail", "tailcc")}


def thunk(prog: Program, fn) -> bool:
    """An import thunk: `jmp [slot]`."""
    insns = [ins for b in fn.blocks.values() for ins in b.insns]
    return len(insns) == 1 and insns[0].i.flow_control == ix.FlowControl.INDIRECT_BRANCH and \
        insns[0].i.op0_kind == ix.OpKind.MEMORY and prog.is_import_slot(insns[0].i.memory_displacement)


def taken(fn) -> list[int]:
    """The 32-bit immediates of `fn`'s instructions: the code addresses it
    takes among them."""
    return [i.i.immediate(k) & 0xFFFFFFFF for b in fn.blocks.values() for i in b.insns
            for k in range(i.i.op_count) if i.i.op_kind(k) == ix.OpKind.IMMEDIATE32]


def libraries(prog: Program, table: dict, release: str, entries: dict[str, int]) -> list[Library]:
    """The statically linked libraries of data/areas.toml in this release;
    `entries` are the entries of overrides.toml's functions, by name."""
    crt = tuple(table["crt"][release])
    out = []
    callers: dict[int, set[int]] = {}
    for va, fn in prog.functions.items():
        for t in edges(prog, fn):
            callers.setdefault(t, set()).add(va)
    for name, spec in table.get("libraries", {}).items():
        unreachable = set(spec.get("unreachable", {}).get(release, ()))
        # An entry the release lacks, as a function it inlined, has no
        # address in it.
        roots = [entries[n] for n in spec.get("entries", ()) if n in entries] + list(spec.get(release, ())) + \
            sorted(unreachable)
        missing = [r for r in roots if r not in prog.functions]
        if missing:
            raise RecompileError(f"{AREAS}: library {name} has entries {', '.join(f'{r:08x}' for r in missing)}, "
                                 f"which are not functions of the {release} release")
        lib, work = set(), list(roots)
        if code := spec.get("code", {}).get(release):
            # Its runs of code, entries and all: what nothing reaches among
            # them is the library's too.
            lib = {va for va in prog.functions if any(a <= va < b for a, b in code)}
            if outside := [r for r in roots if r not in lib]:
                raise RecompileError(f"{AREAS}: library {name} has entries {', '.join(f'{r:08x}' for r in outside)} "
                                     f"outside its code")
            work = []
        while work:
            va = work.pop()
            if va in lib or va not in prog.functions or crt[0] <= va < crt[1] or thunk(prog, prog.functions[va]):
                continue
            lib.add(va)
            fn = prog.functions[va]
            work += edges(prog, fn)
            # The callbacks it passes on.
            work += taken(fn)
        leaks = {va: outside for va in lib - set(roots) if (outside := callers.get(va, set()) - lib)}
        out.append(Library(name, spec["title"], spec.get("issue"), lib, roots, leaks, unreachable))
    return out


def dropped(prog: Program, table: dict, release: str, overrides: dict) -> Dropped:
    """What the recompiler leaves out of the dropped libraries in this
    release: each library whose entries overrides.toml all has with
    `dropped = true`, but for those nothing reaches, which trap. The other
    functions of it get nothing. An override with `dropped = true` must be
    an entry of a library that an issue drops, and code outside the library
    must reach only its entries."""
    if not overrides:
        return Dropped(set(), set())
    by_name = {ov.name: va for va, ov in overrides.items()}
    libs = libraries(prog, table, release, by_name)
    entry_of = {va: lib for lib in libs if lib.issue is not None for va in lib.entries}
    for va, ov in overrides.items():
        if ov.dropped and va not in entry_of:
            raise RecompileError(f"[{ov.name}] has dropped = true, but it is the entry of no library that "
                                 f"{AREAS} has an issue drop")
        if va in entry_of and va in entry_of[va].unreachable:
            raise RecompileError(f"[{ov.name}] is hand-written, but {AREAS} has library {entry_of[va].name}'s "
                                 f"{va:08x} as an entry nothing reaches")
    out = Dropped(set(), set())
    for lib in libs:
        if lib.issue is None or not all(va in lib.unreachable or va in overrides and overrides[va].dropped
                                        for va in lib.entries):
            continue
        if lib.leaks:
            va, outside = min(lib.leaks.items())
            raise RecompileError(f"library {lib.name} cannot be dropped: {min(outside):08x}, outside it, calls "
                                 f"its {va:08x}, which is not an entry")
        inner = lib.functions - set(lib.entries)
        for va, fn in prog.functions.items():
            if va not in lib.functions and (refs := inner.intersection(taken(fn))):
                raise RecompileError(f"library {lib.name} cannot be dropped: {va:08x}, outside it, takes the "
                                     f"address of its {min(refs):08x}, which is not an entry")
        out.gone |= inner - lib.unreachable
        out.traps |= lib.unreachable
    return out


def unhashed(table: dict, release: str) -> list[tuple[int, int]]:
    """What the dropped libraries' original code writes that the game never
    reads (`output`), as [address, size]: the state hash leaves it out, as a
    build with the library dropped never writes it."""
    out = []
    for name, spec in table.get("libraries", {}).items():
        for r in spec.get("output", {}).get(release, ()):
            if spec.get("issue") is None or not (isinstance(r, list) and len(r) == 2 and r[1] > 0):
                raise RecompileError(f"{AREAS}: library {name} has output {r!r}, not [address, size] of a "
                                     f"library that an issue drops")
            out.append((r[0], r[1]))
    return sorted(out)
