"""The statically linked libraries of Civ3Conquests.exe (data/areas.toml):
the code their entries reach, or the runs of code areas.toml gives them,
which the progress report counts apart (report.py), and the libraries
that are dropped rather than rewritten, which the recompiler leaves out
(docs/ARCHITECTURE.md, "Dropped libraries").

The game's subsystems (data/areas.toml, `subsystems`) are what the report
counts the game's code by: the code that each one's seeds dominate in the
call graph (subsystems()), and apart the code that only theirs reaches
(shared()).

A library is dropped once each of its entries is either in overrides.toml
with `dropped = true` or one that areas.toml says nothing reaches
(`unreachable`), which keeps only a body that traps. Its other functions
are then unreachable, unless code outside it calls them past its entries
or takes their addresses, which dropped() refuses.
"""

from __future__ import annotations

import fnmatch
import os
import struct
import tomllib
from dataclasses import dataclass

import iced_x86 as ix

from .cfg import Program, RecompileError
from .metadata import DATA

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


def libraries(prog: Program, table: dict, entries: dict[str, int]) -> list[Library]:
    """The statically linked libraries of data/areas.toml; `entries` are
    the entries of overrides.toml's functions, by name."""
    crt = tuple(table["crt"])
    out = []
    callers: dict[int, set[int]] = {}
    for va, fn in prog.functions.items():
        for t in edges(prog, fn):
            callers.setdefault(t, set()).add(va)
    for name, spec in table.get("libraries", {}).items():
        unreachable = set(spec.get("unreachable", ()))
        roots = [entries[n] for n in spec.get("entries", ()) if n in entries] + list(spec.get("addresses", ())) + \
            sorted(unreachable)
        missing = [r for r in roots if r not in prog.functions]
        if missing:
            raise RecompileError(f"{AREAS}: library {name} has entries {', '.join(f'{r:08x}' for r in missing)}, "
                                 f"which are not functions")
        lib, work = set(), list(roots)
        if code := spec.get("code"):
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


@dataclass
class Subsystem:
    name: str
    title: str
    issue: int | None
    seeds: set[int]


def stored(prog: Program) -> set[int]:
    """The functions whose addresses the data sections hold: vtables'
    slots, tables of callbacks and handlers."""
    img, out = prog.img, set()
    for s in img.data_sections():
        data = img.read(s.va, min(s.vsize, s.raw_size))
        out.update(v for (v,) in struct.iter_unpack("<I", data[:len(data) & ~3]) if v in prog.functions)
    return out


def dominators(succ: dict[int, set[int]], root: int) -> dict[int, int]:
    """The immediate dominator of each node that `root` reaches (Cooper,
    Harvey and Kennedy, "A Simple, Fast Dominance Algorithm")."""
    order, seen, stack = [], {root}, [(root, iter(sorted(succ.get(root, ()))))]
    while stack:
        node, it = stack[-1]
        for m in it:
            if m not in seen:
                seen.add(m)
                stack.append((m, iter(sorted(succ.get(m, ())))))
                break
        else:
            stack.pop()
            order.append(node)
    rpo = order[::-1]
    index = {n: k for k, n in enumerate(rpo)}
    preds: dict[int, list[int]] = {n: [] for n in rpo}
    for n in rpo:
        for m in succ.get(n, ()):
            preds[m].append(n)
    idom = {root: root}

    def meet(a: int, b: int) -> int:
        while a != b:
            while index[a] > index[b]:
                a = idom[a]
            while index[b] > index[a]:
                b = idom[b]
        return a

    changed = True
    while changed:
        changed = False
        for n in rpo[1:]:
            done = [p for p in preds[n] if p in idom]
            new = done[0]
            for p in done[1:]:
                new = meet(p, new)
            if idom.get(n) != new:
                idom[n] = new
                changed = True
    return idom


ROOT = -1


def graph(prog: Program, strays: set[int]) -> dict[int, set[int]]:
    """The call graph that subsystems() and shared() walk: each function's
    calls, tail jumps and the code addresses it takes, and a root (ROOT)
    that reaches the program's entry point, the functions whose addresses
    data holds and those nothing calls. `strays` (overrides.toml) are no
    functions in it."""
    succ: dict[int, set[int]] = {ROOT: {prog.img.entry} | stored(prog)}
    called: set[int] = set()
    for va, fn in prog.functions.items():
        if va in strays:
            continue
        succ[va] = {t for t in edges(prog, fn) | set(taken(fn)) if t in prog.functions and t != va} - strays
        called |= succ[va]
    succ[ROOT] |= {va for va in prog.functions if va not in called}
    succ[ROOT] &= set(prog.functions) - strays
    return succ


def subsystems(prog: Program, table: dict, entries: dict[str, int], outside: set[int],
               strays: set[int] = frozenset()) -> tuple[list[Subsystem], dict[int, str]]:
    """The game's subsystems of data/areas.toml, and the
    subsystem of each function that one's seeds dominate: every path to it
    from the program's roots (its entry point, the functions whose
    addresses data holds, those nothing calls) goes through a seed of it,
    by calls, tail jumps and the code addresses code takes. The nearest
    seed on those paths decides, so a subsystem's seeds that another's
    code calls stay its own. `outside` (the C runtime, the libraries) is
    no subsystem's. `entries` are overrides.toml's functions by name."""
    specs = table.get("subsystems", {})
    seeds: dict[int, set[str]] = {}
    named: dict[int, set[str]] = {}
    out = []
    for name, spec in specs.items():
        mine: set[int] = set()
        for pattern in spec.get("entries", ()):
            found = [va for n, va in entries.items() if fnmatch.fnmatchcase(n, pattern)]
            if not found:
                raise RecompileError(f"{AREAS}: subsystem {name}'s entry {pattern} is no function of "
                                     f"overrides.toml")
            mine.update(found)
            if not any(ch in pattern for ch in "*?["):
                named.setdefault(found[0], set()).add(name)
        for va in spec.get("addresses", ()):
            if va not in prog.functions:
                raise RecompileError(f"{AREAS}: subsystem {name} has {va:08x}, which is not a function")
            mine.add(va)
        for vt, slots in spec.get("vtables", ()):
            for k in range(slots):
                va = prog.img.u32(vt + 4 * k)
                if va not in prog.functions:
                    raise RecompileError(f"{AREAS}: subsystem {name}'s vtable {vt:08x} has {va:08x} in slot "
                                         f"{4 * k:#x}, which is not a function")
                mine.add(va)
        for va in mine - outside:
            seeds.setdefault(va, set()).add(name)
        out.append(Subsystem(name, spec["title"], spec.get("issue"), set()))
    # A function that one subsystem's entries name, rather than match by a
    # pattern, is that one's whatever else lists it, as `city_*` would
    # otherwise take the cities' founding and capture from theirs. A
    # function that several subsystems list otherwise, such as DataIO's
    # slots in every object's vtable, or that two name, is none of theirs.
    for va, names in named.items():
        if va in seeds:
            seeds[va] = names
    seed_of = {va: next(iter(names)) for va, names in seeds.items() if len(names) == 1}
    for s in out:
        s.seeds = {va for va, n in seed_of.items() if n == s.name}
    root = ROOT
    idom = dominators(graph(prog, strays), root)
    owner: dict[int, str | None] = {root: None}

    def of(va: int) -> str | None:
        path = []
        while va not in owner:
            if va in seed_of:
                owner[va] = seed_of[va]
                break
            path.append(va)
            va = idom[va]
        for p in path:
            owner[p] = owner[va]
        return owner[va]

    found = {va: n for va in idom if va != root and va not in outside and (n := of(va)) is not None}
    return out, found


def shared(prog: Program, found: dict[int, str], strays: set[int]) -> set[int]:
    """The functions that only the subsystems' code reaches, of those that
    no subsystem's seeds dominate (`found`, from subsystems()): every path
    to them from the program's roots goes through a subsystem's code, if
    through no one subsystem's seeds."""
    succ = graph(prog, strays)
    seen, work = {ROOT}, [ROOT]
    while work:
        for t in succ.get(work.pop(), ()):
            if t not in seen and t not in found:
                seen.add(t)
                work.append(t)
    return set(prog.functions) - strays - seen - found.keys()


def dropped(prog: Program, table: dict, overrides: dict) -> Dropped:
    """What the recompiler leaves out of the dropped libraries: each library whose entries overrides.toml all has with
    `dropped = true`, but for those nothing reaches, which trap. The other
    functions of it get nothing. An override with `dropped = true` must be
    an entry of a library that an issue drops, and code outside the library
    must reach only its entries."""
    if not overrides:
        return Dropped(set(), set())
    by_name = {ov.name: va for va, ov in overrides.items()}
    libs = libraries(prog, table, by_name)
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


def unhashed(table: dict) -> list[tuple[int, int]]:
    """What the dropped libraries' original code writes that the game never
    reads (`output`), as [address, size]: the state hash leaves it out, as a
    build with the library dropped never writes it."""
    out = []
    for name, spec in table.get("libraries", {}).items():
        for r in spec.get("output", ()):
            if spec.get("issue") is None or not (isinstance(r, list) and len(r) == 2 and r[1] > 0):
                raise RecompileError(f"{AREAS}: library {name} has output {r!r}, not [address, size] of a "
                                     f"library that an issue drops")
            out.append((r[0], r[1]))
    return sorted(out)
