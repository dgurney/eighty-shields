"""Whole game functions with their real control flow: loops, branches on
flags computed in other blocks, and calls between game functions.

A function qualifies if it and every function it calls or tail-jumps to
(directly, without imports or indirect calls) have no switch tables or
traps. The functions are copied byte for byte (relative branches stay
valid), with absolute memory operands relocated into the ABS region and call
and tail-jump targets redirected to the copies. A wrapper snippet calls the
copy with random registers (half of them pointers into DATA) and random,
pointer-rich stack arguments; registers, memory and the x87 state are
compared afterwards.
"""

from __future__ import annotations

import random

import iced_x86 as ix

from . import templates as T
from .assumptions import Checker
from .gen_forms import EXCLUDED, game_programs, game_release, relocate_absolute
from .harness import (DATA, DATA_SIZE, ECX, ESP, ESP0, OPT_FP_FILL, OPT_FUNC, OPT_NAN_ANY, OPT_SMALL_FILL, OPT_X87,
                      Snippet, StateGen, Test, byte_line, game_place)
from .isa import mem_op, mnemonic
from .values import x87_state

F = ix.FlowControl
MAX_CLOSURE = 24
MAX_BYTES = 0x3000
# How many entries after a switch table's address that are not its targets
# (an index the jump never takes) the copy's table reaches over.
SWITCH_GAP = 4


def simple(fn) -> bool:
    if fn.trap_reasons:
        return False
    for b in fn.blocks.values():
        if b.kind not in ("fall", "jmp", "jcc", "ret", "tail", "tailcc"):
            return False
        for ins in b.insns:
            i = ins.i
            if i.flow_control == F.INDIRECT_CALL:
                return False
            if i.flow_control == F.CALL and i.op0_kind != ix.OpKind.NEAR_BRANCH32:
                return False
            mn = mnemonic(i)
            if mn in EXCLUDED and mn not in ("int3",) or i.segment_prefix == ix.Register.GS:
                return False
            if mn in ("popfd", "popf"):
                return False  # may pop TF from data
    return True


# Functions that no random initial state runs to completion, so their tests
# would compare nothing: a recursion over a table of child indices (Steam
# 004450d0), and a loop through word tables reached from its arguments (Steam
# 00667790). Per release (variants.py), as are the tables below.
NEEDS_RELATED_INPUTS = {
    "steam": {("Civ3Conquests.exe", 0x004450d0), ("Civ3Conquests.exe", 0x00667790)},
    "gog": {("Civ3Conquests.exe", 0x00443300), ("Civ3Conquests.exe", 0x00648e40)},
}


def arg_addr(k: int) -> int:
    """Stack argument k (from 1) at the called function's entry."""
    return ESP0 - T.ESP_SHIFT + 4 * k


def element_range(step: int, first: int, last: int, end: int | None = None, dest: int | None = None):
    """Arguments that delimit [first, last) and [last, end) ranges of up to 7
    `step`-byte elements in DATA: `first` and `last` are stack arguments,
    `end` a field of the object in ecx; `dest` a stack argument for a copy's
    destination or a fill's value (sometimes 0, which the copies skip). Up
    to RANGE_STEP, the object lies above the ranges and the copy."""
    def f(rng, st):
        a = DATA + rng.randrange(0x400, 0x4000, 4)
        b = a + step * rng.randrange(0, 8)
        writes = {arg_addr(first): a, arg_addr(last): b}
        if end is not None:
            st.regs[ECX] = DATA + rng.randrange(0xC000, DATA_SIZE - 0x400, 4)
            writes[st.regs[ECX] + end] = b + step * rng.randrange(0, 8)
        if dest is not None:
            writes[arg_addr(dest)] = 0 if rng.random() < 0.125 else DATA + rng.randrange(0x400, 0x4000, 4)
        for addr, v in writes.items():
            st.write(addr, v.to_bytes(4, "little"))
    return f


def small_values(array: int, count: int, below: int):
    """Stack arguments `array` and `count` for 1 to 319 words in DATA, each
    below `below` (Huffman code lengths, which index a table)."""
    def f(rng, st):
        a = DATA + rng.randrange(0x400, 0x4000, 4)
        n = rng.randrange(1, 320)
        st.write(arg_addr(array), a.to_bytes(4, "little"))
        st.write(arg_addr(count), n.to_bytes(4, "little"))
        st.write(a, b"".join(rng.randrange(below).to_bytes(4, "little") for _ in range(n)))
    return f


# A multiple of the element sizes 1 to 8, 10, 12, 14, 16 and 0x348 (840).
RANGE_STEP = 1680

# Functions whose loops end only for related arguments: random states would
# almost never compare more than an empty loop, and with many seeds not even
# that. Most loop over element ranges (std::vector's erase, and copies and
# fills of ranges, whose third argument is the destination, its end for
# backward copies, or the value); jgl's Huffman table builder counts code
# lengths into a table of 16.
EXE = "Civ3Conquests.exe"
RELATED_INPUTS = {
    "steam": {
        (EXE, 0x004280c0): element_range(8, 1, 2, end=8),
        (EXE, 0x004b2300): element_range(0x348, 1, 2, dest=3),
        (EXE, 0x004b2370): element_range(0x348, 1, 2, dest=3),
        (EXE, 0x004b2480): element_range(0x348, 1, 2, dest=3),
        (EXE, 0x004b25c0): element_range(0x348, 1, 2, dest=3),
        (EXE, 0x004f62b0): element_range(4, 1, 2),
        (EXE, 0x004f6ac0): element_range(12, 1, 2, end=8),
        (EXE, 0x004f6c00): element_range(12, 1, 2, dest=3),
        (EXE, 0x004f6d40): element_range(12, 1, 2, dest=3),
        (EXE, 0x004f6d80): element_range(12, 1, 2, dest=3),
        (EXE, 0x004f9df0): element_range(4, 1, 2, end=8),
        (EXE, 0x004f9e40): element_range(4, 1, 2, dest=3),
        (EXE, 0x00599760): element_range(8, 1, 2, dest=3),
        ("jgl.dll", 0x10063a88): small_values(1, 2, 16),
    },
    # The same functions in GOG's binaries (python -m recomp.match).
    "gog": {
        (EXE, 0x00426990): element_range(8, 1, 2, end=8),
        (EXE, 0x004ab450): element_range(0x348, 1, 2, dest=3),
        (EXE, 0x004ab4c0): element_range(0x348, 1, 2, dest=3),
        (EXE, 0x004ab5c0): element_range(0x348, 1, 2, dest=3),
        (EXE, 0x004ab6b0): element_range(0x348, 1, 2, dest=3),
        (EXE, 0x004ed380): element_range(4, 1, 2),
        (EXE, 0x004edb80): element_range(12, 1, 2, end=8),
        (EXE, 0x004edcc0): element_range(12, 1, 2, dest=3),
        (EXE, 0x004eddf0): element_range(12, 1, 2, dest=3),
        (EXE, 0x004ede30): element_range(12, 1, 2, dest=3),
        (EXE, 0x004f0cd0): element_range(4, 1, 2, end=8),
        (EXE, 0x004c1e90): element_range(4, 1, 2, dest=3),
        (EXE, 0x0058c330): element_range(8, 1, 2, dest=3),
        ("jgl.dll", 0x10065e78): small_values(1, 2, 16),
    },
}


def entry_problem(fn, ch: Checker, frame_lea: bool = False) -> str | None:
    """Why the wrapper cannot call `fn`, if it cannot: case labels and
    epilogues of other functions that the code-pointer scan found run on
    their parent's frame, and some code leaves non-locally. With
    `frame_lea`, `lea esp, [ebp+n]` with ebp known (an epilogue of a frame
    with an exception registration) does not count as loading esp from
    memory."""
    ch.stack(fn)
    if any(d != 0 for d, _ in ch.ret_deltas.get(fn.entry, ())):
        return "returns through another stack slot"
    state = {fn.entry: (0, None)}
    work = [fn.entry]
    while work:
        b = fn.blocks.get(work.pop())
        if b is None:
            continue
        esp, ebp = state[b.start]
        for ins in b.insns:
            if ins is b.last and b.kind in ("ret", "tail", "tailcc"):
                break
            i = ins.i
            frame = frame_lea and ins.mn == "lea" and i.memory_base == ix.Register.EBP and \
                i.memory_index == ix.Register.NONE and ebp is not None
            if i.op_count == 2 and i.op0_kind == ix.OpKind.REGISTER and i.op0_register == ix.Register.ESP \
                    and i.op1_kind == ix.OpKind.MEMORY and not frame or \
                    ins.mn == "pop" and i.op0_register == ix.Register.ESP:
                return "loads esp from memory"
            esp, ebp = (None, None) if ch.depths.is_chkstk_call(i) else ch.depths.step(i, ins.mn, esp, ebp)
            if esp is not None and esp > 0:
                return "pops its return address"
        for t in b.succs:
            if t not in state:
                state[t] = (esp, ebp)
                work.append(t)
    return None


def targets(fn) -> set[int]:
    """The functions `fn` calls or tail-jumps to."""
    return set(fn.calls) | {b.target for b in fn.blocks.values() if b.kind in ("tail", "tailcc")}


def collect(game_dir: str):
    """{(module, entry): function_info(...)} for every function whose closure
    of callees and tail-jump targets is simple."""
    out = {}
    for exe, img, prog in game_programs(game_dir):
        ok = {va for va, fn in prog.functions.items() if simple(fn)}
        changed = True
        while changed:  # drop functions that call or tail-jump to unqualified ones
            changed = False
            for va in list(ok):
                if any(t not in ok for t in targets(prog.functions[va])):
                    ok.discard(va)
                    changed = True
        ch = Checker(prog, exe, {})
        for va in ok:
            info = function_info(img, prog.functions[va], ch)
            if info is not None:
                out[(exe, va)] = info
    return out


def function_info(img, fn, ch: Checker, relocate=None, max_bytes: int = MAX_BYTES, frame_lea: bool = False,
                  pointers: frozenset[int] = frozenset()):
    """(lo, bytes, branches{offset: (opcode, target)}, has_x87, globals, entry
    problem or None, tables{offset: [target, ...]}, starts{offset: entries},
    indexes{offset: bytes}, code{offset: target}) for a copy of a function (one whose code is
    simple, or with switch tables), or None if it cannot be copied. The
    branches are the calls and tail jumps, with their opcode bytes before the
    32-bit offset. The tables are the switch tables of its `jmp
    [reg*4+table]`s, by the offset of the table's address in the jump: the
    copy has a copy of each table, of its targets in the copy (None for an
    entry that is not one), and the table's address is that of the entry
    `starts` gives (0 if none), for jumps that index back from it. The
    indexes are the byte tables that a switch's index is loaded from before
    its jump (`mov cl, [eax+bytes]`, MSVC's sparse switches), by the offset of
    their address in the load: the copy has a copy of each, as far as its
    bytes are indexes of the jump's table.
    `relocate(img, instruction, bytes)` gives an instruction's bytes in the
    copy and the initial values of the globals it relocated; by default
    absolute memory operands move to the ABS region. The copy holds the bytes
    from the function's first to its last, up to `max_bytes`. `frame_lea`
    is entry_problem's. `pointers` are functions whose entries the copy
    takes as its immediates' (code), the entries of their copies instead,
    for code that calls them through a pointer it is given (the DCL's
    callbacks)."""
    lo = min(fn.blocks)
    hi = max(b.insns[-1].next for b in fn.blocks.values() if b.insns)
    if hi - lo > max_bytes:
        return None
    raw = bytearray(img.read(lo, hi - lo))
    branches = {}
    tables = {}
    starts = {}  # the entries of a table before its address, if any
    indexes = {}
    code = {}
    has_x87 = False
    globals_ = {}  # relocated address -> the game's initial bytes there
    for b in fn.blocks.values():
        if b.kind == "jmpi" and b.switch:
            # The table's entries in order, as far as they are the switch's
            # targets (the CFG resolved them, and keeps each target once).
            ins = b.last
            dec = ix.Decoder(32, img.read(ins.ip, ins.len), ip=ins.ip)
            co = dec.get_constant_offsets(dec.decode())
            table = ins.i.memory_displacement & 0xFFFFFFFF
            if co.displacement_size != 4 or not (lo <= min(b.switch) and max(b.switch) < hi):
                return None
            entries = []
            while img.contains(table + 4 * len(entries) + 3) and \
                    img.u32(table + 4 * len(entries)) in b.switch:
                entries.append(img.u32(table + 4 * len(entries)))
            # Some jumps index around their table's address rather than
            # from it: memcpy's go back from its end with a negated count,
            # or skip an entry that their index never is (`and eax, 3` for
            # 1 to 3). Entries before the address that the targets lack
            # are looked for first, then those after it beyond entries that
            # are not targets (None in the copy, which jumps never read).
            targets, found = set(b.switch), set(entries)
            before = []
            while found != targets and len(before) < len(targets) and \
                    img.contains(table - 4 * len(before) - 4) and \
                    img.u32(table - 4 * len(before) - 4) in targets:
                before.insert(0, img.u32(table - 4 * len(before) - 4))
                found.add(before[0])
            if found != targets:
                for k in range(len(entries), len(entries) + SWITCH_GAP):
                    if not img.contains(table + 4 * k + 3):
                        break
                    v = img.u32(table + 4 * k)
                    entries.append(v if v in targets else None)
                    found.add(v)
                    if found >= targets:
                        break
                while entries and entries[-1] is None:
                    entries.pop()
                while entries and img.contains(table + 4 * len(entries) + 3) and \
                        img.u32(table + 4 * len(entries)) in targets:
                    entries.append(img.u32(table + 4 * len(entries)))
            tables[ins.ip - lo + co.displacement_offset] = before + entries
            if before:
                starts[ins.ip - lo + co.displacement_offset] = len(before)
            for load in b.insns[:-1]:
                if load.i.op_count != 2 or load.i.op_kind(1) != ix.OpKind.MEMORY or \
                        load.i.memory_size != ix.MemorySize.UINT8 or load.i.memory_base == ix.Register.NONE or \
                        load.i.memory_index != ix.Register.NONE:
                    continue
                at = load.i.memory_displacement & 0xFFFFFFFF
                dec = ix.Decoder(32, img.read(load.ip, load.len), ip=load.ip)
                lco = dec.get_constant_offsets(dec.decode())
                if lco.displacement_size != 4 or not img.contains(at):
                    continue
                n = len(before + entries)
                data = bytearray()
                while len(data) < 0x100 and img.contains(at + len(data)) and img.read(at + len(data), 1)[0] < n:
                    data.append(img.read(at + len(data), 1)[0])
                indexes[load.ip - lo + lco.displacement_offset] = bytes(data)
        for ins in b.insns:
            off = ins.ip - lo
            if ins.mn.startswith("f"):
                has_x87 = True
            tail = ins is b.last and b.kind in ("tail", "tailcc")
            if ins.i.flow_control == F.CALL or tail:
                # Short tail jumps could not reach the target's copy.
                n = ins.len - 4
                if not (raw[off] in (0xE8, 0xE9) and n == 1 or raw[off] == 0x0F and n == 2):
                    return None
                branches[off] = (bytes(raw[off:off + n]), ins.i.near_branch_target)
                continue
            old = bytes(raw[off:off + ins.len])
            if relocate:
                new, init = relocate(img, ins.i, old)
                globals_.update(init)
            else:
                new = relocate_absolute(old)
                if new != old:
                    mo = mem_op(ins.i)
                    if img.contains(mo.disp):
                        globals_[game_place(mo.disp)] = img.read(mo.disp, max(mo.size, 4))
            if len(new) != ins.len:
                return None
            raw[off:off + ins.len] = new
            if pointers and ins.i.op_count and any(ins.i.op_kind(k) == ix.OpKind.IMMEDIATE32 for k in
                                                   range(ins.i.op_count)) and ins.i.immediate32 in pointers:
                dec = ix.Decoder(32, img.read(ins.ip, ins.len), ip=ins.ip)
                co = dec.get_constant_offsets(dec.decode())
                code[off + co.immediate_offset] = ins.i.immediate32
    return lo, bytes(raw), branches, has_x87, globals_, entry_problem(fn, ch, frame_lea), tables, starts, indexes, \
        code


def label(exe: str, va: int, prefix: str = "G") -> str:
    return f"{prefix}_{exe.split('.')[0]}_{va:08x}"


def copy_snippet(exe: str, va: int, info, prefix: str = "G", callees: str = "G") -> Snippet:
    """A copy of a game function, entered at label(exe, va, prefix); its calls
    and tail jumps go to the copies of the targets, labelled with `callees`,
    as do the entries it takes of function_info's `pointers`, and its switch
    tables follow it, of its own case labels, with their byte tables of
    indexes."""
    lo, raw, branches = info[:3]
    tables = info[6] if len(info) > 6 else {}
    starts = info[7] if len(info) > 7 else {}
    indexes = info[8] if len(info) > 8 else {}
    code = info[9] if len(info) > 9 else {}
    name = label(exe, va, prefix)
    cases = {t - lo for entries in tables.values() for t in entries if t is not None}
    lines = []
    pos = 0
    entry_off = va - lo
    # A switch's `jmp [reg*4+table]` starts 3 bytes before the table's address.
    jumps = {off - 3: off for off in tables}
    marks = sorted(set(branches) | set(tables) | set(indexes) | set(code) | cases | set(jumps) | {entry_off})
    for off in marks:
        if off > pos:
            lines.append(byte_line(raw[pos:off]))
            pos = off
        if off == entry_off:
            lines.append(f"{name}:")
        if off in jumps:
            lines.append(f"{name}_j{jumps[off]:x}:")
        if off in cases:
            lines.append(f"{name}_c{off:x}:")
        if off in branches:
            op, target = branches[off]
            lines += [byte_line(op), f".long {label(exe, target, callees)} - . - 4"]
            pos = off + len(op) + 4
        elif off in tables:
            lines.append(f".long {name}_t{off:x}")
            pos = off + 4
        elif off in indexes:
            lines.append(f".long {name}_b{off:x}")
            pos = off + 4
        elif off in code:
            lines.append(f".long {label(exe, code[off], callees)}")
            pos = off + 4
    if pos < len(raw):
        lines.append(byte_line(raw[pos:]))
    for off, entries in sorted(tables.items()):
        lines.append(".p2align 2, 0xcc")
        for k, t in enumerate(entries):
            if k == starts.get(off, 0):
                lines.append(f"{name}_t{off:x}:")
            lines.append(f".long {name}_c{t - lo:x}" if t is not None else ".long 0")
        if starts.get(off, 0) == len(entries):
            lines.append(f"{name}_t{off:x}:")
    for off, data in sorted(indexes.items()):
        lines += [f"{name}_b{off:x}:"] + ([byte_line(data)] if data else [])
    s = Snippet(lines)
    s.name = name
    s.switches = {f"{name}_j{off:x}": [f"{name}_c{t - lo:x}" for t in dict.fromkeys(entries) if t is not None]
                  for off, entries in tables.items()}
    s.copy_of = (lo, entry_off, len(raw))
    return s


def globals_init(init: dict[int, bytes]):
    """The game's initial values of the globals a function reads (constants
    such as 2.0 or pi in CRT code)."""
    def f(rng, st):
        for a, data in init.items():
            st.write(a, data)
    return f


def pointer_regs(rng, st):
    for r in range(8):
        if r != ESP and rng.random() < 0.5:
            st.regs[r] = DATA + rng.randrange(0x400, DATA_SIZE - 0x400) & ~3


def generate(game_dir: str, rng: random.Random, n: int) -> tuple[list[Test], dict[tuple[str, int], str]]:
    """The tests, and why each sampled function without a test of its own
    has none (it may still be in the call tree of a tested one)."""
    funcs = collect(game_dir)
    release = game_release(game_dir)
    copies: dict[tuple, Snippet] = {}

    def closure(key):
        seen, work = [], [key]
        while work:
            k = work.pop()
            if k in seen:
                continue
            seen.append(k)
            work += [(k[0], t) for _, t in funcs[k][2].values()]
        return seen

    tests = []
    untested: dict[tuple[str, int], str] = {}
    keys = sorted(funcs)
    for key in rng.sample(keys, min(n, len(keys))):
        why = funcs[key][5] or ("needs related inputs" if key in NEEDS_RELATED_INPUTS[release] else None)
        if why:
            untested[key] = why
            continue
        cl = closure(key)
        if len(cl) > MAX_CLOSURE:
            untested[key] = f"calls more than {MAX_CLOSURE} functions"
            continue
        deps = []
        for k in cl:
            if k not in copies:
                copies[k] = copy_snippet(k[0], k[1], funcs[k])
            deps.append(copies[k])
        has_x87 = any(funcs[k][3] for k in cl)
        exe, va = key
        ret = f"R_{label(exe, va)}"
        lines = ["popfd"] + T.save_esp(True) + [f"call {label(exe, va)}", f"{ret}:"] + T.restore_esp(True) + ["ret"]
        snip = Snippet(lines)
        snip.deps = deps
        opts = OPT_FUNC | OPT_SMALL_FILL | (OPT_X87 | OPT_NAN_ANY | OPT_FP_FILL if has_x87 else 0)
        init = {}
        for k in cl:
            init.update(funcs[k][4])
        # x87 arguments: a few registers may be in use on entry.
        # C1 starts clear: QEMU's compares leave it alone, the x87's clear it.
        x87 = x87_state(0, 3, c1=False) if has_x87 else None
        related = [RELATED_INPUTS[release][key]] if key in RELATED_INPUTS[release] else []
        gen = StateGen([pointer_regs, globals_init(init)] + related, x87=x87, df=False)
        # Most functions that random states do not end loop over element
        # ranges like those of RELATED_INPUTS, which the reserve states
        # (run only while no state has been compared) make for any element
        # size that divides RANGE_STEP.
        reserve = gen if related else StateGen([pointer_regs, globals_init(init),
                                                element_range(RANGE_STEP, 1, 2, end=8, dest=3)], x87=x87, df=False)
        tests.append(Test(snip, "funcs", f"function {exe}:{va:08x}", f"call {exe}:{va:08x} ({len(cl)} functions)",
                          gen, {}, {}, opts, 24, reserve=72, reserve_gen=reserve, ret_label=ret,
                          functions=tuple(cl)))
    return tests, untested
