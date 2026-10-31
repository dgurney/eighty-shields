"""How far the readable source has got (docs/ARCHITECTURE.md, "Levels of
hand-written code"): Civ3Conquests.exe's functions and instruction bytes
by level and area, for each release, and the frontier.

    cd tools && .venv/bin/python -m recomp report ../game_steam/Conquests/Civ3Conquests.exe \\
        ../game_gog/Conquests/Civ3Conquests.exe [--frontier N] [--json out.json]

A function is hand-written at its level (civ3/overrides.toml) or
recompiled. Its area is that of the library whose entries reach it
(data/areas.toml); for a hand-written one, the folder of civ3/ that defines
it; otherwise the C runtime's within its run of code, its function's for an
exception-handling funclet, and the game's or the engine's for the rest,
which are interleaved and not told apart. The libraries that an issue drops
are listed apart and left out of the totals. Import thunks are not
functions here. A function's bytes are those of the instructions of its
CFG, so code that two functions share counts in both.

The game's code (the game's area and the game's or the engine's) is
also counted by subsystem (data/areas.toml, libraries.subsystems): a
function is in the subsystem whose seeds dominate it, the nearest of them
on every path to it from the program's roots, and the rest is in none.

The frontier is the recompiled functions whose direct callees are all
hand-written: those that call nothing among them, and those whose indirect
calls are marked, as their callees are not known.

The platform boundary is the exe's imports: for each, the recompiled
functions that call it (through its IAT slot, by a call, a tail jump, a
load of the slot into a register or a call of an import thunk) and the
files of civ3/ whose hand-written code for the release calls it through
its slot (civ3::imports::<name>, which civ3::call_import and
civ3::import_at take, or which the code reads to call), and apart the imports
that nothing calls in the hand-written build, which the HLE keeps only for
the build without overrides and for jgl.dll.

With --coverage, the call counts of a coverage build's sessions
(tools/tests/coverage.sh) say what the sessions run: the functions and bytes
reached by area and by session, the hand-written functions that no session
reaches, which of the frontier they run, and the calls of each import's
recompiled callers. A file counts for the release whose Civ3Conquests.exe
its build was made from.
"""

from __future__ import annotations

import argparse
import glob
import json
import os
import re
import sys
import textwrap
from dataclasses import dataclass

import iced_x86 as ix

from . import overrides, registers
from .cfg import FUNCINFO_MAGIC, Program, RecompileError
from .libraries import dropped, edges, libraries, load_areas, subsystems, thunk
from .pe import Image
from .variants import DATA, metadata_for

ROOT = os.path.normpath(os.path.join(os.path.dirname(__file__), "..", ".."))
# What later code reads of each hand-written function's frame and registers
# (python -m recomp audit --kept, docs/re/stack.md).
KEPT = os.path.join(DATA, "kept.json")
# The areas of the totals, in order. Hand-written code is in civ3/<folder>.
ORDER = ("C runtime", "engine", "game", "game or engine", "third party")
FOLDERS = {"crt": "C runtime", "engine": "engine", "game": "game", "net": "game", "ui": "game",
           "dcl": "third party", "libs": "third party"}
COLUMNS = (*overrides.LEVELS, "recompiled")
# The game's code that no subsystem's seeds dominate.
NONE = "none"
# The macros that define a hand-written function (civ3/include/civ3/override.h,
# and the adapter of a native one, civ3/include/civ3/native.h).
_DEFINITION = re.compile(r"^CIV3_(?:CDECL|CDECL64|CDECL_X87|STDCALL|STDCALL64|THISCALL|REGISTERS|ESP|ADAPTER)"
                         r"\((\w+)", re.M)
# An import that hand-written code calls through its IAT slot
# (civ3/include/civ3/override.h, civ3::call_import and civ3::import_at).
_IMPORT = re.compile(r"\bimports::(\w+)")
# How many of an import's recompiled callers the text names.
IMPORT_CALLERS = 12


def folders(src: str) -> dict[str, str]:
    """The area of each hand-written function, by the folder of civ3/ that
    defines it."""
    out = {}
    for path in sorted(glob.glob(os.path.join(src, "**", "*.cpp"), recursive=True)):
        folder = os.path.relpath(path, src).split(os.sep)[0]
        with open(path) as f:
            for name in _DEFINITION.findall(f.read()):
                if folder not in FOLDERS:
                    raise RecompileError(f"{path}: {name} is in civ3/{folder}, which has no area")
                out[name] = FOLDERS[folder]
    return out


def release_source(text: str, release: str) -> str:
    """The lines of a hand-written file that `release`'s build compiles: the
    other release's side of each `#ifdef CIV3_RELEASE_STEAM` left out. Other
    conditionals are kept whole, as neither release depends on them."""
    out, stack = [], []
    for line in text.splitlines():
        d = line.strip()
        if d.startswith("#if"):
            if d != "#ifdef CIV3_RELEASE_STEAM":
                stack.append("other")
            else:
                stack.append("take" if release == "steam" else "skip")
                continue
        if d.startswith("#else") and stack[-1] != "other":
            stack[-1] = "take" if stack[-1] == "skip" else "skip"
            continue
        if d.startswith("#endif") and stack.pop() != "other":
            continue
        if "skip" not in stack:
            out.append(line)
    return "\n".join(out)


def handwritten_imports(src: str, release: str) -> dict[str, list[str]]:
    """The imports that `release`'s hand-written code calls, by name, with the
    files of civ3/ that call them."""
    out: dict[str, set[str]] = {}
    for path in sorted(glob.glob(os.path.join(src, "**", "*.cpp"), recursive=True)):
        with open(path) as f:
            for name in _IMPORT.findall(release_source(f.read(), release)):
                out.setdefault(name, set()).add(os.path.relpath(path, src).replace(os.sep, "/"))
    return {name: sorted(files) for name, files in out.items()}


def import_slots(prog: Program, fn) -> set[int]:
    """The IAT slots that `fn` reads: calls and tail jumps through them, and
    loads of an import's address to call it through a register."""
    out = set()
    for b in fn.blocks.values():
        for ins in b.insns:
            i = ins.i
            for k in range(i.op_count):
                if i.op_kind(k) == ix.OpKind.MEMORY and i.memory_base == i.memory_index == ix.Register.NONE and \
                        prog.is_import_slot(i.memory_displacement):
                    out.add(i.memory_displacement)
    return out


def indirect(prog: Program, fn) -> bool:
    """Whether `fn` calls or jumps through a pointer, not counting its
    imports and switch tables."""
    for b in fn.blocks.values():
        if b.kind == "jmpi" and not b.switch and not (
                b.last.i.op0_kind == ix.OpKind.MEMORY and b.last.i.memory_base == ix.Register.NONE and
                prog.is_import_slot(b.last.i.memory_displacement)):
            return True
        for ins in b.insns:
            i = ins.i
            if i.flow_control == ix.FlowControl.INDIRECT_CALL and not (
                    i.op0_kind == ix.OpKind.MEMORY and i.memory_base == ix.Register.NONE and
                    i.memory_index == ix.Register.NONE and prog.is_import_slot(i.memory_displacement)):
                return True
    return False


def funclet_parents(prog: Program, start: int) -> dict[int, int]:
    """The function of each funclet at or after `start`: the handler stub
    that a function's C++ exception frame registers (its prologue pushes
    it), which is `mov eax, offset FuncInfo; jmp`, and the unwind actions
    and catch blocks of its FuncInfo."""
    out = {}
    img = prog.img

    def u32(va: int) -> int | None:
        return img.u32(va) if img.contains(va) and img.contains(va + 3) else None

    for va, fn in prog.functions.items():
        if va >= start:
            continue
        for a in (ins for b in fn.blocks.values() for ins in b.insns):
            if not (a.mn == "push" and a.i.op0_kind == ix.OpKind.IMMEDIATE32):
                continue
            stub = a.i.immediate(0) & 0xFFFFFFFF
            mov = prog.decode(stub) if stub >= start else None
            if mov is None or mov.mn != "mov" or mov.i.op1_kind != ix.OpKind.IMMEDIATE32:
                continue
            fi = mov.i.immediate(1) & 0xFFFFFFFF
            if u32(fi) not in FUNCINFO_MAGIC:
                continue
            out[stub] = va
            nstates, unwind, ntry, trymap = (u32(fi + k) or 0 for k in (4, 8, 12, 16))
            for k in range(nstates):
                if (action := u32(unwind + 8 * k + 4)) and action >= start:
                    out[action] = va
            for k in range(ntry):
                ncatch, handlers = u32(trymap + 20 * k + 12) or 0, u32(trymap + 20 * k + 16) or 0
                for j in range(ncatch):
                    if (h := u32(handlers + 16 * j + 12)) and h >= start:
                        out[h] = va
    return out


@dataclass
class Session:
    name: str
    # The modules' MD5s, and each function's calls by module and entry.
    md5: dict[str, str]
    calls: dict[str, dict[int, int]]


def read_coverage(path: str) -> Session:
    """A session's counts, as rc/coverage.h writes them."""
    md5, calls = {}, {}
    with open(path) as f:
        for line in f:
            if line.startswith("#"):
                continue
            kind, module, *rest = line.rstrip("\n").split("\t")
            if kind == "module":
                md5[module] = rest[0]
                calls.setdefault(module, {})
            elif kind == "function":
                calls.setdefault(module, {})[int(rest[0], 16)] = int(rest[1])
            else:
                raise ValueError(f"{path}: {kind} is not a line of a coverage log")
    return Session(os.path.splitext(os.path.basename(path))[0], md5, calls)


def release_report(path: str, toml: str, src: str, table: dict, read_later: dict,
                   sessions: list[Session] = ()) -> dict:
    img = Image.load(path)
    release, metadata = metadata_for(img)
    prog = Program(img, metadata)
    prog.discover()
    ovr = overrides.load(toml, release)
    by_name = {ov.name: va for va, ov in ovr.items()}
    hand = {va: ov for va, ov in ovr.items() if not ov.recompiled}
    where = folders(src)
    for ov in hand.values():
        if ov.name not in where:
            raise RecompileError(f"{toml}: [{ov.name}] is hand-written, but nothing in {src} defines it")
    crt = tuple(table["crt"][release])
    funclets = table["funclets"][release]
    libs = libraries(prog, table, release, by_name)
    lib_of = {va: lib for lib in libs for va in lib.functions}
    parents = funclet_parents(prog, funclets)

    def area(va: int) -> str:
        if va in lib_of:
            return lib_of[va].name
        if va in hand:
            return where[hand[va].name]
        if crt[0] <= va < crt[1]:
            return "C runtime"
        if va >= funclets and va in parents:
            return area(parents[va])
        return "game or engine"

    size = {va: sum(ins.len for b in fn.blocks.values() for ins in b.insns) for va, fn in prog.functions.items()}
    # The dropped libraries' functions but their hand-written entries are not recompiled.
    gone = dropped(prog, table, release, ovr)
    kept = {va for va, fn in prog.functions.items()
            if not thunk(prog, fn) and va not in gone.gone and va not in gone.traps}
    third_party = {name: "third party" for name in table.get("libraries", {})}
    totals: dict[str, dict[str, list[int]]] = {}
    apart: dict[str, dict[str, list[int]]] = {}
    for va in kept:
        a = area(va)
        lib = lib_of.get(va)
        into = apart if lib is not None and lib.issue is not None else totals
        key = lib.name if into is apart else third_party.get(a, a)
        col = hand[va].level if va in hand else "recompiled"
        cell = into.setdefault(key, {c: [0, 0] for c in COLUMNS})[col]
        cell[0] += 1
        cell[1] += size[va]
    game = {va for va in kept if area(va) in ("game", "game or engine")}
    subs, sub_of = subsystems(prog, table, release, by_name, set(prog.functions) - game)
    for va in game:
        # A funclet is its function's, as for the areas.
        if va >= funclets and va in parents:
            if (s := sub_of.get(parents[va])) is not None:
                sub_of[va] = s
            else:
                sub_of.pop(va, None)
    by_sub: dict[str, dict[str, list[int]]] = {s.name: {c: [0, 0] for c in COLUMNS} for s in subs}
    by_sub[NONE] = {c: [0, 0] for c in COLUMNS}
    for va in game:
        cell = by_sub[sub_of.get(va, NONE)][hand[va].level if va in hand else "recompiled"]
        cell[0] += 1
        cell[1] += size[va]
    frontier = []
    for va in sorted(kept - hand.keys() - {v for lib in libs if lib.issue is not None for v in lib.functions}):
        fn = prog.functions[va]
        callees = {t for t in edges(prog, fn) if t in kept}
        if callees <= hand.keys():
            frontier.append({"entry": va, "name": ovr[va].name if va in ovr else fn.name, "area": third_party.get(
                area(va), area(va)), "bytes": size[va], "callees": len(callees), "indirect": indirect(prog, fn),
                "subsystem": sub_of.get(va)})
    frontier.sort(key=lambda f: (-f["bytes"], f["entry"]))
    # The platform boundary: each import's recompiled callers, and the files
    # of hand-written code that call it.
    thunk_slot = {va: import_slots(prog, fn).pop() for va, fn in prog.functions.items() if thunk(prog, fn)}
    import_callers: dict[int, set[int]] = {slot: set() for slot in prog.iat}
    for va in kept - hand.keys():
        fn = prog.functions[va]
        for slot in import_slots(prog, fn) | {thunk_slot[t] for t in edges(prog, fn) if t in thunk_slot}:
            import_callers[slot].add(va)
    hand_imports = handwritten_imports(src, release)
    imports = [{"dll": imp.dll, "name": imp.name, "recompiled": sorted(import_callers[imp.iat]),
                "hand_written": hand_imports.get(imp.name, [])}
               for imp in sorted(prog.iat.values(), key=lambda imp: (imp.dll.lower(), imp.name))]
    # What holds a hand-written function at its level: its callers' reads of
    # the scratch registers it leaves (registers.py).
    regs = registers.analyze(prog, readers=False)
    held = []
    for va, ov in sorted(hand.items(), key=lambda kv: kv[1].name):
        lv = registers.levels(regs.ret[va] & registers.planes(registers.ECX_EDX))
        if not lv:
            continue
        h = {"entry": va, "name": ov.name, "level": ov.level, "returns": ov.returns, **lv}
        if "known" in lv:
            readers = regs.trace(va, registers.parse(lv["known"]))
            h["readers"] = [{"function": f, "at": ip, "how": how, "parts": registers.names(p)}
                            for (f, ip, how), p in sorted(readers.items())]
        held.append(h)
    # What holds a faithful function there: the bytes of its frame and the
    # register parts that later code reads, which it would keep at readable
    # too; one that keeps none has nothing to hold it.
    faithful = {"nothing": [], "kept": [], "unaudited": []}
    for va, ov in sorted(hand.items(), key=lambda kv: kv[1].name):
        if ov.level != "faithful":
            continue
        k = read_later[release].get(ov.name)
        if k is None:
            faithful["unaudited"].append(ov.name)
        elif k["frame"] or k["registers"]:
            faithful["kept"].append({"entry": va, "name": ov.name, "frame": k["frame"],
                                     "bytes": sum(n for _, n in k["frame"]), "registers": k["registers"]})
        else:
            faithful["nothing"].append(ov.name)
    exe = os.path.basename(img.path)
    sessions = [ss for ss in sessions if ss.md5.get(exe) == img.md5]
    coverage = None
    if sessions:
        reached = [{va for va, n in ss.calls[exe].items() if n and va in kept} for ss in sessions]
        everywhere = set().union(*reached)
        # The sessions' own counts are of the totals, as the areas' are.
        apart_functions = {va for lib in libs if lib.issue is not None for va in lib.functions}
        calls = {va: sum(ss.calls[exe].get(va, 0) for ss in sessions) for va in everywhere}
        by_area: dict[str, dict[str, list[int]]] = {}
        cov_sub: dict[str, dict[str, list[int]]] = {}
        for va in kept:
            a = area(va)
            lib = lib_of.get(va)
            key = lib.name if lib is not None and lib.issue is not None else third_party.get(a, a)
            cell = by_area.setdefault(key, {"all": [0, 0], "reached": [0, 0], "hand-written": [0, 0],
                                            "hand-written reached": [0, 0]})
            cells = [cell]
            if va in game:
                cells.append(cov_sub.setdefault(sub_of.get(va, NONE), {c: [0, 0] for c in cell}))
            for col, inside in (("all", True), ("reached", va in everywhere), ("hand-written", va in hand),
                                ("hand-written reached", va in hand and va in everywhere)):
                if inside:
                    for c in cells:
                        c[col][0] += 1
                        c[col][1] += size[va]
        unreached: dict[str, list[str]] = {}
        for va, ov in sorted(hand.items(), key=lambda kv: kv[1].name):
            if va not in everywhere:
                unreached.setdefault(where[ov.name], []).append(ov.name)
        per_session = []
        for k, (ss, mine) in enumerate(zip(sessions, reached)):
            mine = mine - apart_functions
            alone = mine - set().union(*(r for j, r in enumerate(reached) if j != k))
            per_session.append({"name": ss.name, "functions": len(mine), "bytes": sum(size[va] for va in mine),
                                "alone": len(alone), "alone_bytes": sum(size[va] for va in alone)})
        for f in frontier:
            f["calls"] = calls.get(f["entry"], 0)
        for imp in imports:
            imp["calls"] = sum(calls.get(va, 0) for va in imp["recompiled"])
        coverage = {"sessions": per_session,
                    "areas": {a: by_area[a] for a in ORDER if a in by_area},
                    "subsystems": {n: cov_sub[n] for n in by_sub if n in cov_sub},
                    "apart": {lib.title: by_area[lib.name] for lib in libs if lib.name in by_area},
                    "unreached": {a: unreached[a] for a in ORDER if a in unreached},
                    "calls": {f"{va:08x}": n for va, n in sorted(calls.items())}}
    return {
        "release": release,
        "areas": {a: totals[a] for a in ORDER if a in totals},
        "subsystems": [{"name": s.name, "title": s.title, "issue": s.issue, "columns": by_sub[s.name]} for s in subs]
        + [{"name": NONE, "title": "in no subsystem", "issue": None, "columns": by_sub[NONE]}],
        "apart": [{"name": lib.name, "title": lib.title, "issue": lib.issue,
                   "dropped": all(e in hand or e in lib.unreachable for e in lib.entries), "columns": apart.get(lib.name, {}),
                   "entries": lib.entries} for lib in libs if lib.issue is not None],
        "leaks": {lib.name: {va: sorted(c) for va, c in sorted(lib.leaks.items())} for lib in libs if lib.leaks},
        "frontier": frontier,
        "hand_written": len(hand),
        "registers": held,
        "faithful": faithful,
        "imports": imports,
        "coverage": coverage,
    }


def _cells(columns: dict[str, list[int]]) -> str:
    out = "".join(f"{columns[c][0]:>7,} {columns[c][1]:>9,}" for c in COLUMNS)
    hand_written = sum(columns[c][1] for c in overrides.LEVELS)
    everything = hand_written + columns["recompiled"][1]
    return out + f"{100 * hand_written / everything if everything else 0:>8.1f}%"


def text(r: dict, limit: int) -> str:
    out = [f"{r['release']}: functions and instruction bytes", f"{'':<16}" + "".join(
        f"{c:>17}" for c in COLUMNS) + "  hand-written"]
    total = {c: [0, 0] for c in COLUMNS}
    for a, columns in r["areas"].items():
        out.append(f"{a:<16}{_cells(columns)}")
        for c in COLUMNS:
            total[c] = [x + y for x, y in zip(total[c], columns[c])]
    out.append(f"{'total':<16}{_cells(total)}")
    out.append("the game's code (game, and game or engine) by subsystem:")
    for s in r["subsystems"]:
        issue = f" (#{s['issue']})" if s["issue"] else ""
        out.append(f"  {s['name']:<14}{_cells(s['columns'])}  {s['title']}{issue}")
    for lib in r["apart"]:
        state = "dropped" if lib["dropped"] else "to be dropped"
        out.append(f"{lib['title']} ({state}, #{lib['issue']}), not in the total:")
        out.append(f"{'':<16}{_cells(lib['columns'] or {c: [0, 0] for c in COLUMNS})}")
    for name, leaks in r["leaks"].items():
        # Code that calls into the library past its entries: an entry
        # data/areas.toml lacks, or library code that its entries do not
        # reach (through a table of functions); --json lists them.
        out.append(f"{name}: {len(leaks)} functions that are not entries are called from "
                   f"{len({c for callers in leaks.values() for c in callers})} outside it")
    fr = r["frontier"]
    out.append(f"frontier: {len(fr)} recompiled functions whose direct callees are all hand-written, "
               f"{sum(f['callees'] == 0 for f in fr)} of them calling none, "
               f"{sum(f['indirect'] for f in fr)} with indirect calls; the {min(limit, len(fr))} largest:")
    cov = r["coverage"]
    if cov:
        out[-1] = out[-1].removesuffix(":") + ", and the calls the sessions make of them:"
    for f in fr[:limit]:
        calls = f"{f['calls']:>12,} calls" if cov else ""
        out.append(f"  {f['entry']:08x} {f['bytes']:>6,} bytes  {f['area']:<15} {f['subsystem'] or '':<8}"
                   f"{f['callees']:>3} callees"
                   f"{'  indirect' if f['indirect'] else '':<10}{calls}  {f['name']}")
    regs = r["registers"]
    known = [h for h in regs if "known" in h]
    maybe = [h for h in regs if "known" not in h and "maybe" in h]
    out.append(f"scratch registers: of {r['hand_written']} hand-written functions, the callers of {len(known)} "
               f"read ecx or edx after they return, those of {len(maybe)} more may (through an indirect call), and "
               f"those of {len(regs) - len(known) - len(maybe)} more only push them; the known reads, by the "
               f"instructions that read them in the end:")
    for h in known:
        hows: dict[str, int] = {}
        for rd in h["readers"]:
            hows[rd["how"]] = hows.get(rd["how"], 0) + 1
        result = " (edx:eax result)" if h["returns"] == "edx:eax" and \
            registers.parse(h["known"]) & registers.parse(["edx"]) else ""
        pointers = hows.pop("indirect", 0)
        out.append(f"  {h['entry']:08x} {h['name']:<30} {' '.join(h['known'])}{result}: "
                   + ", ".join(f"{n} {how}" for how, n in sorted(hows.items()))
                   + (f", and {pointers} calls and functions reached through pointers may" if pointers else ""))
    f = r["faithful"]
    out.append(f"faithful: {len(f['nothing'])} functions keep nothing that later code reads (kept.json), "
               f"{len(f['unaudited'])} are not in it (the stack audit predates them; --json names both), and "
               f"{len(f['kept'])} keep frame bytes or parts of ecx and edx:")
    for h in f["kept"]:
        n = len(h["frame"])
        what = [f"{h['bytes']} byte{'s' * (h['bytes'] != 1)} in {n} range{'s' * (n != 1)}"] if n else []
        out.append(f"  {h['entry']:08x} {h['name']:<30} {', '.join(what + h['registers'])}")
    out += imports_text(r["imports"], cov is not None)
    if cov:
        out += coverage_text(cov, fr)
    return "\n".join(out)


def imports_text(imports: list[dict], coverage: bool) -> list[str]:
    called = [imp for imp in imports if imp["recompiled"] or imp["hand_written"]]
    out = [f"imports: {len(called)} of the exe's {len(imports)} are called in the hand-written build, "
           f"{sum(bool(imp['recompiled']) for imp in called)} by recompiled code and "
           f"{sum(bool(imp['hand_written']) for imp in called)} by hand-written code"
           + (", with the calls the sessions make of their recompiled callers" if coverage else "") + ":"]
    for imp in called:
        fns = imp["recompiled"]
        line = f"  {imp['dll'] + '!' + imp['name']:<40}{len(fns):>5} recompiled"
        if coverage:
            line += f"{imp['calls']:>13,} calls"
        if fns:
            more = len(fns) - IMPORT_CALLERS
            line += "  " + " ".join(f"{va:08x}" for va in fns[:IMPORT_CALLERS]) + \
                (f" and {more} more" if more > 0 else "")
        out.append(line)
        if imp["hand_written"]:
            out.append(f"{'':<48}hand-written: {', '.join(imp['hand_written'])}")
    unused = [f"{imp['dll']}!{imp['name']}" for imp in imports if not (imp["recompiled"] or imp["hand_written"])]
    out.append(f"imports that nothing calls in the hand-written build, which the HLE keeps for the build without "
               f"overrides and jgl.dll: {len(unused)}")
    return out + textwrap.wrap(" ".join(unused), 100, initial_indent="  ", subsequent_indent="  ")


def coverage_text(cov: dict, frontier: list[dict]) -> list[str]:
    names = ", ".join(ss["name"] for ss in cov["sessions"])
    out = [f"coverage of the sessions ({names}): functions and instruction bytes reached",
           f"{'':<16}{'reached':>17}{'all':>17}{'bytes':>9}{'reached hw':>17}{'hand-written':>17}"]
    total = {c: [0, 0] for c in ("all", "reached", "hand-written", "hand-written reached")}
    for cells in cov["areas"].values():
        for c in total:
            total[c] = [x + y for x, y in zip(total[c], cells[c])]

    def row(cells: dict[str, list[int]]) -> str:
        share = 100 * cells["reached"][1] / cells["all"][1] if cells["all"][1] else 0
        return "".join(f"{cells[c][0]:>7,} {cells[c][1]:>9,}" for c in ("reached", "all")) + f"{share:>8.1f}%" + \
            "".join(f"{cells[c][0]:>7,} {cells[c][1]:>9,}" for c in ("hand-written reached", "hand-written"))

    for a, cells in [*cov["areas"].items(), ("total", total)]:
        out.append(f"{a:<16}{row(cells)}")
    if cov["subsystems"]:
        out.append("the game's code by subsystem:")
    for name, cells in cov["subsystems"].items():
        out.append(f"  {name:<14}{row(cells)}")
    for title, cells in cov["apart"].items():
        out.append(f"{title}, not in the total:")
        out.append(f"{'':<16}{row(cells)}")
    for ss in cov["sessions"]:
        out.append(f"  {ss['name']}: {ss['functions']:,} functions, {ss['bytes']:,} bytes; "
                   f"{ss['alone']:,} functions, {ss['alone_bytes']:,} bytes that no other session reaches")
    run = [f for f in frontier if f["calls"]]
    out.append(f"frontier: the sessions run {len(run)} of its {len(frontier)} functions, "
               f"{sum(f['bytes'] for f in run):,} of its {sum(f['bytes'] for f in frontier):,} bytes")
    n = sum(len(v) for v in cov["unreached"].values())
    out.append(f"hand-written functions that no session reaches: {n}")
    for a, fns in cov["unreached"].items():
        line = f"  {a} ({len(fns)}):"
        for name in fns:
            if len(line) + len(name) + 1 > 100:
                out.append(line)
                line = "   "
            line += f" {name}"
        out.append(line)
    return out


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(prog="python -m recomp report", description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("exe", nargs="+", help="Civ3Conquests.exe of each release to report on")
    ap.add_argument("--overrides", default=os.path.join(ROOT, "civ3", "overrides.toml"))
    ap.add_argument("--src", default=os.path.join(ROOT, "civ3"), help="the hand-written code")
    ap.add_argument("--frontier", type=int, default=30, metavar="N", help="list the N largest of the frontier")
    ap.add_argument("--json", help="write the whole report here")
    ap.add_argument("--coverage", nargs="+", default=[], metavar="TSV",
                    help="the call counts of a coverage build's sessions (CIV3R_COVERAGE)")
    args = ap.parse_args(argv)
    table = load_areas()
    with open(KEPT) as f:
        kept = json.load(f)
    try:
        sessions = [read_coverage(p) for p in args.coverage]
        reports = [release_report(path, args.overrides, args.src, table, kept, sessions) for path in args.exe]
        md5s = {Image.load(path).md5 for path in args.exe}
        for path, ss in zip(args.coverage, sessions):
            if not md5s & set(ss.md5.values()):
                raise ValueError(f"{path} is from a build of none of the releases given")
    except (RecompileError, ValueError) as e:
        print(f"error: {e}", file=sys.stderr)
        return 1
    print("\n\n".join(text(r, args.frontier) for r in reports))
    if args.json:
        with open(args.json, "w") as f:
            json.dump(reports, f, indent=1)
    return 0
