"""Static check of the game code against the recompiler's design assumptions.

    cd tools && .venv/bin/python -m recomp.tests.assumptions [--game DIR]

Reports code that
- returns through a stack slot other than the one its caller's call wrote
  (the lifted `ret` always returns to its C++ caller);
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
from .gen_forms import GAME_FILES
from .isa import ROTATES, SHIFTS, full_reg, mnemonic, op_bits, shift_count, undefined_flags

OK = ix.OpKind
R = ix.Register
F = ix.FlowControl
ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))
ESP, EBP = 4, 5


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


class Checker:
    def __init__(self, prog: Program, exe: str, imports: dict[str, int]):
        self.prog = prog
        self.exe = exe
        self.imports = imports
        self.ret_bytes: dict[int, int | None] = {}
        self.issues: dict[str, list[str]] = defaultdict(list)
        self.ret_deltas: dict[int, set] = defaultdict(set)
        self.tail_deltas: list[tuple] = []

    # -- stack discipline

    def is_chkstk_call(self, i: ix.Instruction) -> bool:
        if i.flow_control != F.CALL or i.op0_kind != OK.NEAR_BRANCH32:
            return False
        return self.prog.img.read(i.near_branch_target, 6) == bytes.fromhex("513d00100000")

    def callee_pops(self, va: int) -> int | None:
        if va in self.ret_bytes:
            return self.ret_bytes[va]
        fn = self.prog.functions.get(va)
        self.ret_bytes[va] = None
        if fn is None:
            return None
        ns = set()
        for b in fn.blocks.values():
            if b.kind == "ret":
                i = b.last.i
                ns.add(i.immediate(0) if i.op_count else 0)
            elif b.kind in ("tail", "tailcc") and b.target is not None:
                ns.add(self.callee_pops(b.target))
        self.ret_bytes[va] = ns.pop() if len(ns) == 1 else None
        return self.ret_bytes[va]

    def call_pops(self, i: ix.Instruction) -> int | None:
        if i.op0_kind == OK.NEAR_BRANCH32:
            return self.callee_pops(i.near_branch_target)
        if i.op0_kind == OK.MEMORY and i.memory_base == R.NONE and i.memory_index == R.NONE:
            imp = self.prog.iat.get(i.memory_displacement)
            if imp is not None:
                if imp.name in self.imports:
                    return self.imports[imp.name]
                m = re.search(r"@(\d+)$", imp.name)
                return int(m.group(1)) if m else None
        return None

    def step(self, i: ix.Instruction, esp, ebp):
        """esp/ebp relative to the function's entry esp (None = unknown)."""
        mn = mnemonic(i)
        if esp is None:
            return None, ebp
        if mn == "push":
            size = 2 if (i.op_kind(0) == OK.REGISTER and op_bits(i, 0) == 16) or i.op_kind(0) in (
                OK.IMMEDIATE16, OK.IMMEDIATE8TO16) or (i.op_kind(0) == OK.MEMORY and op_bits(i, 0) == 16) else 4
            return esp - size, ebp
        if mn == "pop":
            if i.op_kind(0) == OK.REGISTER and full_reg(i.op_register(0)) == ESP:
                return None, ebp
            nebp = None if i.op_kind(0) == OK.REGISTER and full_reg(i.op_register(0)) == EBP else ebp
            return esp + (2 if op_bits(i, 0) == 16 else 4), nebp
        if mn in ("pushfd", "pushf"):
            return esp - (4 if mn == "pushfd" else 2), ebp
        if mn in ("popfd", "popf"):
            return esp + (4 if mn == "popfd" else 2), ebp
        if mn == "pushad":
            return esp - 32, ebp
        if mn == "popad":
            return esp + 32, None
        if mn == "leave":
            return (ebp + 4 if ebp is not None else None), None
        if mn == "enter":
            return esp - 4 - (i.immediate(0) & 0xFFFF), esp - 4
        if i.flow_control in (F.CALL, F.INDIRECT_CALL):
            n = self.call_pops(i)
            return (esp + n if n is not None else None), ebp
        info = ix.InstructionInfoFactory().info(i)
        writes = {full_reg(r.register) for r in info.used_registers()
                  if r.access in (ix.OpAccess.WRITE, ix.OpAccess.READ_WRITE, ix.OpAccess.COND_WRITE,
                                  ix.OpAccess.READ_COND_WRITE)}
        nesp, nebp = esp, ebp
        if EBP in writes:
            nebp = esp if (mn == "mov" and i.op_kind(1) == OK.REGISTER and i.op_register(1) == R.ESP) else None
        if ESP in writes:
            nesp = None
            if mn in ("add", "sub") and i.op_kind(0) == OK.REGISTER and i.op_kind(1) in (OK.IMMEDIATE8TO32,
                                                                                          OK.IMMEDIATE32):
                v = i.immediate(1) & 0xFFFFFFFF
                v = v - (1 << 32) if v >> 31 else v
                nesp = esp + v if mn == "add" else esp - v
            elif mn == "mov" and i.op_kind(1) == OK.REGISTER and i.op_register(1) == R.EBP:
                nesp = ebp
            elif mn == "lea" and i.memory_base == R.EBP and i.memory_index == R.NONE and ebp is not None:
                d = i.memory_displacement & 0xFFFFFFFF
                nesp = ebp + (d - (1 << 32) if d >> 31 else d)
        return nesp, nebp

    def stack(self, fn):
        entry_state = {fn.entry: (0, None)}
        work = [fn.entry]
        seen: dict[int, tuple] = {}
        while work:
            va = work.pop()
            st = entry_state[va]
            if seen.get(va) == st:
                continue
            seen[va] = st
            b = fn.blocks.get(va)
            if b is None or not b.insns:
                continue
            esp, ebp = st
            eax_imm = None
            for ins in b.insns:
                if ins is b.last and b.kind in ("ret", "tail", "tailcc"):
                    break
                i = ins.i
                if self.is_chkstk_call(i):
                    # __chkstk allocates eax bytes of stack and returns.
                    esp = esp - eax_imm if esp is not None and eax_imm is not None else None
                    eax_imm = None
                    continue
                esp, ebp = self.step(i, esp, ebp)
                if ins.mn == "mov" and i.op_kind(0) == OK.REGISTER and i.op_register(0) == R.EAX \
                        and i.op_kind(1) == OK.IMMEDIATE32:
                    eax_imm = i.immediate(1)
                elif any(full_reg(r.register) == 0 and r.access != ix.OpAccess.READ
                         for r in ix.InstructionInfoFactory().info(i).used_registers()):
                    eax_imm = None
            if b.kind == "ret" and esp is not None:
                self.ret_deltas[fn.entry].add((esp, b.last.ip))
            if b.kind in ("tail", "tailcc") and esp is not None:
                self.tail_deltas.append((fn.entry, b.last.ip, b.target, esp))
            for s in b.succs:
                if s not in entry_state:
                    entry_state[s] = (esp, ebp)
                    work.append(s)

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
