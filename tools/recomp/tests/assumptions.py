"""Static check of the game code against the recompiler's design assumptions.

    cd tools && .venv/bin/python -m recomp.tests.assumptions [--game DIR]

Reports code that
- returns through a stack slot other than the one its caller's call wrote
  (the recompiler finds these returns too and sends them to the running call
  whose return address is in that slot, see recomp/stack.py);
- reads flags at function entry;
- consumes a flag that the instruction producing it leaves undefined (the
  lifter's choice for undefined flags is its own, see the verification notes);
- sets the x87 precision control to something other than 53 bits.
"""

from __future__ import annotations

import argparse
import glob
import json
import os
import re
from collections import defaultdict

import iced_x86 as ix

from ..cfg import Program
from ..emit import ModuleInfo
from ..lift import FLAG_BITS, FLAGS, FunctionLifter
from ..pe import Image
from ..stack import StackDepths
from .gen_forms import GAME_FILES
from .isa import ROTATES, SHIFTS, op_bits, shift_count, undefined_flags

OK = ix.OpKind
R = ix.Register
F = ix.FlowControl
ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))


def hle_arg_bytes() -> dict[str, int]:
    """Stack bytes popped by each HLE import (stdcall argument counts)."""
    out = {}
    for path in glob.glob(os.path.join(ROOT, "hle", "src", "*.cpp")):
        text = open(path).read()
        for m in re.finditer(r'HLE_API\("[^"]*",\s*(\w+),\s*(\d+)\)', text):
            out[m.group(1)] = 4 * int(m.group(2))
        for m in re.finditer(r'HLE_API_AS\("[^"]*",\s*"([^"]*)",\s*\w+,\s*(\d+)\)', text):
            out[m.group(1)] = 4 * int(m.group(2))
        for m in re.finditer(r'HLE_CDECL(?:_AS)?\("[^"]*",\s*"?(\w+)"?', text):
            out[m.group(1)] = 0
    return out


class HleStackDepths(StackDepths):
    """Also knows the argument bytes of the HLE's stdcall imports."""

    def __init__(self, prog: Program, imports: dict[str, int]):
        super().__init__(prog)
        self.imports = imports

    def import_pops(self, imp) -> int | None:
        return self.imports[imp.name] if imp.name in self.imports else super().import_pops(imp)


class Checker:
    def __init__(self, prog: Program, exe: str, imports: dict[str, int]):
        self.prog = prog
        self.exe = exe
        self.depths = HleStackDepths(prog, imports)
        self.issues: dict[str, list[str]] = defaultdict(list)
        self.ret_deltas: dict[int, set] = defaultdict(set)
        self.tail_deltas: list[tuple] = []

    # -- stack discipline

    def stack(self, fn):
        rets, tails = self.depths.walk(fn)
        self.ret_deltas[fn.entry] |= {(d, ip) for ip, ds in rets.items() for d in ds if d is not None}
        self.tail_deltas += [(fn.entry, ip, target, d) for ip, target, d in sorted(tails)]

    def returns(self, called: set[int]):
        """A ret must find the return address its caller's call pushed: at
        esp +0 for a called function, at the jumper's depth for a function
        entered by a tail jump. Otherwise the CPU returns elsewhere (to the
        caller's caller, typically) while the lifted ret returns to its C++
        caller."""
        for va in sorted(called):
            for d, ip in sorted(self.ret_deltas.get(va, ())):
                if d != 0:
                    self.issues["called function returns through another stack slot"].append(
                        f"{self.exe}:{va:08x}: {ip:08x} ret with esp {d:+d}")
        for src, ip, target, d in self.tail_deltas:
            for r, rip in sorted(self.ret_deltas.get(target, ())):
                if d + r != 0:
                    self.issues["tail-called function returns through another stack slot"].append(
                        f"{self.exe}:{src:08x}: {ip:08x} jumps to {target:08x} with esp {d:+d}; its ret at "
                        f"{rip:08x} has esp {r:+d}")

    # -- flags

    def flags(self, fn, mod):
        fl = FunctionLifter(self.prog, mod, fn)
        fl.compute_liveness()
        live = fl.entry_flags_read()
        if live:
            self.issues["reads flags at function entry (passed in c.rflags for direct calls)"].append(
                f"{self.exe}:{fn.entry:08x}: {', '.join(sorted(live))}")
        # Forward: which producers may have left each flag undefined.
        state_in: dict[int, dict] = {fn.entry: {k: frozenset() for k in FLAGS}}
        work = [fn.entry]
        done: dict[int, dict] = {}
        while work:
            va = work.pop()
            st = dict(state_in[va])
            if done.get(va) == st:
                continue
            done[va] = dict(st)
            b = fn.blocks.get(va)
            if b is None:
                continue
            for ins in b.insns:
                i = ins.i
                mn = ins.mn
                rd, wr = fl.flag_rw(ins)
                if mn not in ("pushfd", "pushf"):
                    for k in rd:
                        for p in st[k]:
                            self.issues["consumes an undefined flag"].append(
                                f"{self.exe}:{fn.entry:08x}: {ins.ip:08x} {i} reads {k.upper()} left undefined "
                                f"by {p}")
                if i.flow_control in (F.CALL, F.INDIRECT_CALL):
                    st = {k: frozenset() for k in FLAGS}
                    continue
                if not i.rflags_modified:
                    continue
                bits = op_bits(i, 0)
                cond = mn in SHIFTS | ROTATES | {"shld", "shrd"} and shift_count(i) is None
                if cond:
                    u = set()
                    for c in range(1, 32):
                        u |= undefined_flags(mn, bits, c)
                else:
                    u = undefined_flags(mn, bits, shift_count(i) if mn in SHIFTS | ROTATES | {"shld", "shrd"}
                                        else None)
                modified = {k for k in FLAGS if i.rflags_modified & FLAG_BITS[k]}
                tag = frozenset({f"{ins.ip:08x} {i}"})
                for k in modified:
                    if k in u:
                        st[k] = (st[k] | tag) if cond else tag
                    elif not cond:
                        st[k] = frozenset()
            for s in b.succs:
                prev = state_in.get(s)
                merged = st if prev is None else {k: prev[k] | st[k] for k in FLAGS}
                if prev != merged:
                    state_in[s] = merged
                    work.append(s)

    # -- x87 control word

    def control_words(self, fn):
        for b in fn.blocks.values():
            for k, ins in enumerate(b.insns):
                if ins.mn != "fldcw":
                    continue
                i = ins.i
                if i.memory_base == R.NONE and i.memory_index == R.NONE:
                    cw = int.from_bytes(self.prog.img.read(i.memory_displacement, 2), "little")
                    if (cw >> 8) & 3 != 2:
                        self.issues["sets x87 precision control other than 53 bits"].append(
                            f"{self.exe}:{fn.entry:08x}: {ins.ip:08x} {i} (cw={cw:04x})")
                for prev in b.insns[max(0, k - 4):k]:
                    p = prev.i
                    if prev.mn == "or" and p.op_kind(1) in (OK.IMMEDIATE32, OK.IMMEDIATE8TO32, OK.IMMEDIATE16) \
                            and (p.immediate(1) >> 8) & 3 == 3:
                        self.issues["sets x87 precision control other than 53 bits"].append(
                            f"{self.exe}:{fn.entry:08x}: {ins.ip:08x} {i} (after {p})")


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(prog="python -m recomp.tests.assumptions")
    ap.add_argument("--game", default=os.environ.get("CIV3_DIR", os.path.join(ROOT, "game")))
    ap.add_argument("--limit", type=int, default=40, help="entries listed per category")
    args = ap.parse_args(argv)
    imports = hle_arg_bytes()
    total: dict[str, list[str]] = defaultdict(list)
    for exe, meta in GAME_FILES:
        img = Image.load(os.path.join(args.game, "Conquests", exe))
        prog = Program(img, json.load(open(os.path.join(os.path.dirname(__file__), "..", "data", meta))))
        prog.discover()
        mod = ModuleInfo(prog, "x")
        ch = Checker(prog, exe, imports)
        # Only functions something calls, or that Ghidra knows: entries found
        # by scanning data for code pointers include case labels and other
        # addresses inside functions, whose stack accounting is meaningless.
        real = {t for fn in prog.functions.values() for t in fn.calls}
        real |= {int(f["entry"], 16) for f in prog.metadata["functions"]}
        real |= {img.entry} | set(img.exports.values())
        called = {t for fn in prog.functions.values() for t in fn.calls}
        for fn in prog.functions.values():
            ch.stack(fn)
            if fn.entry not in real:
                continue
            ch.flags(fn, mod)
            ch.control_words(fn)
        ch.returns(called & real)
        for k, v in ch.issues.items():
            total[k] += v
    for k in sorted(total):
        v = sorted(set(total[k]))
        print(f"{k}: {len(v)}")
        for line in v[:args.limit]:
            print("    " + line)
        if len(v) > args.limit:
            print(f"    ... {len(v) - args.limit} more")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
