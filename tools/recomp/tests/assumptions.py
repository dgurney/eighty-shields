"""Static check of the game code against the recompiler's design assumptions.

    cd tools && .venv/bin/python -m recomp.tests.assumptions [--game DIR]

Reports code that
- returns through a stack slot other than the one its caller's call wrote
  (the lifted `ret` always returns to its C++ caller);
- reads flags at function entry;
- consumes a flag that the instruction producing it leaves undefined (the
  lifter's choice for undefined flags is its own, see the verification notes);
- sets the x87 precision control to something other than 53 bits, or
  where that is not known statically.
"""

from __future__ import annotations

import argparse
import glob
import os
import random
import re
from collections import defaultdict

import iced_x86 as ix
import unicorn as uc
import unicorn.x86_const as U

from ..cfg import Program
from ..emit import ModuleInfo, analyze_flags
from ..lift import FLAG_BITS, FLAGS, FunctionLifter
from .gen_forms import game_programs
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

    def flags(self, fl: FunctionLifter):
        """`fl` holds the function's final flag liveness (emit.analyze_flags),
        which counts flags read on entry by callees, also transitively."""
        fn = fl.fn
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


class Precision:
    """Finds the x87 precision control each fldcw/fldenv/frstor loads, by
    running game code under Unicorn: the control word is often computed (from
    arguments, from the saved one), which no pattern over the instructions
    follows. Each function with such an instruction runs from its entry in
    several random states with different initial precisions; where what it
    loads depends on the inputs (or the instruction is not reached), its
    direct callers run instead, up to MAX_DEPTH levels up."""

    RUNS = 12
    MIN_HITS = 4  # runs that must reach a site for what it loads to count as known
    MAX_DEPTH = 3
    STACK, STACK_SIZE = 0x7F000000, 0x10000
    # Return addresses (random within, as code entered by a jump finds its
    # caller's data at [esp]): reaching one stops the run.
    MAGIC, MAGIC_SIZE = 0x7FFE0000, 0x20000
    # Initial control words: precision 53, 64 and 24 bits, also with other
    # rounding modes, so that code that keeps the caller's precision shows.
    INITIAL_CW = (0x027F, 0x037F, 0x007F, 0x0E7F, 0x0F7F, 0x087F)
    PC_NAMES = {0: "24", 1: "reserved", 2: "53", 3: "64"}

    def __init__(self, img, prog: Program, exe: str):
        self.img = img
        self.prog = prog
        self.exe = exe
        self.regs = {R.EAX: U.UC_X86_REG_EAX, R.ECX: U.UC_X86_REG_ECX, R.EDX: U.UC_X86_REG_EDX,
                     R.EBX: U.UC_X86_REG_EBX, R.ESP: U.UC_X86_REG_ESP, R.EBP: U.UC_X86_REG_EBP,
                     R.ESI: U.UC_X86_REG_ESI, R.EDI: U.UC_X86_REG_EDI}
        self.sites = {}  # address -> (function, block, index in the block)
        for fn in prog.functions.values():
            for b in fn.blocks.values():
                for k, ins in enumerate(b.insns):
                    if ins.mn in ("fldcw", "fldenv", "frstor"):
                        self.sites[ins.ip] = (fn.entry, b, k)
        self.callers: dict[int, set[int]] = defaultdict(set)  # direct callers and tail-jump sources
        for fn in prog.functions.values():
            for t in fn.calls:
                self.callers[t].add(fn.entry)
            for b in fn.blocks.values():
                if b.kind in ("tail", "tailcc"):
                    self.callers[b.target].add(fn.entry)

    def run(self, entry: int, site: int, seed: int) -> list[tuple[int, int, int]]:
        """(run, initial control word, loaded control word) for every time
        the site runs, in each random state."""
        hits = []
        for k in range(self.RUNS):
            rng = random.Random(f"{seed}:{entry}:{k}")
            cw0 = self.INITIAL_CW[k % len(self.INITIAL_CW)]
            emu = uc.Uc(uc.UC_ARCH_X86, uc.UC_MODE_32)
            emu.mem_map(self.img.base, (self.img.size + 0xFFF) & ~0xFFF)
            emu.mem_write(self.img.base, bytes(self.img.mem))
            emu.mem_map(self.STACK, self.STACK_SIZE)
            emu.mem_map(self.MAGIC, self.MAGIC_SIZE)
            ret = self.MAGIC + rng.randrange(self.MAGIC_SIZE)
            esp = self.STACK + self.STACK_SIZE // 2
            words = [self.rand_word(rng, esp) for _ in range(self.STACK_SIZE // 8)]
            words[0] = ret
            emu.mem_write(esp, b"".join(w.to_bytes(4, "little") for w in words))
            for r, ur in self.regs.items():
                emu.reg_write(ur, esp if r == R.ESP else self.rand_word(rng, esp))
            emu.reg_write(U.UC_X86_REG_EFLAGS, 0x202 | rng.choice((0, 0x40)) | rng.choice((0, 0x1)))  # ZF, CF
            emu.reg_write(U.UC_X86_REG_FPCW, cw0)
            # Math helpers take operands on the x87 stack; NaN, infinities
            # and huge values reach their error paths.
            for r in range(3):
                emu.reg_write(U.UC_X86_REG_FP0 + r, self.rand_f80(rng))
            emu.reg_write(U.UC_X86_REG_FPTAG, 0xFFC0)

            def hook(emu, address, size, _, k=k, cw0=cw0):
                blk, idx = self.sites[address][1:]
                i = blk.insns[idx].i
                ea = i.memory_displacement
                if i.memory_base != R.NONE:
                    ea += emu.reg_read(self.regs[i.memory_base])
                if i.memory_index != R.NONE:
                    ea += emu.reg_read(self.regs[i.memory_index]) * i.memory_index_scale
                try:
                    cw = int.from_bytes(emu.mem_read(ea & 0xFFFFFFFF, 2), "little")
                except uc.UcError:
                    return  # the instruction faults
                hits.append((k, cw0, cw))

            emu.hook_add(uc.UC_HOOK_CODE, hook, begin=site, end=site)
            try:
                emu.emu_start(entry, ret, count=200000)
            except uc.UcError:
                pass  # random states fault sooner or later; what ran until then counts
        return hits

    @staticmethod
    def rand_word(rng, esp: int) -> int:
        """Random, a pointer into the stack, so that most dereferences work,
        or the high half of a double that is NaN, infinite, huge, tiny or
        near 1. No small constants: a value repeated across runs would look
        like a constant control word."""
        r = rng.random()
        if r < 0.3:
            return esp + rng.randrange(-0x400, 0x400, 4)
        if r < 0.45:
            exp = rng.choice((0x7FF, 0x7FE, 0x43E, 0x3FF, 0x001))
            return rng.getrandbits(1) << 31 | exp << 20 | rng.getrandbits(20)
        return rng.getrandbits(32)

    @staticmethod
    def rand_f80(rng) -> tuple[int, int]:
        """(mantissa, sign and exponent) of a random x87 register value."""
        sign = rng.getrandbits(1) << 15
        kind = rng.randrange(4)
        if kind == 0:
            return (rng.choice((1 << 63, 3 << 62)), sign | 0x7FFF)  # infinity or NaN
        exp = rng.choice((0x3FFF - 20, 0x3FFF, 0x3FFF + 20, 0x3FFF + 63, 0x3FFF + 1000))
        return (1 << 63 | rng.getrandbits(63), sign | exp)

    def check(self, issues: dict[str, list[str]]):
        sets = "sets x87 precision control other than 53 bits"
        for site in sorted(self.sites):
            fn, blk, idx = self.sites[site]
            where = f"{self.exe}:{fn:08x}: {site:08x} {blk.insns[idx].i}"
            unknown: dict[str, list[int]] = defaultdict(list)  # verdict -> functions run from
            level, seen = {fn}, set()
            for depth in range(self.MAX_DEPTH + 1):
                up = set()
                for c in sorted(level - seen):
                    seen.add(c)
                    v = self.classify(self.run(c, site, depth))
                    if v in ("keeps", "53"):
                        continue
                    if v not in ("depends", "rarely reached", "not reached"):
                        issues[sets].append(f"{where} loads {v}" + ("" if c == fn else f" (run from {c:08x})"))
                    elif self.callers[c] and depth < self.MAX_DEPTH:
                        up |= self.callers[c]
                    else:
                        unknown[v].append(c)
                level = up
            if unknown:
                text = "; ".join(f"{v} when run from {self.names(cs)}" for v, cs in sorted(unknown.items()))
                hint = self.static_hint(blk, idx)
                if hint:
                    issues[sets].append(f"{where} {hint} ({text})")
                else:
                    issues["x87 precision control not known statically"].append(f"{where}: {text}")

    @staticmethod
    def names(funcs: list[int], limit: int = 6) -> str:
        s = ", ".join(f"{c:08x}" for c in sorted(funcs)[:limit])
        return s + (f" and {len(funcs) - limit} more" if len(funcs) > limit else "")

    def static_hint(self, blk, idx: int) -> str | None:
        """A precision other than 53 bits that the instructions show: a
        constant control word, or an `or` that sets the precision bits just
        before."""
        i = blk.insns[idx].i
        if blk.insns[idx].mn == "fldcw" and i.memory_base == R.NONE and i.memory_index == R.NONE:
            cw = int.from_bytes(self.img.read(i.memory_displacement, 2), "little")
            if (cw >> 8) & 3 != 2:
                return f"loads cw={cw:04x} ({self.PC_NAMES[(cw >> 8) & 3]}-bit precision)"
        for prev in blk.insns[max(0, idx - 4):idx]:
            p = prev.i
            if prev.mn == "or" and p.op_kind(1) in (OK.IMMEDIATE32, OK.IMMEDIATE8TO32, OK.IMMEDIATE16) \
                    and (p.immediate(1) >> 8) & 3 == 3:
                return f"sets 64-bit precision (after {p})"
        return None

    def classify(self, hits: list[tuple[int, int, int]]) -> str:
        """"keeps" (the precision the code was entered with), "53", a
        control word with another precision, "depends" (on the inputs),
        "rarely reached" or "not reached". Hits are taken in the order each
        run reached the site (floor() loads a constant, then restores the
        saved control word): the k-th hits of the runs must agree, and come
        from enough runs to tell a constant from a random input."""
        if not hits:
            return "not reached"
        by_order: dict[int, list[tuple[int, int]]] = defaultdict(list)
        n = 0
        for k, (run, cw0, cw) in enumerate(hits):
            n = n + 1 if k and hits[k - 1][0] == run else 0
            by_order[n].append((cw0, cw))
        pc = lambda cw: (cw >> 8) & 3  # noqa: E731
        out = []
        for order in sorted(by_order):
            h = by_order[order]
            loaded = {pc(cw) for _, cw in h}
            if all(pc(cw) == pc(cw0) for cw0, cw in h) and len({pc(cw0) for cw0, _ in h}) > 1:
                continue  # keeps the caller's precision
            if len(h) < self.MIN_HITS:
                return "rarely reached"
            if len(loaded) > 1:
                return "depends"
            if loaded != {2}:
                cws = "/".join(f"{cw:04x}" for cw in sorted({cw for _, cw in h}))
                out.append(f"cw={cws} ({self.PC_NAMES[loaded.pop()]}-bit precision)")
        return ", then ".join(out) if out else "53"


def flag_lifters(prog: Program) -> dict[int, FunctionLifter]:
    """A lifter per function with its final flag liveness: the recompiler's
    own fixed point of flags read on entry and returned in flags, through
    any number of calls and tail jumps (it raises where they cannot be
    passed)."""
    return analyze_flags(prog, ModuleInfo(prog, "x"), [])


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(prog="python -m recomp.tests.assumptions")
    ap.add_argument("--game", default=os.environ.get("CIV3_DIR", os.path.join(ROOT, "game")))
    ap.add_argument("--limit", type=int, default=40, help="entries listed per category")
    args = ap.parse_args(argv)
    imports = hle_arg_bytes()
    total: dict[str, list[str]] = defaultdict(list)
    for exe, img, prog in game_programs(args.game):
        lifters = flag_lifters(prog)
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
            ch.flags(lifters[fn.entry])
        ch.returns(called & real)
        Precision(img, prog, exe).check(ch.issues)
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
