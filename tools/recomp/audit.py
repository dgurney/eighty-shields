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
- the static candidates, by function, with those the runs confirmed marked.
"""

from __future__ import annotations

import argparse
import bisect
import glob
import json
import os
import sys
from collections import defaultdict
from dataclasses import dataclass, field

from . import frame, overrides, registers
from .cfg import Program, RecompileError
from .pe import Image
from .variants import metadata_for

ROOT = os.path.normpath(os.path.join(os.path.dirname(__file__), "..", ".."))
NEVER, HOST = 0x1FFFFFFF, 1 << 29  # rc/audit.h
ECX_EDX = registers.ECX_EDX


@dataclass
class Read:
    """The runs' reads of dead stack at one instruction."""
    function: int
    ip: int
    kinds: set[str] = field(default_factory=set)
    offsets: set[int] = field(default_factory=set)
    sizes: set[int] = field(default_factory=set)
    writers: set[int] = field(default_factory=set)  # instructions, or NEVER, or 0 for host code
    deaths: set[int] = field(default_factory=set)
    counts: dict[str, int] = field(default_factory=lambda: defaultdict(int))  # by session


@dataclass
class RegRead:
    """The runs' reads of ecx or edx that another function left, at one
    instruction."""
    function: int
    ip: int
    push: bool
    kind: str  # left or through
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


def load_logs(paths: list[str]) -> tuple[dict, dict, dict]:
    """The runs' logs: reads of dead stack, register reads, and per session
    the stale arguments and eax reads they only count."""
    reads: dict[tuple[int, int], Read] = {}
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
                    kind, fn, ip, off, size, writer, death, n = t[1], int(t[2], 16), int(t[3], 16), int(t[4]), \
                        int(t[6]), int(t[7], 16), int(t[8], 16), int(t[9])
                    if kind == "stale" and off >= 0:
                        counted[session]["stale arguments"] += n
                        continue
                    r = reads.setdefault((fn, ip), Read(fn, ip))
                    r.kinds.add(kind)
                    r.offsets.add(off)
                    r.sizes.add(size)
                    r.writers.add(writer)
                    r.deaths.add(death)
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
    return reads, regs, counted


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
    reads, regs, counted = load_logs(paths)
    sessions = [os.path.splitext(os.path.basename(p))[0] for p in paths]
    cands, unfollowed = frame.all_candidates(prog)
    confirmed = {(c.function, c.ip) for c in cands} & reads.keys()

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

    return {
        "release": release,
        "md5": img.md5,
        "sessions": sessions,
        "counted": {s: dict(c) for s, c in counted.items()},
        "stack": [{
            "function": r.function, "name": names.name(r.function), "ip": r.ip, "at": names.where(r.ip),
            "kinds": sorted(r.kinds), "offsets": sorted(r.offsets), "sizes": sorted(r.sizes),
            "written": sorted({writer(w) for w in r.writers}), "died": sorted({names.where(d) for d in r.deaths}),
            "static": (r.function, r.ip) in confirmed, "counts": dict(r.counts)}
            for (_, _), r in sorted(reads.items())],
        "registers": [{
            "function": r.function, "name": names.name(r.function), "ip": r.ip, "at": names.where(r.ip),
            "push": r.push, "kind": r.kind, "parts": registers.names(r.parts),
            "left": sorted({reg_writer(r, w) for w in r.writers}), "counts": dict(r.counts)}
            for _, r in sorted(regs.items())],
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
                "left. A read the static candidates have is marked ✓.", "",
                "| reader | offset | bytes | kind | written last by | died in | reads | sessions | static |",
                "|---|---|---|---|---|---|---|---|---|"]
        for s in stack:
            out.append(f"| `{s['at']}` | {_offsets(s['offsets'])} | {', '.join(map(str, s['sizes']))} | "
                       f"{', '.join(s['kinds'])} | {'; '.join(s['written'][:3])}"
                       f"{' ...' if len(s['written']) > 3 else ''} | {'; '.join(s['died'][:3])}"
                       f"{' ...' if len(s['died']) > 3 else ''} | {_total(s['counts']):,} | "
                       f"{len(s['counts'])} | {'✓' if s['static'] else ''} |")
        out += ["", "### ecx and edx that another function left", "",
                "*left*: written by a function that has returned since; *through*: the reader's own, or "
                "its caller's, kept through a call that did not write it.", "",
                "| reader | parts | how | kind | left by | reads | sessions |", "|---|---|---|---|---|---|---|"]
        for s in regs:
            out.append(f"| `{s['at']}` | {' '.join(s['parts'])} | {'push' if s['push'] else 'use'} | {s['kind']} | "
                       f"{'; '.join(s['left'][:3])}{' ...' if len(s['left']) > 3 else ''} | "
                       f"{_total(s['counts']):,} | {len(s['counts'])} |")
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
        out.append("")
    return "\n".join(out)


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(prog="python -m recomp audit", description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--release", nargs=2, action="append", required=True, metavar=("EXE", "LOGS"),
                    help="a release's Civ3Conquests.exe and the directory of its runs' logs")
    ap.add_argument("--markdown", help="write the tables here (docs/re/stack-sites.md)")
    ap.add_argument("--json", help="write the whole report here")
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
    return 0
