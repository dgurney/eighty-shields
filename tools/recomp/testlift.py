"""What the Rust tester asks of the recompiler, which stays in Python while
it is the code under test (tools/tester/crates/gen/PORTING.md).

    python -m recomp dump-programs <game dir> <out>
    python -m recomp lift-tests <request> <response> [-j N]

dump-programs writes the discovery of both binaries, followed by each one's
code pointers and exports, which only the register analysis reads; the reader
decodes the instructions itself. lift-tests lifts assembled snippets as
Build.lift does, with what follows the whole-program analyses forked over
`jobs` processes.

Both formats are little-endian: u32 counts and addresses, and strings and
blobs as a u32 length and their bytes.
"""

from __future__ import annotations

import gc
import multiprocessing
import os
import re
import struct
import sys

import iced_x86 as ix

from .cfg import Program
from .emit import ModuleInfo, analyze_flags, analyze_returns
from .metadata import metadata_for
from .pe import Image, Section

GAME_FILES = ["Civ3Conquests.exe", "jgl.dll"]
KINDS = ["fall", "jmp", "jcc", "tail", "tailcc", "trapcc", "jmpi", "ret", "trap", "noret"]
NONE = 0xFFFFFFFF
FLAG_WARNING = re.compile(r"^([0-9a-f]{8}): ([0-9a-f]{8}): (?:reads flag (\w+) after call \(assumed false\)|"
                          r"flag (\w+) live out of block after call/div)$")


class Out:
    def __init__(self):
        self.parts: list[bytes] = []

    def u32(self, v: int):
        self.parts.append(struct.pack("<I", v))

    def many(self, vs):
        self.u32(len(vs))
        self.parts.append(struct.pack(f"<{len(vs)}I", *vs))

    def text(self, s: str | bytes):
        b = s.encode() if isinstance(s, str) else s
        self.u32(len(b))
        self.parts.append(b)

    def write(self, path: str):
        with open(path, "wb") as f:
            f.writelines(self.parts)


def dump_program(o: Out, name: str, img: Image, prog: Program):
    o.text(name)
    for v in (img.base, img.size, img.entry):
        o.u32(v)
    o.text(bytes(img.mem))
    o.u32(len(img.sections))
    for s in img.sections:
        o.text(s.name)
        for v in (s.va, s.vsize, s.raw_size, int(s.executable), int(s.writable)):
            o.u32(v)
    o.u32(len(img.imports))
    for imp in img.imports:
        o.text(imp.dll)
        o.text(imp.name)
        o.u32(imp.iat)
    o.u32(len(prog.names))
    for va, n in prog.names.items():
        o.u32(va)
        o.text(n)
    o.u32(len(prog.functions))
    for fn in prog.functions.values():
        o.u32(fn.entry)
        o.u32(len(fn.blocks))
        for b in fn.blocks.values():
            o.u32(b.start)
            o.u32(KINDS.index(b.kind))
            o.u32(NONE if b.target is None else b.target)
            o.u32(len(b.insns))
            o.many(b.succs)
            # None and an empty list read alike: nothing tests for the difference.
            o.many(b.switch or [])
        o.many(sorted(fn.calls))
        o.u32(len(fn.trap_reasons))
        for r in fn.trap_reasons:
            o.text(r)
        o.many(fn.resumes)
        o.many(fn.eh_resumes)
        o.many(fn.eh_filters)


def dump_programs(game_dir: str, path: str):
    o = Out()
    o.u32(len(GAME_FILES))
    progs = []
    for exe in GAME_FILES:
        img = Image.load(os.path.join(game_dir, "Conquests", exe))
        prog = Program(img, metadata_for(img))
        prog.discover()
        dump_program(o, exe, img, prog)
        progs.append(prog)
    for prog in progs:
        o.many(sorted(prog.code_pointers))
        o.many(sorted(set(prog.img.exports.values())))
    o.write(path)


# ---------------------------------------------------------------- lifting


class In:
    def __init__(self, data: bytes):
        self.data = data
        self.at = 0

    def u32(self) -> int:
        v = struct.unpack_from("<I", self.data, self.at)[0]
        self.at += 4
        return v

    def many(self) -> list[int]:
        n = self.u32()
        vs = list(struct.unpack_from(f"<{n}I", self.data, self.at))
        self.at += 4 * n
        return vs

    def text(self) -> str:
        n = self.u32()
        s = self.data[self.at:self.at + n].decode()
        self.at += n
        return s


def _flag_provider(prog: Program, warning: str) -> str:
    """harness.check_warnings' question of a warning of a flag's read, which
    only the lifter's blocks can answer: the mnemonic of what last set the
    flag (or was a call) before the read, in its block."""
    m = FLAG_WARNING.match(warning)
    if not m:
        return ""
    entry, ip, flag, inclusive = int(m.group(1), 16), int(m.group(2), 16), m.group(3) or m.group(4), bool(m.group(4))
    bit = getattr(ix.RflagsBits, flag.upper())
    for b in prog.functions[entry].blocks.values():
        if not any(ins.ip == ip for ins in b.insns):
            continue
        provider = ""
        for ins in b.insns:
            if ins.ip == ip and not inclusive:
                break
            if ins.i.flow_control in (ix.FlowControl.CALL, ix.FlowControl.INDIRECT_CALL) or ins.i.rflags_modified & bit:
                provider = ins.mn
            if ins.ip == ip:
                break
        return provider
    return ""


def _lift_part(entries: list[int]) -> bytes:
    """A worker's lifted functions, as (entry, text, warnings) records."""
    o = Out()
    for e in entries:
        fl = _LIFTERS[e]
        text = fl.lift()
        o.u32(e)
        o.text(text)
        o.u32(len(fl.warnings))
        for w in fl.warnings:
            o.text(w)
    return b"".join(o.parts)


_LIFTERS: dict = {}


def lift(code: bytes, snippets: list[tuple[int, str]], switches: dict[int, list[int]],
         hand_written: dict[int, str], named: dict[int, str], jobs: int) -> tuple[dict[int, str], list[str], Program]:
    """Build.lift's work: the same functions, in the same order, with the
    same warnings."""
    global _LIFTERS
    size = (len(code) + 0xFFF) & ~0xFFF
    mem = bytearray(code) + bytearray(size - len(code))
    base = 0x30000000
    img = Image(path="difftest", md5="", file_size=len(code), fnv1a=0, base=base, size=size,
                entry=snippets[0][0], is_dll=False, mem=mem,
                sections=[Section(".text", base, size, size, True, False)], imports=[], exports={})
    prog = Program(img, {"functions": [], "computed": []})
    prog.switch.update(switches)
    entries = sorted({e for e, _ in snippets})
    for e, symbol in snippets:
        prog.add_entry(e, symbol or None)
    for e in entries:
        prog.functions[e] = prog.build_function(e)
    mod = ModuleInfo(prog, "dt", named | hand_written)
    warnings = list(prog.warnings) + [f"{fn.entry:08x}: {r}" for fn in prog.functions.values()
                                      for r in fn.trap_reasons]
    lifters = analyze_flags(prog, mod, warnings)
    analyze_returns(prog, warnings)
    todo = [e for e in entries if e not in hand_written]
    _LIFTERS = lifters
    size = max(1, len(todo) // (jobs * 8))
    parts = [todo[k:k + size] for k in range(0, len(todo), size)]
    if jobs > 1:
        with multiprocessing.get_context("fork").Pool(jobs) as pool:
            results = pool.map(_lift_part, parts, chunksize=1)
    else:
        results = [_lift_part(p) for p in parts]
    out = {}
    for data in results:
        r = In(data)
        while r.at < len(data):
            e = r.u32()
            out[e] = r.text()
            warnings += [r.text() for _ in range(r.u32())]
    return out, warnings, prog


def write_lifted(path: str, funcs: dict[int, str], warnings: list[str], prog: Program):
    """The response, which the tester's oracle writes from Build.lift too."""
    o = Out()
    o.u32(len(warnings))
    for w in warnings:
        o.text(w)
        o.text(_flag_provider(prog, w))
    o.u32(len(funcs))
    for e in sorted(funcs):
        o.u32(e)
        o.text(funcs[e])
    o.write(path)


def lift_tests(request: str, response: str, jobs: int):
    # A short process of objects that all live to its end, whose forks must
    # not write to them either.
    gc.disable()
    with open(request, "rb") as f:
        r = In(f.read())
    with open(r.text(), "rb") as f:
        code = f.read()
    snippets = [(r.u32(), r.text()) for _ in range(r.u32())]
    switches = {}
    for _ in range(r.u32()):
        at = r.u32()
        switches[at] = r.many()
    hand_written = {}
    for _ in range(r.u32()):
        e = r.u32()
        hand_written[e] = r.text()
    named = {}
    for _ in range(r.u32()):
        e = r.u32()
        named[e] = r.text()
    funcs, warnings, prog = lift(code, snippets, switches, hand_written, named, jobs)
    write_lifted(response, funcs, warnings, prog)


def main(argv: list[str]) -> int:
    if argv[0] == "dump-programs":
        dump_programs(argv[1], argv[2])
        return 0
    if argv[0] == "lift-tests":
        jobs = int(argv[argv.index("-j") + 1]) if "-j" in argv else (os.cpu_count() or 1)
        lift_tests(argv[1], argv[2], jobs)
        return 0
    print(__doc__, file=sys.stderr)
    return 2
