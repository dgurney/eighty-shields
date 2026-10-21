"""The heap audit's report (docs/re/heap.md): what the audit build's runs
(tools/tests/stack-audit.sh) logged of the reads of heap bytes that nothing
wrote since the heap handed them out or took them back, by reading
instruction.

    cd tools && .venv/bin/python -m recomp heap-audit --release ../game_steam/Conquests/Civ3Conquests.exe <logs> \\
        [--release <exe> <logs>]... [--markdown out.md] [--json out.json]

<logs> is a directory of the runs' heap logs, <session>.tsv (rc/audit.h,
`stack-audit.sh`'s <out>/heap). For each release it lists the reading
instructions with the functions that called the reader, the blocks' sizes,
where they were allocated, the offsets read, and how often each session read
them, and each reader's class (docs/re/heap.md, "Classes"): what the C
runtime's string functions read of a string's last dword, what a copy carried
over, what the host wrote to a file, or else what data/heap-reads.toml says
the poison experiment (tools/tests/stack-poison.sh heap:<byte>) found.
"""

from __future__ import annotations

import argparse
import glob
import json
import os
import sys
import tomllib
from collections import defaultdict
from dataclasses import dataclass, field

import iced_x86 as ix

from .audit import Names, _total
from .cfg import Program, RecompileError
from .pe import Image
from .variants import DATA, metadata_for

READS = os.path.join(DATA, "heap-reads.toml")
# The C runtime's functions that read a string a dword at a time, and so the
# bytes of its last dword past the terminator, which their results do not
# depend on: a reader of theirs is one when the unset bytes it reads are
# always the last of a dword whose first byte was written.
STRING_SCANS = {"strlen", "strcpy", "strcat", "strchr", "strrchr", "strstr", "strcmp", "strncpy", "strncmp",
                "memchr"}


@dataclass
class Read:
    """The reads of one instruction (host: of one call of host code)."""
    function: int
    ip: int
    host: bool
    states: set[str] = field(default_factory=set)
    callers: set[int] = field(default_factory=set)
    sites: set[int] = field(default_factory=set)
    sizes: set[int] = field(default_factory=set)
    offsets: set[int] = field(default_factory=set)
    past_end: bool = False  # bytes of the block's last dword past its size
    within: bool = False    # bytes within the block's size
    inside: bool = False    # runs that are not the last bytes of a read that has others
    counts: dict[str, int] = field(default_factory=lambda: defaultdict(int))


def load_logs(paths: list[str]) -> tuple[dict[tuple[int, bool], Read], dict[str, int]]:
    reads: dict[tuple[int, bool], Read] = {}
    blocks: dict[str, int] = {}
    for path in paths:
        session = os.path.splitext(os.path.basename(path))[0]
        for line in open(path):
            if line.startswith("# blocks "):
                blocks[session] = int(line.split()[2])
            if line.startswith("#") or not line.strip():
                continue
            f = line.rstrip("\n").split("\t")
            if f[0] != "heap":
                raise RecompileError(f"{path}: not a heap audit log line: {line.strip()}")
            state, by = f[1], f[2]
            fn, ip, caller, site = (int(x, 16) for x in f[3:7])
            size, offset, run, pos, read, n = (int(x) for x in f[7:13])
            host = by == "host"
            r = reads.setdefault((ip, host), Read(fn, ip, host))
            if pos == 0 or pos + run != read:
                r.inside = True
            r.states.add(state)
            r.callers.add(caller)
            if site:
                r.sites.add(site)
                r.sizes.add(size)
                r.offsets.update(range(offset, offset + run))
                if offset + run <= size:
                    r.within = True
                elif offset >= size:
                    r.past_end = True
                else:
                    r.within = r.past_end = True
            r.counts[session] += n
    return reads, blocks


def classes(release: str) -> dict[int, str]:
    """data/heap-reads.toml's classes of a release's readers, by
    instruction."""
    table = tomllib.load(open(READS, "rb")).get(release, {})
    return {ip: c for c, ips in table.items() for ip in ips}


def release_report(exe: str, logs: str) -> dict:
    """The report of one release, whose jgl.dll is next to its exe."""
    progs = []
    for path in (exe, os.path.join(os.path.dirname(exe), "jgl.dll")):
        img = Image.load(path)
        rel, metadata = metadata_for(img)
        prog = Program(img, metadata)
        prog.discover()
        progs.append((rel, prog))
    release = progs[0][0]
    names = Names([p for _, p in progs], release)
    paths = sorted(glob.glob(os.path.join(logs, "*.tsv")))
    if not paths:
        raise RecompileError(f"{logs} has no heap logs (<session>.tsv)")
    reads, blocks = load_logs(paths)
    sessions = [os.path.splitext(os.path.basename(p))[0] for p in paths]
    known = classes(release)

    def where(ip: int) -> str:
        return names.where(ip) if ip else "host code"

    def site(ret: int) -> str:
        """A call by its return address, as the call's `function+offset`."""
        return where(ret - 1) if ret else "unknown"

    def overwrites(ip: int) -> bool:
        """`and m, 0` or `or m, -1`: what it reads it replaces whole."""
        ins = names.prog(ip).decode(ip)
        if ins is None or ins.i.op_count != 2 or ins.i.op0_kind != ix.OpKind.MEMORY:
            return False
        if ins.i.op1_kind not in (ix.OpKind.IMMEDIATE8, ix.OpKind.IMMEDIATE32, ix.OpKind.IMMEDIATE8TO32,
                                  ix.OpKind.IMMEDIATE16, ix.OpKind.IMMEDIATE8TO16):
            return False
        ones = (1 << 8 * ix.MemorySizeExt.size(ins.i.memory_size)) - 1
        v = ins.i.immediate(1) & ones
        return (ins.i.mnemonic == ix.Mnemonic.AND and v == 0) or (ins.i.mnemonic == ix.Mnemonic.OR and v == ones)

    def read_class(r: Read) -> str:
        if r.ip in known:
            return known[r.ip]
        if r.host:
            return "written to a file"
        if overwrites(r.ip):
            return "overwritten"
        if all(s.endswith("-copied") for s in r.states):
            return "copied"
        name = names.name(r.function)
        if name in STRING_SCANS and not r.inside:
            return "string's last dword"
        return "unclassified"

    rows = []
    for (ip, host), r in sorted(reads.items()):
        fn = r.function
        at = f"{where(ip)} (host)" if host else where(ip)
        rows.append({
            "function": fn, "name": names.name(fn) if fn else "host code", "ip": ip, "at": at, "host": host,
            "states": sorted(r.states), "callers": sorted({site(c) for c in r.callers}),
            "sites": sorted({site(s) for s in r.sites}), "sizes": sorted(r.sizes), "offsets": sorted(r.offsets),
            "past_end": r.past_end, "within": r.within, "counts": dict(r.counts),
            "class": read_class(r),
        })
    unknown = set(known) - {ip for ip, _ in reads}
    if unknown:
        raise RecompileError(f"{READS}: [{release}] classes readers that no run has: "
                             f"{', '.join(f'{ip:08x}' for ip in sorted(unknown))}")
    return {"release": release, "sessions": sessions, "blocks": blocks, "reads": rows}


def _ranges(offsets: list[int], n: int = 6) -> str:
    """Sorted offsets as ranges, the first n of them."""
    spans: list[list[int]] = []
    for o in offsets:
        if spans and o == spans[-1][1] + 1:
            spans[-1][1] = o
        else:
            spans.append([o, o])
    text = [f"{lo:#x}" if lo == hi else f"{lo:#x}-{hi:#x}" for lo, hi in spans]
    return ", ".join(text[:n]) + (", ..." if len(text) > n else "")


def _list(items: list[str], n: int = 3) -> str:
    return "; ".join(items[:n]) + (" ..." if len(items) > n else "")


def markdown(reports: list[dict]) -> str:
    out = ["<!-- Generated by `python -m recomp heap-audit` (tools/recomp/heap_audit.py) from the heap audit's runs",
           "     (tools/tests/stack-audit.sh); docs/re/heap.md explains it. Do not edit. -->", "",
           "# Heap audit: the reading sites", ""]
    for rep in reports:
        rows = rep["reads"]
        total = sum(_total(r["counts"]) for r in rows)
        by_class: dict[str, int] = defaultdict(int)
        for r in rows:
            by_class[r["class"]] += 1
        out += [f"## {rep['release'].capitalize()}", "",
                f"Sessions: {', '.join(rep['sessions'])}. {sum(rep['blocks'].values()):,} blocks handed out; "
                f"{len(rows)} readers in {len({r['function'] for r in rows})} functions read bytes nothing wrote, "
                f"{total:,} times. Classes: "
                + ", ".join(f"{n} {c}" for c, n in sorted(by_class.items(), key=lambda kv: (-kv[1], kv[0]))) + ".",
                "",
                "Offsets are from the block's start; those at or past its size are of its last dword. A block is "
                "named by the call that allocated it (past `malloc`, `operator new` and their wrappers). *unset* "
                "bytes were never written since the block was handed out, *freed* ones since it was freed; "
                "*-copied*, `rep movs` carried them from another block.",
                "",
                "| reader | called from | state | block sizes | allocated at | offsets | reads | sessions | class |",
                "|---|---|---|---|---|---|---|---|---|"]
        for r in rows:
            out.append(f"| `{r['at']}` | {_list(r['callers'])} | {', '.join(r['states'])} | "
                       f"{_list([str(s) for s in r['sizes']], 4)} | {_list(r['sites'])} | {_ranges(r['offsets'])} | "
                       f"{_total(r['counts']):,} | {len(r['counts'])} | {r['class']} |")
        out.append("")
    return "\n".join(out)


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(prog="python -m recomp heap-audit", description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--release", nargs=2, action="append", required=True, metavar=("EXE", "LOGS"),
                    help="a release's Civ3Conquests.exe and the directory of its runs' heap logs")
    ap.add_argument("--markdown", help="write the tables here (docs/re/heap-sites.md)")
    ap.add_argument("--json", help="write the whole report here")
    args = ap.parse_args(argv)
    try:
        reports = [release_report(exe, logs) for exe, logs in args.release]
    except (RecompileError, ValueError, OSError) as e:
        print(f"error: {e}", file=sys.stderr)
        return 1
    for r in reports:
        print(f"{r['release']}: {len(r['reads'])} readers of heap bytes nothing wrote")
    if args.markdown:
        with open(args.markdown, "w") as f:
            f.write(markdown(reports))
    if args.json:
        with open(args.json, "w") as f:
            json.dump(reports, f, indent=1)
    return 0
