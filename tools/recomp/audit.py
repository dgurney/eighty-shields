"""The stack audit's report (docs/re/stack.md): what the audit build's runs
(tools/tests/stack-audit.sh) logged, by reading instruction, beside the
static candidates of frame.py.

    cd tools && .venv/bin/python -m recomp audit --release ../game_steam/Conquests/Civ3Conquests.exe <logs> \\
        [--release <exe> <logs>]... [--markdown out.md] [--json out.json]

<logs> is a directory of the runs' <session>.tsv files (rc/audit.h). For
each release it lists:

- the reads of dead stack, by reading instruction: the offset from its
  function's entry esp, the instructions that wrote the bytes last and those
  at which they died (by function), and how often each session read them.
  A stale slot (a push of a register a returned function left) that a callee
  reads as its argument is a register read, not a frame's: it is counted
  apart;
- the reads of ecx and edx that another function left (`left`, or kept
  through a call that did not write them, `through`), with the parts read;
  eax, mostly results, is only counted;
- the static candidates, by function, with those the runs confirmed marked;
- the instructions that, in the end, read ecx and edx that a function leaves
  its callers, as registers.py finds them.

Each read has a class (docs/re/stack.md, "Classes"): what the
poison experiment (tools/tests/stack-poison.sh) found, which data/reads.toml
records by instruction, or else what the instruction does with the value.
"""

from __future__ import annotations

import argparse
import bisect
import glob
import json
import os
import re
import sys
import tomllib
from collections import defaultdict
from dataclasses import dataclass, field

import iced_x86 as ix

from . import frame, overrides, registers
from .cfg import Program, RecompileError
from .pe import Image
from .stack import StackDepths
from .variants import DATA, metadata_for

ROOT = os.path.normpath(os.path.join(os.path.dirname(__file__), "..", ".."))
NEVER, HOST, SOURCE_REGISTER = 0x1FFFFFFF, 1 << 29, 30  # rc/audit.h
# The registers whose pushes the audit follows, by its numbers.
PUSHED = (registers.R.EAX, registers.R.ECX, registers.R.EDX)
ECX_EDX = registers.ECX_EDX
LOW = registers.MASK[registers.R.CL] | registers.MASK[registers.R.DL]
# The classes of register reads that the function that leaves the register
# has to keep leaving it for: the others' values are not used (cpuid's,
# independent, unreachable, reserved) or, in merges, do not change the game.
# A pushed value is kept where a run reads its slot (load_logs' stale).
KEEP = ("result", "convention", "result or convention", "game")
READS = os.path.join(DATA, "reads.toml")
# push -1; push scopetable; push handler; mov eax, fs:[0]: the handler of an
# _except_handler3 frame (cfg.py).
_INFO = ix.InstructionInfoFactory()
_SEH3 = re.compile(rb"\x6a\xff\x68.{4}\x68(.{4})\x64\xa1\x00\x00\x00\x00", re.S)


@dataclass
class Read:
    """The runs' reads of dead stack at one instruction."""
    function: int
    ip: int
    kinds: set[str] = field(default_factory=set)
    offsets: set[int] = field(default_factory=set)
    sizes: set[int] = field(default_factory=set)
    # Instructions, or NEVER, or 0 for host code; for a stale slot, the
    # writer of the register pushed.
    writers: set[int] = field(default_factory=set)
    deaths: set[int] = field(default_factory=set)
    # (kind, writer, offset from the writing frame's entry esp, length) of the runs
    places: set[tuple[str, int, int, int]] = field(default_factory=set)
    counts: dict[str, int] = field(default_factory=lambda: defaultdict(int))  # by session


@dataclass
class RegRead:
    """The runs' reads of ecx or edx that another function left, at one
    instruction."""
    function: int
    ip: int
    push: bool
    kind: str  # left, merge or through
    parts: int = 0
    writers: set[int] = field(default_factory=set)  # writing instructions, or calls (through, host)
    counts: dict[str, int] = field(default_factory=lambda: defaultdict(int))


class Names:
    """Function names and the function of an instruction, for a release's
    exe and jgl.dll: overrides.toml's names, then the metadata's."""

    def __init__(self, progs: list[Program], release: str):
        self.progs = progs
        self.names = {va: ov.name for va, ov in overrides.load(os.path.join(ROOT, "civ3", "overrides.toml"),
                                                                release).items()}
        self.functions = {va: fn for prog in progs for va, fn in prog.functions.items()}
        self.entries = sorted(self.functions)
        self.owners: dict[int, set[int]] = defaultdict(set)
        for va, fn in self.functions.items():
            for b in fn.blocks.values():
                for ins in b.insns:
                    self.owners[ins.ip].add(va)

    def prog(self, ip: int) -> Program:
        return next(p for p in self.progs if p.img.contains(ip))

    def name(self, va: int) -> str:
        name = self.names.get(va) or self.functions[va].name
        return name if self.progs[0].img.contains(va) else f"jgl!{name}"

    def function_of(self, ip: int) -> int | None:
        """The function an instruction is in: of those whose code has it,
        the nearest entry at or before it."""
        owners = self.owners.get(ip)
        if not owners:
            k = bisect.bisect_right(self.entries, ip)
            return self.entries[k - 1] if k else None
        before = [f for f in owners if f <= ip]
        return max(before) if before else min(owners)

    def where(self, ip: int) -> str:
        """An instruction as `function+offset`."""
        if ip == NEVER:
            return "never written"
        if ip == 0:
            return "host code"
        f = self.function_of(ip)
        return f"{self.name(f)}+{ip - f:x}" if f is not None else f"{ip:08x}"

    def call_target(self, ip: int) -> str:
        """What the call at `ip` calls."""
        prog = self.prog(ip)
        ins = prog.decode(ip)
        if ins is not None and ins.i.op0_kind == registers.OK.NEAR_BRANCH32:
            return self.name(ins.i.near_branch_target)
        if ins is not None and ins.i.op0_kind == registers.OK.MEMORY:
            imp = prog.iat.get(ins.i.memory_displacement & 0xFFFFFFFF)
            if imp is not None and ins.i.memory_base == registers.R.NONE:
                return imp.name
        return "a pointer"


def seh_handlers(prog: Program) -> set[int]:
    """The handlers that functions' exception frames register, which run
    only when a guest exception is dispatched, never (docs/ARCHITECTURE.md,
    "Calls")."""
    out = set()
    for s in prog.img.code_sections():
        for m in _SEH3.finditer(prog.img.read(s.va, s.vsize)):
            out.add(int.from_bytes(m.group(1), "little"))
    return out & prog.functions.keys()


def overwritten(prog: Program, ip: int) -> bool:
    """Whether the slot that the push at `ip` makes is written whole before
    anything reads it, in the straight-line code after it: a local that the
    push only reserves (`push ecx` before `fstp dword ptr [esp]`)."""
    ins = prog.decode(ip)
    off = 0  # the slot's offset from esp
    for _ in range(12):
        ins = prog.decode(ins.next)
        if ins is None or ins.i.flow_control != registers.F.NEXT:
            return False
        i = ins.i
        for m in _INFO.info(i).used_memory():
            if m.base != registers.R.ESP or m.index != registers.R.NONE:
                continue
            disp = m.displacement & 0xFFFFFFFF
            disp = disp - (1 << 32) if disp >> 31 else disp
            size = ix.MemorySizeExt.size(m.memory_size)
            if disp + size <= off or disp >= off + 4:
                continue
            if m.access == ix.OpAccess.WRITE and disp <= off and disp + size >= off + 4:
                return True
            return False
        if ins.mn == "push":
            off += 4
        elif ins.mn == "pop":
            off -= 4
            if off < 0:
                return False
        elif any(u.register == registers.R.ESP and u.access in (ix.OpAccess.WRITE, ix.OpAccess.READ_WRITE)
                 for u in _INFO.info(i).used_registers()):
            return False
    return False


def static_register_reads(prog: Program, names: "Names", game: set[int], noreturn: set[int],
                          restore: set[int]) -> list[dict]:
    """The instructions that read, in the end, ecx and edx that a function
    leaves its callers (registers.py, known reads), with their classes."""
    res = registers.analyze(prog, readers=False)
    readers: dict[tuple[int, int, str], list] = {}
    for va in prog.functions:
        known = res.ret[va] & ECX_EDX & registers.ALL
        if not known:
            continue
        for (fn, ip, how), parts in res.trace(va, known, noreturn).items():
            if how != "indirect":
                r = readers.setdefault((fn, ip, how), [0, set()])
                r[0] |= parts
                r[1].add(va)
    handlers = seh_handlers(prog)
    out = []
    for (fn, ip, how), (parts, producers) in sorted(readers.items()):
        kept = {f for f in producers if registers.live(res.analysis.summary[f][1]) & parts == parts or f in restore}
        if ip in game:
            cls = "game"
        elif how == "merge":
            cls = "merge"
        elif how == "push":
            cls = "reserved" if overwritten(prog, ip) else "pushed"
        elif prog.decode(ip).mn == "cpuid":
            cls = "cpuid"
        elif res.analysis.minus_one(prog.decode(ip)):
            cls = "independent"
        elif fn in handlers:
            cls = "unreachable"
        else:
            cls = "convention" if kept == producers else "result" if not kept else "result or convention"
        out.append({"function": fn, "at": names.where(ip), "ip": ip, "how": how, "parts": registers.names(parts),
                    "producers": sorted(producers), "left_by": sorted(names.name(f) for f in producers),
                    "class": cls})
    return out


def register_class(r: RegRead, game: set[int], restored: bool, reserves: bool) -> str:
    """A run's read of ecx or edx that another function left; `restored`
    where that function restores what its caller had there, `reserves` for
    a push that only reserves a slot (overwritten())."""
    if r.ip in game:
        return "game"
    if r.kind == "merge":
        return "merge"
    if r.push:
        return "reserved" if reserves else "pushed"
    if r.kind == "through" or restored:
        return "convention"
    return "result"


def frame_keeps(places, function_of, ends: dict[int, int]) -> dict[int, list[list[int]]]:
    """The bytes of the frames of each function of `ends` that the runs read
    after it returned, as [offset from its entry esp, length], merged:
    `places` are the reads' (kind, writer, offset, length), `ends` where each
    function's arguments end, from its entry esp. A read of a
    slot while it is stale is the pusher's own; bytes above its arguments
    (which it may reuse as locals) are its callers', which it writes through
    pointers as results."""
    found: dict[int, set[int]] = defaultdict(set)
    for kind, w, place, run in places:
        f = function_of(w) if kind == "dead" and w and w != NEVER and not w & HOST else None
        if f in ends:
            found[f] |= {o for o in range(place, place + run) if o < ends[f]}
    out = {}
    for f, offs in found.items():
        ranges: list[list[int]] = []
        for o in sorted(offs):
            if ranges and ranges[-1][0] + ranges[-1][1] == o:
                ranges[-1][1] += 1
            else:
                ranges.append([o, 1])
        if ranges:
            out[f] = ranges
    return out


def load_logs(paths: list[str]) -> tuple[dict, dict, dict, set[int]]:
    """The runs' logs: reads of dead stack, register reads, per session the
    stale arguments and eax reads they only count, and the instructions that
    wrote a register whose push a run read (as an argument or a local, while
    it was stale or after it died), with the register's number (eax, ecx,
    edx), the function that read the slot and whether it was one of its
    arguments (else a local of its)."""
    reads: dict[tuple[int, int], Read] = {}
    stale: set[tuple[int, int, int, bool]] = set()
    regs: dict[tuple, RegRead] = {}
    counted: dict[str, dict[str, int]] = defaultdict(lambda: defaultdict(int))
    for path in paths:
        session = os.path.splitext(os.path.basename(path))[0]
        with open(path) as f:
            for line in f:
                if line.startswith("#"):
                    continue
                t = line.rstrip("\n").split("\t")
                if t[0] == "stack":
                    kind, fn, ip, off, run, size, writer, death, place, source, n = t[1], int(t[2], 16), \
                        int(t[3], 16), int(t[4]), int(t[5]), int(t[6]), int(t[7], 16), int(t[8], 16), int(t[9]), \
                        int(t[10], 16), int(t[11])
                    pushed = source >> SOURCE_REGISTER
                    source &= (1 << SOURCE_REGISTER) - 1
                    if pushed:
                        stale.add((source, pushed - 1, fn, off >= 0))
                    if kind == "stale" and off >= 0:
                        counted[session]["stale arguments"] += n
                        continue
                    r = reads.setdefault((fn, ip), Read(fn, ip))
                    r.kinds.add(kind)
                    r.offsets.add(off)
                    r.sizes.add(size)
                    r.writers.add(source if kind == "stale" else writer)
                    r.deaths.add(death)
                    r.places.add((kind, writer, place, run))
                    r.counts[session] += n
                elif t[0] == "register":
                    kind, fn, ip, parts, push, writer, n = t[1], int(t[2], 16), int(t[3], 16), int(t[4], 16), \
                        t[5] == "1", int(t[6], 16), int(t[7])
                    if not parts & ECX_EDX:
                        counted[session]["eax reads"] += n
                        continue
                    r = regs.setdefault((fn, ip, push, kind), RegRead(fn, ip, push, kind))
                    r.parts |= parts & ECX_EDX
                    r.writers.add(writer)
                    r.counts[session] += n
    return reads, regs, counted, stale


def release_report(exe: str, logs: str) -> dict:
    """The report of one release, whose jgl.dll is next to its exe."""
    progs = []
    for path in (exe, os.path.join(os.path.dirname(exe), "jgl.dll")):
        img = Image.load(path)
        rel, metadata = metadata_for(img)
        prog = Program(img, metadata)
        prog.discover()
        progs.append((rel, prog))
    release, prog = progs[0]
    img = prog.img
    names = Names([p for _, p in progs], release)
    paths = sorted(glob.glob(os.path.join(logs, "*.tsv")))
    if not paths:
        raise RecompileError(f"{logs} has no logs (<session>.tsv)")
    reads, regs, counted, stale = load_logs(paths)
    sessions = [os.path.splitext(os.path.basename(p))[0] for p in paths]
    cands, unfollowed = frame.all_candidates(prog)
    confirmed = {(c.function, c.ip) for c in cands} & reads.keys()
    with open(READS, "rb") as f:
        all_known = tomllib.load(f)
    if release not in all_known:
        raise RecompileError(f"{READS} has no [{release}]")
    known = all_known[release]
    save, game = set(known.get("save", ())), set(known.get("game", ()))
    ovr = overrides.load(os.path.join(ROOT, "civ3", "overrides.toml"), release)
    noreturn = {va for va, ov in ovr.items() if ov.noreturn}
    by_name = {ov.name: va for va, ov in ovr.items()}
    unknown = set(known.get("restore", ())) - by_name.keys()
    if unknown:
        raise RecompileError(f"{READS}: [{release}] restore names {', '.join(sorted(unknown))}, which "
                             "civ3/overrides.toml does not have")
    restore = {by_name[n] for n in known.get("restore", ())}

    hand = {va for va, ov in ovr.items() if not ov.recompiled}
    # Where each one's arguments end: those its ret pops, or those it
    # addresses, which a cdecl function's caller pops.
    ends = {}
    depths = StackDepths(prog)
    for va in sorted(hand & prog.functions.keys()):
        addressed = frame.arguments_end(prog, prog.functions[va], depths)
        if addressed is None:
            print(f"audit: {release}: {ovr[va].name}'s depths cannot be followed: its frame's bytes are only "
                  "those up to the end of the arguments its ret pops", file=sys.stderr)
        ends[va] = max(4 + overrides.popped(prog.functions[va], noreturn), addressed or 4)

    # Only the reads that matter to the game: a don't-care read changes
    # neither its course nor a save, so what it reads need not be kept.
    def kept_places() -> list[tuple[str, int, int, int]]:
        return [p for r in reads.values() if stack_class(r) != "don't-care" for p in r.places]

    def keeps() -> dict[str, list[list[int]]]:
        found = frame_keeps(kept_places(), names.function_of, ends)
        return {ovr[f].name: ranges for f, ranges in sorted(found.items())}

    def recompiled_keeps() -> dict[str, list[list[int]]]:
        """The same of the exe's recompiled functions, by entry: the tester
        compares those bytes of a recompiled callee's frame, not all of it
        (tools/recomp/tests/README.md). Only those whose frames the runs
        read are listed."""
        places = kept_places()
        writers = {names.function_of(w) for kind, w, _, _ in places
                   if kind == "dead" and w and w != NEVER and not w & HOST}
        others = {}
        for va in sorted(f for f in writers if f is not None and f not in hand and img.contains(f)):
            addressed = frame.arguments_end(prog, prog.functions[va], depths)
            others[va] = max(4 + overrides.popped(prog.functions[va], noreturn), addressed or 4)
        return {f"{f:08x}": ranges for f, ranges in sorted(frame_keeps(places, names.function_of, others).items())}

    def replaced(reader: int | None, producer: int | None) -> bool:
        """Whether a read is one that hand-written code took the place of:
        a native function's read after its own call of the producer. The
        audit builds run the original, so their runs and the static
        analysis see that read; a native caller calls the producer with
        civ3::direct or civ3::call, takes its result as C++ and reads
        nothing else of ecx and edx after the call (docs/ARCHITECTURE.md,
        "Native functions"). A read of what a native function's own caller
        left, on its entry, is still kept, and so is any read in code of
        a lower level, which may read c.ecx or c.edx after a call (the C
        runtime's 64-bit results)."""
        return (reader in hand and ovr[reader].level == "native" and reader in prog.functions
                and producer in prog.functions[reader].calls)


    def register_keeps() -> dict[str, list[str]]:
        """The parts of ecx and edx that each hand-written function leaves
        and its callers read (KEEP), statically or in the runs, but for the
        reads that hand-written callers no longer make (replaced)."""
        found: dict[str, int] = defaultdict(int)
        # Who can push what a function leaves: its direct callers, unless a
        # tail jump or a pointer (an indirect call) reaches it too, which
        # this does not follow.
        callers: dict[int, set[int]] = defaultdict(set)
        tailed: set[int] = set()
        for g, fn in prog.functions.items():
            for t in fn.calls:
                callers[t].add(g)
            for b in fn.blocks.values():
                if b.kind in ("tail", "tailcc") and b.target is not None:
                    tailed.add(b.target)

        def only_native_callers(f: int) -> bool:
            return (f in prog.functions and f not in tailed and f not in prog.code_pointers and bool(callers[f])
                    and all(g in hand and ovr[g].level == "native" for g in callers[f]))
        for x in static_regs:
            if x["class"] in KEEP:
                for f in x["producers"]:
                    if f in hand and not replaced(x["function"], f):
                        found[ovr[f].name] |= registers.parse(x["parts"])
        for w, reg, reader, argument in stale:
            f = names.function_of(w) if w != NEVER and not w & HOST else None
            # Slots that hand-written code fills with values of its own: an
            # argument of a function that only native callers call (a bool
            # pushed as such, not `sete cl; push ecx` with what another
            # callee left above it), or a native function's local, which is
            # a C++ local.
            if only_native_callers(reader) if argument else (reader in hand and ovr[reader].level == "native"):
                continue
            if f in hand:
                written = 0
                for u in _INFO.info(prog.decode(w).i).used_registers():
                    if u.access in (ix.OpAccess.WRITE, ix.OpAccess.READ_WRITE):
                        written |= registers.MASK.get(u.register, 0)
                written &= registers.MASK[PUSHED[reg]] & ECX_EDX
                if written:
                    found[ovr[f].name] |= written
        for r in regs.values():
            if register_class(r, game, restored(r), r.push and overwritten(names.prog(r.ip), r.ip)) in KEEP:
                for w in r.writers:
                    f = names.function_of(w) if r.kind != "through" and not w & HOST else None
                    if r.kind == "through":
                        call = names.prog(w).decode(w).i
                        f = call.near_branch_target if call.op0_kind == registers.OK.NEAR_BRANCH32 else None
                    if f in hand and not replaced(r.function, f):
                        found[ovr[f].name] |= r.parts
        return {n: registers.names(p) for n, p in sorted(found.items())}

    def restored(r: RegRead) -> bool:
        return r.kind == "left" and all(not w & HOST and names.function_of(w) in restore for w in r.writers)

    def stack_class(r: Read) -> str:
        if r.ip in save:
            return "save"
        return "stale" if r.kinds == {"stale"} else "don't-care"

    def call(w: int) -> str:
        """A call's address, which a register part an import (host) left or
        that lived through a call names."""
        return f"{'host code, ' if w & HOST else ''}the call of {names.call_target(w & ~HOST)} at " \
               f"{names.where(w & ~HOST)}"

    def writer(w: int) -> str:
        # A stale slot's writer is that of the register pushed.
        return call(w) if w & HOST else names.where(w)

    def reg_writer(r: RegRead, w: int) -> str:
        return call(w) if r.kind == "through" or w & HOST else names.where(w)

    static_regs = static_register_reads(prog, names, game, noreturn, restore)
    return {
        "release": release,
        "md5": img.md5,
        "sessions": sessions,
        "counted": {s: dict(c) for s, c in counted.items()},
        "stack": [{
            "function": r.function, "name": names.name(r.function), "ip": r.ip, "at": names.where(r.ip),
            "kinds": sorted(r.kinds), "offsets": sorted(r.offsets), "sizes": sorted(r.sizes),
            "written": sorted({writer(w) for w in r.writers}), "died": sorted({names.where(d) for d in r.deaths}),
            "static": (r.function, r.ip) in confirmed, "class": stack_class(r), "counts": dict(r.counts)}
            for (_, _), r in sorted(reads.items())],
        "registers": [{
            "function": r.function, "name": names.name(r.function), "ip": r.ip, "at": names.where(r.ip),
            "push": r.push, "kind": r.kind, "parts": registers.names(r.parts),
            "left": sorted({reg_writer(r, w) for w in r.writers}),
            "class": register_class(r, game, restored(r), r.push and overwritten(names.prog(r.ip), r.ip)),
            "counts": dict(r.counts)}
            for _, r in sorted(regs.items())],
        "static_registers": static_regs,
        "keeps": keeps(),
        "recompiled_keeps": recompiled_keeps(),
        "register_keeps": register_keeps(),
        "hand_written": sorted(ovr[va].name for va in ends),
        "static": [{"function": c.function, "name": names.name(c.function), "ip": c.ip, "offset": c.offset,
                    "size": c.size, "escapes": c.escapes, "confirmed": (c.function, c.ip) in confirmed}
                   for c in cands],
        "unfollowed": unfollowed,
        "exe_readers": sum(1 for f, _ in reads if img.contains(f)),
    }


def _offsets(offs: list[int]) -> str:
    return ", ".join(f"{o:+d}" for o in offs[:4]) + (", ..." if len(offs) > 4 else "")


def _total(counts: dict[str, int]) -> int:
    return sum(counts.values())


def _classes(rows: list[dict]) -> str:
    counts: dict[str, int] = defaultdict(int)
    for row in rows:
        counts[row["class"]] += 1
    return ", ".join(f"{n} {c}" for c, n in sorted(counts.items(), key=lambda kv: (-kv[1], kv[0])))


def markdown(reports: list[dict]) -> str:
    out = ["<!-- Generated by `python -m recomp audit` (tools/recomp/audit.py) from the stack audit's runs",
           "     (tools/tests/stack-audit.sh); docs/re/stack.md explains it. Do not edit. -->", "",
           "# Stack audit: the reading sites", ""]
    for r in reports:
        stack, regs, static = r["stack"], r["registers"], r["static"]
        title = r["release"].capitalize() if r["release"] != "gog" else "GOG"
        out += [f"## {title}", "",
                f"Sessions: {', '.join(r['sessions'])}. {len(stack)} instructions in "
                f"{len({s['function'] for s in stack})} functions read dead stack, "
                f"{sum(_total(s['counts']) for s in stack):,} times; {len(regs)} read ecx or edx that another "
                f"function left, {sum(_total(s['counts']) for s in regs):,} times. Counted apart: "
                + "; ".join(f"{s}: " + ", ".join(f"{v:,} {k}" for k, v in sorted(c.items()))
                            for s, c in sorted(r["counted"].items())) + ".", "",
                "### Reads of dead stack", "",
                "Offsets are from the entry esp of the reading function; *dead* bytes were freed "
                "since they were written, *stale* ones hold a push of a register that a returned function "
                f"left. A read the static candidates have is marked ✓. Classes: {_classes(stack)}.", "",
                "| reader | offset | bytes | kind | written last by | died in | reads | sessions | static | class |",
                "|---|---|---|---|---|---|---|---|---|---|"]
        for s in stack:
            out.append(f"| `{s['at']}` | {_offsets(s['offsets'])} | {', '.join(map(str, s['sizes']))} | "
                       f"{', '.join(s['kinds'])} | {'; '.join(s['written'][:3])}"
                       f"{' ...' if len(s['written']) > 3 else ''} | {'; '.join(s['died'][:3])}"
                       f"{' ...' if len(s['died']) > 3 else ''} | {_total(s['counts']):,} | "
                       f"{len(s['counts'])} | {'✓' if s['static'] else ''} | {s['class']} |")
        out += ["", "### ecx and edx that another function left", "",
                "*left*: written by a function that has returned since; *through*: the reader's own, or "
                f"its caller's, kept through a call that did not write it. Classes: {_classes(regs)}.", "",
                "| reader | parts | how | kind | left by | reads | sessions | class |",
                "|---|---|---|---|---|---|---|---|"]
        for s in regs:
            out.append(f"| `{s['at']}` | {' '.join(s['parts'])} | {'push' if s['push'] else 'use'} | {s['kind']} | "
                       f"{'; '.join(s['left'][:3])}{' ...' if len(s['left']) > 3 else ''} | "
                       f"{_total(s['counts']):,} | {len(s['counts'])} | {s['class']} |")
        by_fn: dict[str, list[dict]] = defaultdict(list)
        for c in static:
            by_fn[f"{c['name']} ({c['function']:08x})"].append(c)
        n_conf = sum(c["confirmed"] for c in static)
        out += ["", "### Static candidates", "",
                f"{len(static)} reads in {len(by_fn)} functions of the exe (frame.py), {n_conf} of them confirmed "
                f"by the runs (**bold**), of the runs' {r['exe_readers']} readers in the exe; `*` marks a slot at "
                f"or above an address the function takes. Each is the reading instruction and its offset. "
                f"{len(r['unfollowed'])} functions whose stack depths frame.py cannot follow are left out.", ""]
        for fn, cs in sorted(by_fn.items(), key=lambda kv: kv[1][0]["function"]):
            items = []
            for c in cs:
                item = f"{c['ip']:08x}{'*' if c['escapes'] else ''} {c['offset']:+d}"
                items.append(f"**{item}**" if c["confirmed"] else item)
            out.append(f"- {fn}: {', '.join(items)}")
        sr = r["static_registers"]
        out += ["", "### ecx and edx that callers read (registers.py)", "",
                f"The instructions that read, in the end, the ecx or edx that a function leaves its callers, "
                f"known reads only. Classes: {_classes(sr)}.", "",
                "| reader | parts | how | left by | class |", "|---|---|---|---|---|"]
        for x in sr:
            out.append(f"| `{x['at']}` | {' '.join(x['parts'])} | {x['how']} | {', '.join(x['left_by'][:3])}"
                       f"{' ...' if len(x['left_by']) > 3 else ''} | {x['class']} |")
        fk, rk = r["keeps"], r["register_keeps"]
        out += ["", "### What the hand-written functions keep", "",
                "The bytes of each hand-written function's frames that the runs read after it returns, as "
                "offset from its entry esp and length, and the parts of ecx and edx that its callers read as "
                "results, by convention, pushed or in merges that change the game.", "",
                "| function | frame bytes | registers |", "|---|---|---|"]
        for name in sorted(fk.keys() | rk.keys()):
            ranges = ", ".join(f"{o:+d}" + (f"..{o + n - 1:+d}" if n > 1 else "") for o, n in fk.get(name, ()))
            out.append(f"| {name} | {ranges} | {' '.join(rk.get(name, ()))} |")
        out.append("")
    return "\n".join(out)


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(prog="python -m recomp audit", description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--release", nargs=2, action="append", required=True, metavar=("EXE", "LOGS"),
                    help="a release's Civ3Conquests.exe and the directory of its runs' logs")
    ap.add_argument("--markdown", help="write the tables here (docs/re/stack-sites.md)")
    ap.add_argument("--json", help="write the whole report here")
    ap.add_argument("--kept", help="write what each hand-written function keeps, and what later code reads of the "
                    "recompiled ones' frames, here (tools/recomp/data/kept.json)")
    args = ap.parse_args(argv)
    try:
        reports = [release_report(exe, logs) for exe, logs in args.release]
    except (RecompileError, ValueError, OSError) as e:
        print(f"error: {e}", file=sys.stderr)
        return 1
    for r in reports:
        print(f"{r['release']}: {len(r['stack'])} instructions read dead stack, {len(r['registers'])} read ecx "
              f"or edx another function left; {len(r['static'])} static candidates, "
              f"{sum(c['confirmed'] for c in r['static'])} confirmed")
    if args.markdown:
        with open(args.markdown, "w") as f:
            f.write(markdown(reports))
    if args.json:
        with open(args.json, "w") as f:
            json.dump(reports, f, indent=1)
    if args.kept:
        out = kept(reports)
        # A function to a line, which keeps the file's diffs readable.
        lines = [f" {json.dumps(k)}: {json.dumps(v)}" if isinstance(v, str) else
                 f" {json.dumps(k)}: {{\n" + ",\n".join(f"  {json.dumps(n)}: {json.dumps(e)}" for n, e in v.items())
                 + "\n }" for k, v in out.items()]
        with open(args.kept, "w") as f:
            f.write("{\n" + ",\n".join(lines) + "\n}\n")
    return 0


def kept(reports: list[dict]) -> dict:
    """What each hand-written function keeps of the original's frame and
    scratch registers, by release (docs/re/stack.md): the bytes of its
    frames that the stack audit's runs read after it returns, but for
    don't-care reads, as [offset from its entry esp, length], and the parts of ecx and edx that its
    callers read as results, by convention, pushed to a slot a run reads,
    or in merges that change the game. Then, as "<release> recompiled",
    the bytes of the recompiled functions' frames that the runs read, by
    entry: those of a function not listed are read nowhere."""
    out = {"generated": "python -m recomp audit --kept (tools/recomp/audit.py); docs/re/stack.md explains it"}
    # Every hand-written function, so that one missing is one the runs
    # predate.
    for r in reports:
        fk, rk = r["keeps"], r["register_keeps"]
        out[r["release"]] = {name: {"frame": fk.get(name, []), "registers": rk.get(name, [])}
                             for name in r["hand_written"]}
    for r in reports:
        out[f"{r['release']} recompiled"] = r["recompiled_keeps"]
    return out
