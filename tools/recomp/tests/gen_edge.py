"""Hand-written edge cases: shift/rotate counts, multiply/divide edges, bit
tests with far offsets, string instructions with rep and DF=1, atomics,
high-byte registers, flag idioms, calls, returns, loops, switch jumps, jumps
back into a running function and returns past the caller."""

from __future__ import annotations

import random

from . import templates as T
from .harness import (ABS, AC, AF, CCS, CC_FLAGS, DATA, DATA_SIZE, EAX, EBX, ECX, EDI, EDX, ESI, ESP0, ID, IF, IOPL,
                      M32, NT, SLOT_FLAGS, StateGen, Snippet, Test, hb)
from .isa import MemOp, undefined_flags
from .values import c_div, c_ptr, c_reg, c_reg_part, c_string

A = ABS + 0x100  # absolute memory operand (random contents)
REG = {8: ["al", "cl", "dl", "bl", "ah", "ch", "dh", "bh"], 16: ["ax", "cx", "dx", "bx", "si", "di", "bp"],
       32: ["eax", "ecx", "edx", "ebx", "esi", "edi", "ebp"]}
PTR = {8: "byte", 16: "word", 32: "dword"}
REGIDX = {"eax": 0, "ecx": 1, "edx": 2, "ebx": 3, "esp": 4, "ebp": 5, "esi": 6, "edi": 7}


class Edge:
    def __init__(self, rng: random.Random):
        self.rng = rng
        self.tests: list[Test] = []
        self.cc_cursor = 0

    def add(self, snip, group, desc, gen, masks=None, gpr=None, opts=0, nstates=None, traps=False):
        self.tests.append(Test(snip, "edge", group, desc, gen, dict(masks or {}), dict(gpr or {}), opts, nstates,
                               traps=traps))

    def flags(self, group: str, code: list[str], cons=(), undef: set[str] = frozenset(), df=False, gpr=None,
              all_branches=False, esp=False, nstates=None, traps=False):
        """Flag observation templates around `code`."""
        undef = set(undef)
        gen = StateGen(list(cons), df=df)
        desc = " ; ".join(c.split("#")[0].strip() for c in code)
        snip, masks = T.t_setcc(code, undef, esp)
        self.add(snip, group, desc + " | setcc", gen, masks, gpr, nstates=nstates, traps=traps)
        snip, masks = T.t_successor(code, undef, esp)
        self.add(snip, group, desc + " | successor", gen, masks, gpr, nstates=nstates, traps=traps)
        if "cf" not in undef:
            for s in T.t_carry(code, esp):
                self.add(s, group, desc + " | carry", gen, gpr=gpr, nstates=nstates, traps=traps)
        if all_branches:
            ccs = CCS
        else:
            ccs = [CCS[(self.cc_cursor + k) % 16] for k in range(0, 16, 4)]
            self.cc_cursor += 1
        for cc in ccs:
            if CC_FLAGS[cc] & undef:
                continue
            self.add(T.t_branch(code, cc, esp), group, desc + f" | j{cc}", gen, gpr=gpr, nstates=24, traps=traps)

    # ------------------------------------------------------------ cases

    def shifts(self):
        counts = [0, 1, 2, 7, 8, 9, 15, 16, 17, 31, 32, 33]
        for op in ("shl", "sal", "shr", "sar", "rol", "ror", "rcl", "rcr"):
            for bits in (8, 16, 32):
                dsts = [REG[bits][0], REG[bits][4] if bits == 8 else REG[bits][3], f"{PTR[bits]} ptr [{hb(A)}]"]
                for dst in dsts:
                    for n in counts:
                        undef = undefined_flags(op, bits, n & 31)
                        self.flags(f"shift {op} r/m{bits}, imm", [f"{op} {dst}, {n}"], undef=undef)
                    for lo, hi in [(0, 0), (1, 1), (2, bits - 1), (bits, bits), (bits + 1, 31), (32, 32), (33, 255)]:
                        if lo > hi:
                            continue
                        undef = set()
                        for c in range(lo, hi + 1):
                            undef |= undefined_flags(op, bits, c & 31)
                        self.flags(f"shift {op} r/m{bits}, cl", [f"{op} {dst}, cl"],
                                   [c_reg_part(ECX, lo, hi)], undef=undef)
        # Count zero must leave the flags of an earlier instruction intact.
        for op in ("shl", "shr", "sar", "rol", "rcr"):
            self.flags("shift count 0 keeps flags", ["cmp eax, ebx", f"{op} edx, cl"], [c_reg_part(ECX, 0, 0)],
                       all_branches=True)
            self.flags("shift count 0 keeps flags", ["cmp eax, ebx", f"{op} edx, 0"], all_branches=True)

    def double_shifts(self):
        for op in ("shld", "shrd"):
            for dst in ("eax", f"dword ptr [{hb(A)}]"):
                for n in (0, 1, 2, 8, 16, 31):
                    self.flags(f"{op} r/m32, r32, imm", [f"{op} {dst}, ebx, {n}"], undef=undefined_flags(op, 32, n))
                for lo, hi in [(0, 0), (1, 1), (2, 31), (32, 63)]:
                    undef = set()
                    for c in range(lo, hi + 1):
                        undef |= undefined_flags(op, 32, c & 31)
                    self.flags(f"{op} r/m32, r32, cl", [f"{op} {dst}, ebx, cl"], [c_reg_part(ECX, lo, hi)],
                               undef=undef)

    def muldiv(self):
        def edge_regs(rng, st):
            for r in (EAX, EBX, ECX, EDX):
                if rng.random() < 0.5:
                    st.regs[r] = rng.choice((0, 1, 0xFFFFFFFF, 0x80000000, 0x7FFFFFFF, 0xFFFF, 0x8000, 0x7FFF, 0xFF,
                                             0x80, 0x7F, 0x10000, 0xFFFF8000, 0xFFFFFF80)) & M32
        for bits in (8, 16, 32):
            for op in ("mul", "imul"):
                for src in (REG[bits][3], f"{PTR[bits]} ptr [{hb(A)}]"):
                    self.flags(f"{op} r/m{bits}", [f"{op} {src}"], [edge_regs], undef={"sf", "zf", "pf"})
            if bits > 8:
                self.flags(f"imul r{bits}, r/m{bits}", [f"imul {REG[bits][0]}, {REG[bits][3]}"], [edge_regs],
                           undef={"sf", "zf", "pf"})
                self.flags(f"imul r{bits}, r/m{bits}", [f"imul {REG[bits][1]}, {PTR[bits]} ptr [{hb(A)}]"],
                           [edge_regs], undef={"sf", "zf", "pf"})
                for imm in (3, -1, 0x7F, -128, 1000, 0x7FFF):
                    self.flags(f"imul r{bits}, r/m{bits}, imm", [f"imul {REG[bits][0]}, {REG[bits][3]}, {imm}"],
                               [edge_regs], undef={"sf", "zf", "pf"})
            for op in ("div", "idiv"):
                reg = REG[bits][3]
                dreg = REGIDX[{8: "ebx", 16: "ebx", 32: "ebx"}[bits]]
                undef = {"cf", "of", "sf", "zf", "pf"}
                self.flags(f"{op} r/m{bits}", [f"{op} {reg}"], [c_div(bits, op == "idiv", dreg, 0, None)],
                           undef=undef)
                mo = MemOp(None, None, 1, A, bits // 8, "ds")
                self.flags(f"{op} r/m{bits}", [f"{op} {PTR[bits]} ptr [{hb(A)}]"],
                           [c_div(bits, op == "idiv", None, 0, mo)], undef=undef)
                # Overflow and division by zero: both sides must trap.
                for n, d in ((1 << (2 * bits - 1), 1 << bits) if op == "div" else (-(1 << (2 * bits - 1)), -1),
                             (5, 0)):
                    self.flags(f"{op} r/m{bits} faults", [f"{op} {reg}"], [self.dividend(bits, n, dreg, d)],
                               undef=undef, nstates=4, traps=True)
        # cdq/cbw/cwde/cwd
        for op in ("cdq", "cbw", "cwde", "cwd"):
            self.flags("sign extension", [op], [edge_regs])

    @staticmethod
    def dividend(bits, n, dreg, d):
        def f(rng, st):
            m = (1 << bits) - 1
            n2 = n & ((1 << (2 * bits)) - 1)
            lo, hi = n2 & m, n2 >> bits
            if bits == 8:
                st.regs[EAX] = (st.regs[EAX] & ~0xFFFF) | (hi << 8) | lo
            elif bits == 16:
                st.regs[EAX] = (st.regs[EAX] & ~0xFFFF) | lo
                st.regs[EDX] = (st.regs[EDX] & ~0xFFFF) | hi
            else:
                st.regs[EAX], st.regs[EDX] = lo, hi
            st.regs[dreg] = (st.regs[dreg] & ~m | (d & m)) & M32
        return f

    def bits(self):
        mid = MemOp(ESI, None, 1, 0, 4, "ds")
        for op in ("bt", "bts", "btr", "btc"):
            for bits in (16, 32):
                r0, r1 = REG[bits][0], REG[bits][1]
                self.flags(f"{op} r{bits}, r{bits}", [f"{op} {r0}, {r1}"], undef={"of", "sf", "pf"})
                for n in (0, 5, bits - 1, bits, bits + 3, 255):
                    self.flags(f"{op} r{bits}, imm", [f"{op} {r0}, {n}"], undef={"of", "sf", "pf"})
                    self.flags(f"{op} m{bits}, imm", [f"{op} {PTR[bits]} ptr [esi], {n}"], [c_ptr(mid)],
                               undef={"of", "sf", "pf"})
                for lo, hi in ((-64, 64), (-0x3FFFF, 0x3FFFF), (bits - 1, bits + 1)):
                    self.flags(f"{op} m{bits}, r{bits}", [f"{op} {PTR[bits]} ptr [esi], {r1}"],
                               [self.mid_esi, c_reg(ECX, lambda rng, lo=lo, hi=hi: rng.randint(lo, hi))],
                               undef={"of", "sf", "pf"})
        for op in ("bsf", "bsr"):
            for bits in (16, 32):
                for zero in (False, True):
                    cons = [c_reg(EBX, lambda rng: 0)] if zero else []
                    self.flags(f"{op} r{bits}, r/m{bits}", [f"{op} {REG[bits][0]}, {REG[bits][3]}"], cons,
                               undef={"cf", "of", "sf", "pf"})
        self.flags("bswap", ["bswap ecx"])

    @staticmethod
    def mid_esi(rng, st):
        st.regs[ESI] = DATA + DATA_SIZE // 2 + rng.randrange(-64, 64, 2)

    def strings(self):
        for base in ("movs", "stos", "lods", "scas", "cmps"):
            for sz, suf in ((1, "b"), (2, "w"), (4, "d")):
                for rep in ("", "rep", "repne"):
                    if rep and base in ("movs", "stos", "lods") and rep == "repne":
                        continue
                    pre = {"": "", "rep": "repe " if base in ("scas", "cmps") else "rep ", "repne": "repne "}[rep]
                    code = [f"{pre}{base}{suf}"]
                    self.flags(f"string {pre}{base}", code, [c_string(base + suf, sz, rep)], df=True,
                               all_branches=base in ("scas", "cmps"))

    def atomics(self):
        for bits in (8, 16, 32):
            r1 = REG[bits][1] if bits > 8 else "cl"
            m = f"{PTR[bits]} ptr [{hb(A)}]"
            self.flags(f"xadd r/m{bits}", [f"xadd {REG[bits][2]}, {r1}"])
            self.flags(f"xadd r/m{bits}", [f"lock xadd {m}, {r1}"])
            self.flags(f"cmpxchg r/m{bits}", [f"cmpxchg {REG[bits][2]}, {r1}"], [self.acc_equals("edx", bits)])
            self.flags(f"cmpxchg r/m{bits}", [f"lock cmpxchg {m}, {r1}"], [self.acc_equals(A, bits)])
            self.flags(f"xchg r/m{bits}", [f"xchg {m}, {r1}"])
            self.flags(f"xchg r/m{bits}", [f"xchg {REG[bits][2]}, {r1}"])
            for op in ("add", "sub", "and", "or", "xor"):
                self.flags(f"lock {op} m{bits}", [f"lock {op} {m}, {r1}"])
            for op in ("inc", "dec"):
                self.flags(f"lock {op} m{bits}", [f"lock {op} {m}"])
        # Unaligned operands: inside an aligned 8-byte word, straddling two
        # words, straddling a page. Hosts that fault on unaligned atomics
        # emulate these (--define RC_HOST_ALIGNED_ATOMICS_ONLY=1 runs that
        # code on x86-64).
        for bits, offs in ((16, (0x0F01, 0x0F07, 0x0FFF)), (32, (0x0F02, 0x0F03, 0x0F06, 0x0FFE))):
            r1 = REG[bits][1]
            for off in offs:
                a = ABS + off
                m = f"{PTR[bits]} ptr [{hb(a)}]"
                cases = [([f"lock xadd {m}, {r1}"], ()), ([f"lock cmpxchg {m}, {r1}"], [self.acc_equals(a, bits)]),
                         ([f"xchg {m}, {r1}"], ())]
                cases += [([f"lock {op} {m}, {r1}"], ()) for op in ("add", "sub", "and", "or", "xor")]
                cases += [([f"lock {op} {m}"], ()) for op in ("inc", "dec")]
                for code, cons in cases:
                    snip, masks = T.t_setcc(code, set())
                    self.add(snip, f"unaligned atomics m{bits}", f"{code[0]} | setcc", StateGen(list(cons)), masks)
        self.flags("xchg r8h", ["xchg ah, al"])
        self.flags("xchg same", ["xchg eax, eax"])
        # Same register as both operands (not used by the game).
        for code in ("xadd eax, eax", "xadd cl, cl", "xadd dx, dx", "cmpxchg eax, eax", "cmpxchg ecx, ecx",
                     "cmpxchg al, al", "xchg cl, cl"):
            self.flags("same-register atomics", [code])

    @staticmethod
    def acc_equals(dst, bits):
        def f(rng, st):
            if rng.random() < 0.5:
                return
            m = (1 << bits) - 1
            v = st.regs[EAX] & m
            if isinstance(dst, int):
                st.write(dst, v.to_bytes(bits // 8, "little"))
            else:
                st.regs[REGIDX[dst]] = (st.regs[REGIDX[dst]] & ~m) | v
        return f

    def high_bytes(self):
        for code in (["add ah, bh"], ["sub al, ah"], ["adc ah, al"], ["sbb dh, ch"], ["cmp ah, 5"], ["test ch, dh"],
                     ["inc ah"], ["dec bh"], ["neg dh"], ["not ch"], ["mov ah, ch"], ["movzx eax, ah"],
                     ["movsx ecx, bh"], ["shl bh, cl"], ["xor ah, ah"], ["and ch, 0x0f"], ["or dh, al"],
                     ["setl ah"], ["setb ch"], ["mov ax, -1"], ["mov al, 5"], ["mov ah, byte ptr [%s]" % hb(A)],
                     ["mov byte ptr [%s], dh" % hb(A)], ["cmp byte ptr [%s], bh" % hb(A)]):
            self.flags("high-byte registers", code)

    def extensions(self):
        for src in ("al", "ah", "bl", "ax", "bx", f"byte ptr [{hb(A)}]", f"word ptr [{hb(A)}]"):
            for op in ("movzx", "movsx"):
                for dst in (("eax", "ecx") if "x" not in src[-1:] or src in ("ax", "bx") else ("eax", "ecx", "cx")):
                    if (src.startswith("word") or src in ("ax", "bx")) and dst == "cx":
                        continue
                    self.flags("movzx/movsx", [f"{op} {dst}, {src}"])
            for dst in ("cx", "dx"):
                if src.startswith("byte") or src in ("al", "ah", "bl"):
                    self.flags("movzx/movsx r16", [f"movzx {dst}, {src}"])
                    self.flags("movzx/movsx r16", [f"movsx {dst}, {src}"])

    def lea(self):
        for code in ("lea eax, [ebx+ecx*8+0x7fffffff]", "lea eax, [eax+eax*4]", "lea esi, [esi-1]",
                     "lea ecx, [edx*2+0x80000000]", "lea edx, [ebp-0x10]", "lea ax, [ecx+edx]",
                     "lea edi, [esi+edi*8-4]", "lea eax, [0xfffffffc]"):
            self.flags("lea wraparound", [code])

    def flag_ops(self):
        def ah_rand(rng, st):
            st.regs[EAX] = (st.regs[EAX] & ~0xFF00) | (rng.getrandbits(8) << 8)
        self.flags("sahf", ["sahf"], [ah_rand], all_branches=True)
        self.flags("lahf", ["lahf"], gpr={EAX: ~0x1000 & M32})
        self.flags("lahf after cmp", ["cmp eax, ebx", "lahf"], gpr={EAX: ~0x1000 & M32})
        self.flags("lahf after inc", ["inc eax", "lahf"], gpr={EAX: ~0x1000 & M32})
        for code in (["cmc"], ["clc"], ["stc"], ["cmp eax, ebx", "cmc"], ["stc", "inc eax"], ["clc", "dec eax"],
                     ["cmp eax, ebx", "inc ecx"], ["cmp eax, ebx", "clc"], ["test eax, eax", "stc"],
                     ["sub eax, ebx", "cmc"]):
            self.flags("flag manipulation", code, all_branches=True)
        self.flags("cld/std", ["std"])
        self.flags("cld/std", ["cld"])
        # popf (16-bit) and pushf: low word of EFLAGS only.
        def word_flags(rng, st):
            from .harness import rand_eflags
            st.write(ESP0 + 4 - T.ESP_SHIFT, (rand_eflags(rng, True) & 0xFFFF).to_bytes(2, "little"))
        self.flags("popf/pushf 16-bit", ["popf"], [word_flags], esp=True, all_branches=True)
        snip, masks = T.t_setcc(["pushf", "pop ax"], set(), True)
        self.add(snip, "popf/pushf 16-bit", "pushf | setcc", StateGen(), masks, {EAX: ~0x10 & M32})

    def lazy_flags(self):
        """Registers and memory a flag producer read change before the
        consumer; the lazily evaluated flags must use the old values."""
        m = f"dword ptr [{hb(A)}]"
        seqs = [
            ["cmp eax, ebx", "mov eax, ecx"], ["cmp eax, ebx", "mov ebx, 7", "xchg eax, ecx"],
            ["test eax, eax", "mov eax, 0"], ["test eax, ebx", "lea eax, [eax+1]"],
            ["sub eax, ebx", "mov eax, edx"], ["add eax, ebx", "mov ebx, eax", "mov eax, 3"],
            [f"cmp {m}, eax", f"mov {m}, ebx"], [f"cmp eax, {m}", f"inc {m[:0]}dword ptr [{hb(A + 4)}]"],
            ["and eax, ebx", "push eax", "pop ebx"], ["cmp al, bl", "mov al, cl"],
            ["xor eax, eax", "mov eax, ebx"], ["neg eax", "mov eax, ecx"], ["inc eax", "mov eax, ebx"],
            ["cmp ax, bx", "mov ax, cx"], ["imul eax, ebx", "mov eax, ecx"], ["bt eax, ecx", "mov eax, 0"],
            ["sahf", "mov eax, 0"], ["shl eax, 3", "mov eax, ebx"], ["sar eax, cl", "mov eax, ebx"],
            ["cmp eax, ebx", "movzx eax, cl"], ["cmp eax, ebx", "cdq"], ["cmp eax, ebx", "lea eax, [ebx+ecx]"],
            [f"cmpxchg {m}, ecx", "mov eax, 0"], ["xadd eax, ebx", "mov ebx, 0", "mov eax, 0"],
            ["cmp eax, ebx", "setl cl", "mov eax, ecx"],
        ]
        for code in seqs:
            undef = {"sf", "zf", "pf"} if code[0].startswith("imul") else set()
            if code[0].startswith("bt"):
                undef = {"of", "sf", "pf"}
            if code[0].startswith("sar eax, cl"):
                self.flags("lazy flags: operands change before use", code, [c_reg_part(ECX, 1, 1)],
                           all_branches=True)
                continue
            if code[0].startswith("shl"):
                undef = {"of"}
            self.flags("lazy flags: operands change before use", code, undef=undef, all_branches=True)
        # Two consumers in different blocks: the second reads materialised flags.
        for prod in ("cmp eax, ebx", "test eax, ecx", "sub eax, ebx", "add eax, ebx", "dec eax"):
            for c1, c2 in (("l", "g"), ("b", "a"), ("e", "s"), ("le", "be"), ("o", "p")):
                t1, t2, d = T.label("x"), T.label("y"), T.label("z")
                lines = ["popfd", prod, f"j{c1} {t1}", f"j{c2} {t2}", f"mov byte ptr [{hb(SLOT_FLAGS)}], 1",
                         f"jmp {d}", f"{t1}:", f"mov byte ptr [{hb(SLOT_FLAGS)}], 2", f"jmp {d}", f"{t2}:",
                         f"mov byte ptr [{hb(SLOT_FLAGS)}], 3", f"{d}:", "ret"]
                self.add(Snippet(lines), "two branches on one compare", f"{prod} ; j{c1} ; j{c2}", StateGen(),
                         nstates=32)
        # sbb/adc idioms on lazily evaluated CF.
        for code in (["cmp eax, ebx", "sbb eax, eax"], ["neg eax", "sbb eax, eax"], ["cmp eax, 1", "sbb eax, -1"],
                     ["sub eax, ebx", "adc ecx, 0"], ["add eax, ebx", "adc edx, ecx"],
                     ["test eax, eax", "sbb ecx, ecx"],
                     ["shr eax, 1", "adc eax, 0"], ["bt ecx, 3", "sbb eax, eax"], ["cmp al, 0x80", "rcr eax, 1"],
                     ["sub eax, ebx", "sbb edx, ecx"], ["inc eax", "adc ebx, 0"], ["stc", "adc eax, ebx"]):
            undef = {"of", "sf", "pf"} if code[0].startswith("bt") else set()
            self.flags("carry idioms", code, undef=undef, all_branches=True)

    def misc(self):
        self.flags("xlat", ["xlatb"], [lambda rng, st: st.regs.__setitem__(EBX, DATA + rng.randrange(0x100, 0x8000))])
        self.flags("enter/leave", ["enter 0x20, 0", "leave"], esp=True)
        self.flags("enter/leave", ["mov ebp, esp", "sub esp, 0x10", "leave"], esp=True)
        self.flags("pushad/popad", ["pushad", "mov eax, 1", "mov ebx, 2", "popad"], esp=True)
        self.flags("push/pop", ["push eax", "push dword ptr [%s]" % hb(A), "pop ecx", "pop dword ptr [%s]" % hb(A + 8)],
                   esp=True)
        self.flags("push/pop", ["push 0x12345678", "push -1", "pop eax", "pop ebx"], esp=True)
        self.flags("push/pop", ["push esp", "pop eax"], esp=True)
        self.flags("push/pop", ["pop dword ptr [esp]"], esp=True)
        self.flags("push/pop", ["push ax", "pop cx"], esp=True)
        for cc in ("o", "b", "e", "be", "s", "p", "l", "le"):
            self.flags("cmov (not used by the game)", ["cmp eax, ebx", f"cmov{cc} ecx, edx"], all_branches=False)
        for code in (["sub eax, eax"], ["xor eax, eax"], ["xor ax, ax"], ["xor al, al"], ["sub ebx, ebx"],
                     ["or eax, eax"], ["and eax, eax"], ["test eax, eax"], ["cmp eax, eax"], ["sbb eax, eax"],
                     ["adc eax, eax"], ["add eax, eax"]):
            self.flags("same-register idioms", code, all_branches=True)
        for bits in (8, 16, 32):
            r, m = REG[bits][2], f"{PTR[bits]} ptr [{hb(A)}]"
            for op in ("neg", "not", "inc", "dec"):
                self.flags(f"unary r/m{bits}", [f"{op} {r}"], all_branches=True)
                self.flags(f"unary r/m{bits}", [f"{op} {m}"])
            for op in ("adc", "sbb", "add", "sub", "cmp", "and", "or", "xor", "test"):
                self.flags(f"binary r/m{bits}", [f"{op} {r}, {REG[bits][3]}"])
                self.flags(f"binary r/m{bits}", [f"{op} {m}, {REG[bits][3]}"])
                imm = {8: 0x80, 16: 0x8000, 32: -1}[bits]
                self.flags(f"binary r/m{bits}", [f"{op} {r}, {imm}"])

    def control(self):
        """Loops, jecxz, calls through every form, ret n and switch tables."""
        for op in ("loop", "loope", "loopne", "jecxz"):
            t, d = T.label("t"), T.label("d")
            pre = ["cmp eax, ebx"] if op in ("loope", "loopne") else []
            lines = ["popfd"] + pre + [f"{op} {t}", f"mov byte ptr [{hb(SLOT_FLAGS)}], 1", f"jmp {d}", f"{t}:",
                                       f"mov byte ptr [{hb(SLOT_FLAGS)}], 2", f"{d}:", "ret"]
            gen = StateGen([c_reg(ECX, lambda rng: rng.choice((0, 1, 2, 3, 0xFFFFFFFF)))])
            self.add(Snippet(lines), f"{op}", op, gen)
        # A counted loop.
        t = T.label("l")
        lines = ["popfd", "xor eax, eax", f"{t}:", "add eax, ecx", f"loop {t}", "ret"]
        self.add(Snippet(lines), "loop", "loop sum", StateGen([c_reg(ECX, lambda rng: rng.randint(1, 20))]))
        # Calls. The callees are separate snippets (functions) that both
        # sides run; they are not tests themselves.
        stub = stub_snippet(["add eax, 0x11", "ret"])
        stub2 = stub_snippet(["add eax, ebx", "ret 8"])
        calls = [
            ([f"call {stub_label(stub)}"], StateGen()),
            (["push 1", "push 2", f"call {stub_label(stub2)}"], StateGen()),
            ([f"mov ecx, offset {stub_label(stub)}", "call ecx"], StateGen()),
            ([f"mov dword ptr [{hb(A)}], offset {stub_label(stub)}", f"call dword ptr [{hb(A)}]"], StateGen()),
            ([f"mov dword ptr [esi+8], offset {stub_label(stub)}", "call dword ptr [esi+8]"],
             StateGen([c_ptr(MemOp(ESI, None, 1, 8, 4, "ds"))])),
        ]
        for code, gen in calls:
            snip = Snippet(["popfd"] + T.save_esp(True) + code + T.restore_esp(True) + ["ret"])
            snip.deps = [stub, stub2]
            self.add(snip, "call", " ; ".join(code), gen, nstates=16)
        # ret n
        for n in (0, 4, 8, 0x10):
            lines = ["popfd", f"ret {n}"] if n else ["popfd", "ret"]
            self.add(Snippet(lines), "ret imm16", f"ret {n}", StateGen(), nstates=8)
        # A switch table resolved from `cmp reg, N; ja default; jmp [reg*4+table]`.
        tbl, dflt = T.label("tbl"), T.label("def")
        cases = [T.label("c") for _ in range(5)]
        lines = ["popfd", "cmp eax, 4", f"ja {dflt}", f"jmp dword ptr [eax*4+{tbl}]"]
        for k, c in enumerate(cases):
            lines += [f"{c}:", f"mov ecx, {k + 10}", "ret"]
        lines += [f"{dflt}:", "mov ecx, 99", "ret", ".p2align 2", f"{tbl}:"] + [f".long {c}" for c in cases]
        self.add(Snippet(lines), "switch table", "jmp [eax*4+table]",
                 StateGen([c_reg(EAX, lambda rng: rng.choice((0, 1, 2, 3, 4, 5, 0xFFFFFFFF)))]))
        # Switches with a compare that does not bound the index on every path
        # to the jump: all four entries of the table are reachable. Each body
        # gets the table and default labels and ends in the jump.
        a = hb(A)

        def join(tbl, dflt):
            disp, other = T.label("disp"), T.label("other")
            return ["test ebx, ebx", f"jnz {other}", "cmp eax, 1", f"ja {dflt}", f"{disp}:",
                    f"jmp dword ptr [eax*4+{tbl}]", f"{other}:", "and eax, 3", f"jmp {disp}"]

        def slot_write(*write):
            return lambda tbl, dflt: [f"mov dword ptr [{a}], eax", f"cmp dword ptr [{a}], 1", f"ja {dflt}", *write,
                                      f"mov ecx, dword ptr [{a}]", f"jmp dword ptr [ecx*4+{tbl}]"]

        def base_write(tbl, dflt):
            return ["and eax, 3", "mov dword ptr [esi], eax", "mov dword ptr [esi+4], 0", "cmp dword ptr [esi+4], 1",
                    f"ja {dflt}", "sub esi, 4", "mov ecx, dword ptr [esi+4]", f"jmp dword ptr [ecx*4+{tbl}]"]

        def push(tbl, dflt):
            return ["and eax, 3", "mov dword ptr [esp+4], eax", "mov dword ptr [esp+8], 0", "cmp dword ptr [esp+8], 1",
                    f"ja {dflt}", "push ebx", "mov ecx, dword ptr [esp+8]", f"jmp dword ptr [ecx*4+{tbl}]"]

        index = c_reg(EAX, lambda rng: rng.choice((0, 1, 2, 3, 4, 5, 0xFFFFFFFF)))
        switches = [
            ("cmp on one path to a join", join, [c_reg(EBX, lambda rng: rng.choice((0, 1)))], False),
            ("inc [slot] after cmp", slot_write(f"inc dword ptr [{a}]"), [], False),
            ("add [slot], 2 after cmp", slot_write(f"add dword ptr [{a}], 2"), [], False),
            ("pop [slot] after cmp", slot_write("push 3", f"pop dword ptr [{a}]"), [], True),
            ("mov [slot], imm after cmp", slot_write(f"mov dword ptr [{a}], 3"), [], False),
            ("base register changed after cmp", base_write, [c_ptr(MemOp(ESI, None, 1, 0, 8, "ds"))], False),
            ("push after cmp [esp+8]", push, [], True),
        ]
        for desc, body, gen, stack in switches:
            tbl, dflt, done = T.label("tbl"), T.label("def"), T.label("done")
            cases = [T.label("c") for _ in range(4)]
            lines = ["popfd"] + T.save_esp(stack) + body(tbl, dflt)
            for k, c in enumerate(cases):
                lines += [f"{c}:", f"mov edx, {k + 10}", f"jmp {done}"]
            lines += [f"{dflt}:", "mov edx, 99", f"{done}:"] + T.restore_esp(stack) + ["ret", ".p2align 2", f"{tbl}:"]
            lines += [f".long {c}" for c in cases] + [".long 0"]
            self.add(Snippet(lines), "switch bound", desc, StateGen([index] + gen))

    def nonlocal_jumps(self):
        """Jumps that resume a function further up the call stack: longjmp to
        a setjmp return address, an SEH __except block called the way
        _except_handler3 calls it, a C++ catch continuation jumped to the way
        _JumpToContinuation does. The jumping code imitates MSVC's CRT."""
        buf, obs = hb(ABS + 0x200), ABS + 0x600
        sj = stub_snippet(["mov edx, dword ptr [esp+4]", "mov dword ptr [edx], ebp", "mov dword ptr [edx+4], ebx",
                           "mov dword ptr [edx+8], edi", "mov dword ptr [edx+12], esi", "mov dword ptr [edx+16], esp",
                           "mov eax, dword ptr [esp]", "mov dword ptr [edx+20], eax", "xor eax, eax", "ret"])
        sj.symbol = "__setjmp3"
        lj = stub_snippet(["mov edx, dword ptr [esp+4]", "mov eax, dword ptr [esp+8]", "mov ebp, dword ptr [edx]",
                           "mov ebx, dword ptr [edx+4]", "mov edi, dword ptr [edx+8]", "mov esi, dword ptr [edx+12]",
                           "cmp eax, 1", "adc eax, 0", "mov esp, dword ptr [edx+16]", "add esp, 4",
                           "jmp dword ptr [edx+20]"])
        # longjmp(buf, ecx) two calls down if the caller's edx was odd.
        deep = stub_snippet([])
        skip = stub_label_next()
        deep.lines += [f"test byte ptr [{hb(obs + 12)}], 1", f"jz {skip}", "push ecx", f"push {buf}",
                       f"call {stub_label(lj)}", f"{skip}:", "ret"]
        mid = stub_snippet(["push esi", f"call {stub_label(deep)}", "pop esi", "ret"])

        def jumper(rng, st):
            st.regs[ECX] = rng.choice((0, 1, 5, rng.getrandbits(32)))

        def top(fn: Snippet, deps: list[Snippet]) -> Snippet:
            snip = Snippet(["popfd"] + T.save_esp(True) + [f"call {stub_label(fn)}"] + T.restore_esp(True) + ["ret"])
            snip.deps = [fn] + deps
            return snip

        for frame in (True, False):
            fn = stub_snippet([])
            res = stub_label_next()
            fn.lines += (["push ebp", "mov ebp, esp"] if frame else []) + [
                "push ebx", "push esi", "push edi", f"mov dword ptr [{hb(obs + 12)}], edx", "mov ebx, 0x1234",
                "mov esi, edx",
                f"push {buf}", f"call {stub_label(sj)}", "add esp, 4", "test eax, eax", f"jnz {res}",
                "mov ebx, 7", "mov esi, 8", "mov edi, 9", f"call {stub_label(mid)}", "mov eax, 0x55",
                f"{res}:", "add eax, ebx", "add eax, esi", "pop edi", "pop esi", "pop ebx"] + (
                ["pop ebp"] if frame else []) + ["ret"]
            self.add(top(fn, [sj, lj, deep, mid]), "non-local jump",
                     f"longjmp to setjmp {'with' if frame else 'without'} a frame pointer", StateGen([jumper]))

        # Recursion: every activation calls setjmp, the innermost one
        # longjmps to the one at depth esi. Inner activations are entered
        # above the esp that setjmp saved (its arguments were popped), so
        # esp at the jump is inside the next inner activation's frame.
        def depths(rng, st):
            st.regs[EDI] = rng.randint(0, 5)
            st.regs[ESI] = rng.randint(0, st.regs[EDI])

        for frame in (True, False):
            rec = stub_snippet([])
            res, out, bottom = stub_label_next(), stub_label_next(), stub_label_next()
            rec.lines += (["push ebp", "mov ebp, esp"] if frame else []) + [
                "mov eax, edi", "shl eax, 5", f"add eax, {buf}", "push 0",
                "push eax", f"call {stub_label(sj)}", "add esp, 8", "test eax, eax", f"jnz {res}",
                "test edi, edi", f"jz {bottom}", "dec edi", f"call {stub_label(rec)}", "inc edi",
                "lea eax, [eax+edi+0x100]", f"jmp {out}",
                f"{bottom}:", "mov eax, esi", "shl eax, 5", f"add eax, {buf}", "push ecx", "push eax",
                f"call {stub_label(lj)}",
                f"{res}:", f"mov dword ptr [edi*4+{hb(obs)}], eax", "lea eax, [eax+edi*8]",
                f"{out}:"] + (["mov esp, ebp", "pop ebp"] if frame else []) + ["ret"]
            self.add(top(rec, [sj, lj]), "non-local jump",
                     f"longjmp to an outer activation of a recursive function "
                     f"{'with' if frame else 'without'} a frame pointer", StateGen([jumper, depths]))

        # SEH: a scope table with an __except block (filter and handler) and
        # a nested __finally block (no filter). The "dispatcher" calls the
        # filter, the __finally block and the __except block with ebp set to
        # the frame, as _except_handler3 does; only the last one resumes.
        filt = stub_snippet([f"mov dword ptr [{hb(obs)}], ebp", "mov eax, 1", "ret"])
        fin = stub_snippet([f"add dword ptr [{hb(obs + 4)}], 1", "ret"])
        raiser = stub_snippet([])
        skip = stub_label_next()
        raiser.lines += ["test ecx, ecx", f"jz {skip}", "push ebp", "push ebx", "push esi", "push edi",
                         "mov ebx, dword ptr fs:[0]", "mov edi, dword ptr [ebx+8]",
                         "push ebp", "lea ebp, [ebx+16]", "call dword ptr [edi+4]", "pop ebp",
                         "push ebp", "lea ebp, [ebx+16]", "call dword ptr [edi+20]", "pop ebp",
                         "lea ebp, [ebx+16]", "call dword ptr [edi+8]", f"{skip}:", "ret"]
        fn = stub_snippet([])
        handler, done, table = stub_label_next(), stub_label_next(), stub_label_next()
        fn.lines += ["push ebp", "mov ebp, esp", "push -1", f"push offset {table}", f"push offset {stub_label(fin)}",
                     "mov eax, dword ptr fs:[0]", "push eax", "mov dword ptr fs:[0], esp", "sub esp, 8", "push ebx",
                     "push esi", "push edi", "mov dword ptr [ebp-0x18], esp", "mov dword ptr [ebp-4], 1",
                     "mov ebx, 0x77", f"call {stub_label(raiser)}", "mov eax, ebx", f"jmp {done}",
                     f"{handler}:", "mov esp, dword ptr [ebp-0x18]", "lea eax, [ebx+2]",
                     f"{done}:", "mov dword ptr [ebp-4], -1", "mov ecx, dword ptr [ebp-0x10]",
                     "mov dword ptr fs:[0], ecx", "pop edi", "pop esi", "pop ebx", "mov esp, ebp", "pop ebp", "ret",
                     ".p2align 2", f"{table}:", f".long -1, {stub_label(filt)}, {handler}",
                     f".long 0, 0, {stub_label(fin)}"]
        self.add(top(fn, [raiser, filt, fin]), "non-local jump", "SEH __except block called by the dispatcher",
                 StateGen([jumper]))

        # C++: the catch block returns its continuation, the "dispatcher"
        # jumps there with esp and ebp of the frame.
        cont = stub_label_next()
        catch = stub_snippet([f"mov dword ptr [{hb(obs + 8)}], ebp", f"mov eax, offset {cont}", "ret"])
        thrower = stub_snippet([])
        skip, handlers = stub_label_next(), stub_label_next()
        thrower.lines += ["test ecx, ecx", f"jz {skip}", "push ebp", "push ebx", "push esi", "push edi",
                          "mov ebx, dword ptr fs:[0]", "push ebp", "lea ebp, [ebx+12]",
                          f"call dword ptr [{handlers}+12]", "pop ebp", "mov ecx, dword ptr [ebx]",
                          "mov dword ptr fs:[0], ecx", "mov esp, dword ptr [ebx-4]", "lea ebp, [ebx+12]", "jmp eax",
                          f"{skip}:", "ret"]
        fn = stub_snippet([])
        done, ehstub, funcinfo, unwind, trymap = (stub_label_next() for _ in range(5))
        fn.lines += ["push ebp", "mov ebp, esp", "push -1", f"push offset {ehstub}", "mov eax, dword ptr fs:[0]",
                     "push eax", "mov dword ptr fs:[0], esp", "sub esp, 4", "push ebx", "push esi", "push edi",
                     "mov dword ptr [ebp-0x10], esp", "mov dword ptr [ebp-4], 0", "mov ebx, 0x99",
                     f"call {stub_label(thrower)}", "mov eax, 1", f"jmp {done}",
                     f"{cont}:", "lea eax, [ebx+3]",
                     f"{done}:", "mov dword ptr [ebp-4], -1", "mov ecx, dword ptr [ebp-0xc]",
                     "mov dword ptr fs:[0], ecx", "pop edi", "pop esi", "pop ebx", "mov esp, ebp", "pop ebp", "ret",
                     f"{ehstub}:", f"mov eax, offset {funcinfo}", f"jmp {done}",
                     ".p2align 2", f"{funcinfo}:", f".long 0x19930520, 1, {unwind}, 1, {trymap}, 0, 0",
                     f"{unwind}:", ".long -1, 0", f"{trymap}:", f".long 0, 0, 1, 1, {handlers}",
                     f"{handlers}:", f".long 0, 0, 0, {stub_label(catch)}"]
        self.add(top(fn, [thrower, catch]), "non-local jump", "C++ catch continuation", StateGen([jumper]))

    def far_returns(self):
        """Returns that pop another return address than the caller's call
        pushed. jgl's CRT exp helper pops its own for huge arguments, so its
        ret returns to its caller's caller."""
        def odd(rng, st):
            st.regs[ECX] = rng.getrandbits(32)

        def top(fn: Snippet, deps: list[Snippet], args: list[str] = ()) -> Snippet:
            snip = Snippet(["popfd"] + T.save_esp(True) + list(args) + [f"call {stub_label(fn)}"]
                           + T.restore_esp(True) + ["ret"])
            snip.deps = [fn] + deps
            return snip

        # Pops its own return address when ecx is odd, like the exp helper.
        helper = stub_snippet([])
        own = stub_label_next()
        helper.lines += ["test cl, 1", f"jz {own}", "pop eax", "fld1", "mov edx, 0x77", "ret",
                         f"{own}:", "mov edx, 0x11", "ret"]
        caller = stub_snippet(["mov ebx, 1", f"call {stub_label(helper)}", "mov ebx, 2", "add eax, 5", "ret"])
        self.add(top(caller, [helper]), "far return", "ret to the caller's caller", StateGen([odd]))

        # Both paths reach one ret, the popping one found first or second.
        helper = stub_snippet([])
        own = stub_label_next()
        helper.lines += ["test cl, 1", f"jz {own}", "pop eax", "mov edx, 0x66", f"{own}:", "ret"]
        caller = stub_snippet(["mov ebx, 1", f"call {stub_label(helper)}", "mov ebx, 2", "add eax, 5", "ret"])
        self.add(top(caller, [helper]), "far return", "shared ret, own path first", StateGen([odd]))
        helper = stub_snippet([])
        own, ret = stub_label_next(), stub_label_next()
        helper.lines += ["test cl, 1", f"jz {own}", "pop eax", "mov edx, 0x66", f"jmp {ret}", f"{own}:",
                         "mov edx, 0x22", f"{ret}:", "ret"]
        caller = stub_snippet(["mov ebx, 1", f"call {stub_label(helper)}", "mov ebx, 2", "add eax, 5", "ret"])
        self.add(top(caller, [helper]), "far return", "shared ret, popping path first", StateGen([odd]))

        helper = stub_snippet(["pop eax", "pop eax", "mov edx, 0x99", "ret"])
        mid = stub_snippet(["mov esi, 3", f"call {stub_label(helper)}", "mov esi, 4", "ret"])
        outer = stub_snippet(["mov edi, 5", f"call {stub_label(mid)}", "mov edi, 6", "ret"])
        self.add(top(outer, [mid, helper]), "far return", "ret two calls up", StateGen([odd]))

        helper = stub_snippet(["pop eax", "mov edx, 0x55", "ret 4"])
        caller = stub_snippet([f"call {stub_label(helper)}", "mov ebx, 2", "ret 4"])
        self.add(top(caller, [helper], ["push 0x1234"]), "far return", "ret 4 to the caller's caller",
                 StateGen([odd]))

        # Also entered by a tail jump, after which its ret leaves the call
        # that called the jumping function.
        helper = stub_snippet([])
        own = stub_label_next()
        helper.lines += ["test cl, 1", f"jz {own}", "pop eax", "mov edx, 0x44", "ret", f"{own}:", "ret"]
        mid = stub_snippet(["mov ebx, 9", f"jmp {stub_label(helper)}"])
        plain = stub_snippet(["push ecx", "xor ecx, ecx", f"call {stub_label(helper)}", "pop ecx", "ret"])
        outer = stub_snippet([f"call {stub_label(plain)}", f"call {stub_label(mid)}", "mov ebx, 10", "ret"])
        self.add(top(outer, [mid, plain, helper]), "far return", "ret after a tail jump to the caller's caller",
                 StateGen([odd]))

    def flag_passing(self):
        """Flags passed between functions in c.rflags (emit.analyze_flags):
        returned by a callee, also through its tail jumps, and read on entry
        by a callee, also through tail jumps, conditional tail jumps and
        functions that pass them on without writing them."""
        flag_stub = stub_snippet(["cmp eax, ebx", "ret"])  # returns its result in the flags

        def compare_edges(rng, st):
            """eax and ebx equal (ZF) in half the states, and in a quarter
            such that `cmp eax, ebx` overflows (OF), which random values
            rarely do, either way round (CF clear or set)."""
            r = rng.random()
            if r < 0.5:
                st.regs[EBX] = st.regs[EAX] = rng.choice((0, st.regs[EAX]))
            elif r < 0.75:
                neg, pos = 0x80000000 | rng.getrandbits(8), 0x40000000 | rng.getrandbits(24)
                st.regs[EAX], st.regs[EBX] = (neg, pos) if rng.random() < 0.5 else (pos, neg)

        def call_and_branch(callee: Snippet, cc: str) -> list[str]:
            t, d = T.label("t"), T.label("d")
            return ["popfd", f"call {stub_label(callee)}", f"j{cc} {t}", f"mov byte ptr [{hb(SLOT_FLAGS)}], 1",
                    f"jmp {d}", f"{t}:", f"mov byte ptr [{hb(SLOT_FLAGS)}], 2", f"{d}:", "ret"]

        for cc in CCS:
            snip = Snippet(call_and_branch(flag_stub, cc))
            snip.deps = [flag_stub]
            self.add(snip, "flags returned by a callee", f"call cmp-stub ; j{cc}", StateGen(), nstates=24)
        # The callee reaches a flag-returning stub through a tail jump, a
        # chain of two, or a conditional tail jump whose other path returns
        # flags of its own: every function on the way must return flags.
        # The stubs are not called directly anywhere, so only the tail jumps
        # make them return flags. `inc` leaves CF alone, so its stub returns
        # the CF that the jump to it passed in.
        tail_stub = stub_snippet(["cmp eax, ebx", "ret"])
        inc_stub = stub_snippet(["inc ecx", "ret"])
        to_stub = stub_snippet([f"jmp {stub_label(tail_stub)}"])
        via = stub_snippet(["mov ecx, 5", f"jmp {stub_label(tail_stub)}"])
        chain = stub_snippet([f"jmp {stub_label(to_stub)}"])
        cond = stub_snippet(["test edx, 1", f"jnz {stub_label(tail_stub)}", "cmp ebx, eax", "ret"])
        partial = stub_snippet(["cmp eax, ebx", f"jmp {stub_label(inc_stub)}"])
        for name, deps in (("jmp cmp-stub", [to_stub, tail_stub]), ("mov ; jmp cmp-stub", [via, tail_stub]),
                           ("jmp (jmp cmp-stub)", [chain, to_stub, tail_stub]),
                           ("test ; jnz cmp-stub ; cmp ; ret", [cond, tail_stub]),
                           ("cmp ; jmp inc-stub", [partial, inc_stub])):
            for cc in CCS:
                snip = Snippet(call_and_branch(deps[0], cc))
                snip.deps = deps
                self.add(snip, "flags returned through a tail jump", f"call ({name}) ; j{cc}",
                         StateGen([compare_edges]), nstates=24)

        # Flags set before a call and read at the callee's entry (MSVC's
        # __chkesp after `cmp esi, esp`), and flags returned by one callee and
        # read at the entry of the next (the CRT's _fload_withFB followed by
        # its _trandisp helpers).
        jne_reader = stub_snippet([f"jne {stub_label_next()}", "mov ecx, 1", "ret", f"{stub_label_cur()}:",
                                   "mov ecx, 2", "ret"])
        # Reads every modelled flag, so that a conditional tail jump, which
        # is taken only for some values of the flags, leaves others to check.
        set_reader = stub_snippet(["setb cl", "sete ch", "sets dl", "seto dh", "setp bl", "ret"])
        # These pass the flags on to the reader without writing them, so they
        # read them on entry too (analyze_flags' fixed point). They are laid
        # out before the reader, so analyze_flags visits them before it knows
        # what the reader reads, and has to come back to them.
        mid_call = stub_snippet(["mov esi, 1", f"call {stub_label(set_reader)}", "ret"])
        mid_tail = stub_snippet(["lea esi, [esi+1]", f"jmp {stub_label(set_reader)}"])
        mid_cc = stub_snippet([f"jae {stub_label(set_reader)}", "mov ecx, 3", "ret"])
        mid_two = stub_snippet(["mov edi, esi", f"call {stub_label(mid_call)}", "ret"])
        mids = [mid_two, mid_call, mid_tail, mid_cc]

        def calls(code: list[str]) -> list[str]:
            return ["popfd"] + T.save_esp(True) + code + T.restore_esp(True) + ["ret"]

        def add(group: str, lines: list[str], deps: list[Snippet], desc: str):
            snip = Snippet(lines)
            snip.deps = deps
            self.add(snip, group, desc, StateGen([compare_edges]), nstates=32)

        prods = ("cmp eax, ebx", "test eax, eax", "sub eax, ebx", "stc")
        for prod in prods:
            add("flags read at callee entry", calls([prod, f"call {stub_label(jne_reader)}"]), [jne_reader],
                f"{prod} ; call jne-stub")
            add("flags read at callee entry", calls([prod, f"call {stub_label(set_reader)}"]),
                mids + [set_reader], f"{prod} ; call setcc-stub")
        add("flags read at callee entry", calls([f"call {stub_label(flag_stub)}", f"call {stub_label(jne_reader)}"]),
            [flag_stub, jne_reader], "call cmp-stub ; call jne-stub")
        add("flags read at callee entry", calls([f"call {stub_label(flag_stub)}", f"call {stub_label(set_reader)}"]),
            [flag_stub] + mids + [set_reader], "call cmp-stub ; call setcc-stub")
        # A reader that calls itself with flags set in another block.
        rec = stub_snippet([])
        done, inner = stub_label_next(), stub_label_next()
        rec.lines += [f"jne {done}", "inc ecx", "dec edi", f"jz {done}", "cmp ecx, edx", f"jmp {inner}", f"{inner}:",
                      f"call {stub_label(rec)}", f"{done}:", "ret"]

        def depth(rng, st):
            st.regs[EDI] = rng.randint(1, 6)
            if rng.random() < 0.5:
                st.regs[EDX] = (st.regs[ECX] + rng.randint(1, 4)) & M32

        snip = Snippet(calls(["cmp eax, ebx", f"call {stub_label(rec)}"]))
        snip.deps = [rec]
        self.add(snip, "flags read at callee entry", "cmp eax, ebx ; call recursive jne-stub",
                 StateGen([compare_edges, depth]), nstates=32)
        # The same through a tail jump, and through conditional tail jumps.
        # Only the setcc stub follows jne and je, which leave it the flags
        # other than ZF to check. After `test`, CF and OF are clear, so jb
        # and jo would never jump.
        for prod in ("cmp eax, ebx", "test eax, eax"):
            ccs = ("b", "ae", "l", "ge", "o", "no") if prod.startswith("cmp") else ("ae", "l", "ge", "s", "ns", "no")
            for reader, rname in ((jne_reader, "jne-stub"), (set_reader, "setcc-stub")):
                deps = [reader] if reader is jne_reader else mids + [reader]
                add("flags read at tail-jump target", ["popfd", prod, f"jmp {stub_label(reader)}"], deps,
                    f"{prod} ; jmp {rname}")
                for cc in ccs if reader is jne_reader else ccs + ("ne", "e"):
                    add("flags read at tail-jump target",
                        ["popfd", prod, f"j{cc} {stub_label(reader)}", "mov ecx, 3", "ret"], deps,
                        f"{prod} ; j{cc} {rname}")
        # Through functions that do not write the flags they pass on.
        for prod in prods:
            for mid, name in ((mid_call, "mov ; call setcc-stub"), (mid_tail, "lea ; jmp setcc-stub"),
                              (mid_cc, "jae setcc-stub"), (mid_two, "mov ; call (mov ; call setcc-stub)")):
                add("flags read on entry by a callee's callee", calls([prod, f"call {stub_label(mid)}"]),
                    mids + [set_reader], f"{prod} ; call ({name})")
            add("flags read on entry by a callee's callee", ["popfd", prod, f"jmp {stub_label(mid_call)}"],
                mids + [set_reader], f"{prod} ; jmp (mov ; call setcc-stub)")

    def generate(self) -> list[Test]:
        for f in (self.shifts, self.double_shifts, self.muldiv, self.bits, self.strings, self.atomics,
                  self.high_bytes, self.extensions, self.lea, self.flag_ops, self.lazy_flags, self.misc,
                  self.control, self.flag_passing, self.nonlocal_jumps, self.far_returns, self.wild_memory,
                  self.system_flags):
            f()
        return self.tests

    def wild_memory(self):
        """Accesses anywhere in the address space: the driver maps such pages
        on demand on both sides, so these states are compared, not trapped.
        An access at 0xfffffffe wraps around to page 0."""
        anywhere = [c_reg(EBX, lambda rng: rng.getrandbits(32)), c_reg(ECX, lambda rng: rng.getrandbits(32))]
        for code in (["mov eax, dword ptr [ebx]"], ["mov dword ptr [ebx], ecx"], ["add dword ptr [ebx+0x7ffffff0], ecx"],
                     ["mov eax, dword ptr [ebx+ecx*4]", "mov dword ptr [ecx], eax"], ["mov eax, dword ptr [0]"],
                     ["mov eax, dword ptr [0xfffffffe]"], ["mov dword ptr [0xfffffffe], ecx"],
                     ["mov word ptr [0xffffffff], cx"], ["xor eax, eax", "mov ecx, dword ptr [eax+ebx]"]):
            self.add(T.t_plain(code), "wild memory", " ; ".join(code), StateGen(anywhere))

    def system_flags(self):
        """EFLAGS beyond the arithmetic flags, as user mode has them: popfd
        changes NT, AC and ID but leaves IF set and IOPL 0. The game's CPU
        probes toggle ID (cpuid present) and AC (486 or later)."""
        # pushfd leaves EFLAGS, with the unmodelled AF, in the slot below
        # the shifted stack (templates.save_esp).
        slot = {ESP0 + 4 - T.ESP_SHIFT - 4: M32 & ~AF}
        for v in (0x2, IF, IOPL, NT, AC, ID, AC | ID, IF | IOPL | NT | AC | ID, M32 & ~0x100, M32 & ~0x100 & ~IF):
            # TF (0x100) would single-step.
            for code in ([f"push {v:#x}", "popfd"], [f"push {v:#x}", "popfd", "add eax, ebx"],
                         [f"push {v:#x}", "popfd", "cmp eax, ebx", "pushfd", "pop ecx"]):
                self.system_flag_test(code, slot)
            self.system_flag_test([f"mov ax, {v & 0xFFFF:#x}", "push ax", "popf"], {})
        for bit in (ID, AC):
            probe = ["pushfd", "pop eax", "mov ecx, eax", f"xor eax, {bit:#x}", "push eax", "popfd", "pushfd",
                     "pop eax", "xor eax, ecx"]
            self.system_flag_test(probe, slot)
            self.system_flag_test(probe + ["push ecx", "popfd"], slot)

    def system_flag_test(self, code: list[str], masks: dict[int, int]):
        snip, m = T.t_setcc(code, set(), True)
        # Registers that received EFLAGS hold the initial state's random AF.
        self.add(snip, "system flags", " ; ".join(code), StateGen(), {**m, **masks}, {EAX: M32 & ~AF, ECX: M32 & ~AF})


def stub_label(s: Snippet) -> str:
    return s.name


_stubs = 0
_locals = 0


def stub_label_next() -> str:
    global _locals
    _locals += 1
    return f"stubl{_locals}"


def stub_label_cur() -> str:
    return f"stubl{_locals}"


def stub_snippet(lines: list[str]) -> Snippet:
    global _stubs
    _stubs += 1
    s = Snippet([f"stub{_stubs}:"] + lines)
    s.name = f"stub{_stubs}"
    return s


def generate(rng: random.Random) -> list[Test]:
    return Edge(rng).generate()
