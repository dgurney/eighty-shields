"""Writes the generated C++ for one module."""

from __future__ import annotations

import heapq
import os
from collections import Counter, defaultdict

from . import registers
from .cfg import Program, RecompileError
from .lift import FunctionLifter
from .overrides import Override, check as check_overrides, load as load_overrides
from .stack import StackDepths


class ModuleInfo:
    def __init__(self, prog: Program, prefix: str, names: dict[int, str] | None = None,
                 hand_written: set[int] | None = None, audit: bool = False,
                 coverage: dict[int, int] | None = None, heap: dict[int, str] | None = None,
                 by_address: bool = False):
        self.prog = prog
        self.prefix = prefix
        # Entry -> C++ name of the functions overrides.py names: the
        # hand-written ones and the recompiled ones that those call.
        self.names = names or {}
        # Whether calls name every function by its address (callee), as the
        # game build's do: a name that overrides.py gives then changes only
        # the code of the function it names.
        self.by_address = by_address
        self.hand_written = hand_written or set()
        # The stack audit's hooks (rc/audit.h, docs/ARCHITECTURE.md), and
        # the heap audit's: entry -> the HeapRole of a heap function, or
        # "wrapper" for one that only calls them.
        self.audit = audit
        self.heap = heap or {}
        # Entry -> its counter in the coverage build (rc/coverage.h), the
        # index of its entry in the module's function table.
        self.coverage = coverage
        self.import_index = {imp.iat: k for k, imp in enumerate(prog.img.imports)}

    def fname(self, va: int) -> str:
        return self.names.get(va) or f"{self.prefix}_{va:08x}"

    def callee(self, va: int) -> str:
        """What a direct call or tail jump to `va` calls."""
        return f"{self.prefix}_{va:08x}" if self.by_address else self.fname(va)

    def coverage_hit(self, va: int) -> list[str]:
        """The statement that counts a call of the function at `va`, if
        calls are counted."""
        return [f"    rc::coverage::hit({self.prefix}_coverage[{self.coverage[va]}]);"] if self.coverage else []

    def import_call(self, imp) -> str:
        return f"{self.prefix}_imports[{self.import_index[imp.iat]}](c)"


def cstr(s: str) -> str:
    return '"' + s.replace("\\", "\\\\").replace('"', '\\"') + '"'


def analyze_flags(prog: Program, mod: ModuleInfo, warnings: list[str]) -> dict[int, FunctionLifter]:
    """Flags assumed dead across calls, except in hand-written CRT code that
    passes results in EFLAGS. Returns a lifter per function, holding its
    final flag liveness.

    - Functions that read flags on entry (MSVC's __chkesp tests ZF from the
      caller's `cmp esi, esp`; the CRT's math dispatchers test the ZF that
      _fload_withFB returned) get them from c.rflags, where direct callers
      and tail jumps publish them.
    - A direct call followed by a flag read marks the callee (and anything
      it tail-calls) as flag-returning: its returns publish the flags in
      c.rflags, so its rets read all flags. After an indirect call that is
      a recompiler error, like flags read on entry by a function that is
      also reached indirectly: neither can be passed.
    Both properties feed each other's liveness, so they are computed to a
    fixed point."""
    lifters = {va: FunctionLifter(prog, mod, fn) for va, fn in prog.functions.items()}
    users: dict[int, set[int]] = defaultdict(set)  # direct callers and tail-jump sources
    for va, fn in prog.functions.items():
        for t in fn.calls:
            users[t].add(va)
        for b in fn.blocks.values():
            if b.kind in ("tail", "tailcc"):
                users[b.target].add(va)
    # The lowest address next. A heap, as taking the least of the whole set
    # each time is quadratic in the tests' tens of thousands of functions.
    dirty = set(prog.functions)
    queue = sorted(dirty)

    def mark(f: int):
        if f not in dirty:
            dirty.add(f)
            heapq.heappush(queue, f)

    while queue:
        va = heapq.heappop(queue)
        dirty.discard(va)
        fl = lifters[va]
        fl.compute_liveness()
        live = fl.entry_flags_read()
        if live and prog.flag_entry_funcs.get(va) != live:
            prog.flag_entry_funcs[va] = live
            for u in users[va]:
                mark(u)
        for site, target in fl.flag_call_sites():
            if site in prog.flag_call_sites:
                continue
            if target is None:
                raise RecompileError(f"{va:08x}: {site:08x}: flags read after an indirect call, which cannot "
                                     f"return them")
            if target not in prog.functions:
                continue  # a call outside the code, which traps (lift.op_call warns)
            prog.flag_call_sites.add(site)
            work = [target]
            while work:
                f = work.pop()
                if f in prog.flag_return_funcs:
                    continue
                prog.flag_return_funcs.add(f)
                mark(f)
                work += [b.target for b in prog.functions[f].blocks.values() if b.kind in ("tail", "tailcc")]
    # Only direct calls and tail jumps can pass flags in.
    indirect = prog.code_pointers | set(prog.img.exports.values()) | {prog.img.entry}
    for fn in prog.functions.values():
        for b in fn.blocks.values():
            if b.kind == "jmpi" and b.switch:
                indirect |= {t for t in b.switch if prog.is_boundary(t)}
    for va, live in sorted(prog.flag_entry_funcs.items()):
        if va in indirect:
            raise RecompileError(f"{va:08x} reads {', '.join(sorted(live))} on entry but is also reached "
                                 f"indirectly, where the flags cannot be passed")
    return lifters


def analyze_returns(prog: Program, warnings: list[str]):
    """Finds the returns of called functions that pop another return address
    than the one their caller's call pushed (jgl's CRT `exp` helper pops its
    own for huge arguments, so it returns to its caller's caller). Each one
    becomes rc::return_far, which returns from the running call whose return
    address it pops; those calls run through rc::run_resumable. A return
    below the function's own slot pops an address the function pushed, and
    traps. A ret also reached with the function's own slot on top runs in a
    frame of its own, so that it can tell the two apart and return normally.

    Runs after analyze_flags: a call left this way does not publish the
    flags its own returns would."""
    depths = StackDepths(prog)
    callers: dict[int, set[int]] = defaultdict(set)
    jumpers: dict[int, set[int]] = defaultdict(set)  # tail-jump sources
    for va, fn in prog.functions.items():
        for t in fn.calls:
            callers[t].add(va)
        for b in fn.blocks.values():
            if b.kind in ("tail", "tailcc"):
                jumpers[b.target].add(va)
    for va in sorted(callers.keys() & prog.functions.keys()):  # not calls outside the code, which trap
        rets, _ = depths.walk(prog.functions[va])
        for ip, ds in sorted(rets.items()):
            far = sorted(d for d in ds if d is not None and d != 0)
            if not far:
                continue
            prog.far_rets.add((va, ip))
            if 0 in ds or None in ds:  # an unknown depth is taken to be ordinary
                prog.return_frames.add(va)
            for d in far:
                if d < 0:
                    warnings.append(f"{va:08x}: {ip:08x}: ret with esp {d:+d} pops an address the function "
                                    f"pushed (traps)")
                    continue
                # The calls that can own the slot d bytes above the entry esp:
                # a caller's return address lies at least 4 bytes above its
                # callee's, a tail-jump source's at least at its target's.
                frames: set[int] = set()
                work, seen = [(va, d)], set()
                while work:
                    f, left = work.pop()
                    if (f, left) in seen:
                        continue
                    seen.add((f, left))
                    for u, cost in [(u, 4) for u in callers[f]] + [(u, 0) for u in jumpers[f]]:
                        if left >= cost:
                            frames.add(u)
                            work.append((u, left - cost))
                prog.return_frames |= frames
                flagged = sorted(frames & prog.flag_return_funcs)
                if flagged and va not in prog.flag_return_funcs:
                    raise RecompileError(f"{va:08x}: {ip:08x}: ret with esp {d:+d} can return from "
                                         f"{flagged[0]:08x}, whose callers read flags it returns")


# The heap audit's functions of the exe by their names in civ3/overrides.toml:
# those that hand out and take back blocks or copy them, by their roles
# (rc::audit::HeapRole), and those that only call them, which the audit
# passes over to find who allocated a block.
HEAP_ROLES = {"_heap_alloc": "alloc", "calloc": "calloc", "realloc": "realloc", "free": "free", "memcpy": "copy",
              "memmove": "copy"}
HEAP_WRAPPERS = {"operator_new", "operator_delete", "malloc", "_nh_malloc", "_msize", "arena_new"}


def heap_functions(path: str) -> dict[int, str]:
    """Entry -> role of the exe's heap functions, from the overrides list
    at `path` whether or not the build overrides them."""
    out = {}
    for va, ov in load_overrides(path).items():
        if ov.name in HEAP_ROLES:
            out[va] = HEAP_ROLES[ov.name]
        elif ov.name in HEAP_WRAPPERS:
            out[va] = "wrapper"
    if sorted(set(out.values())) != ["alloc", "calloc", "copy", "free", "realloc", "wrapper"]:
        raise RecompileError(f"{path}: the heap audit's functions are not all there")
    return out


# The returns of overrides.toml as the shadow check's (rc::ShadowReturns).
SHADOW_RETURNS = {"none": "none", "al": "al", "ax": "ax", "eax": "eax", "edx:eax": "edx_eax", "st0": "st0"}


def write_originals(f, prefix: str, ovs: list) -> None:
    """The table of the hand-written functions' originals (emit_module's
    `originals`): each one's name, entry, original, where its result is,
    the parts of eax, ecx and edx it keeps (registers.parse's bits) and the
    bytes of its frame that later code reads, at offsets from its entry esp
    (overrides.toml, kept.json)."""
    for ov in ovs:
        f.write(f"void {prefix}_orig_{ov.name}(rc::Cpu& c);\n")
    f.write("\n")
    for k, ov in enumerate(ovs):
        frame = ", ".join(f"{{0x{off & 0xFFFFFFFF:x}u, {n}u}}" for off, n in ov.keeps_frame) or "{0u, 0u}"
        f.write(f"static const rc::MemRange {prefix}_kept_{k}[] = {{{frame}}};\n")
    f.write(f"\nextern const rc::ShadowDesc {prefix}_originals[] = {{\n")
    for k, ov in enumerate(ovs):
        regs = registers.parse(ov.keeps_registers)
        f.write(f"    {{{cstr(ov.name)}, 0x{ov.entry:08x}u, {prefix}_orig_{ov.name}, "
                f"rc::ShadowReturns::{SHADOW_RETURNS.get(ov.returns, 'eax')}, 0x{regs:x}u, {prefix}_kept_{k}, "
                f"{len(ov.keeps_frame)}u}},\n")
    f.write("};\n")
    f.write(f"extern const uint32_t {prefix}_original_count = {len(ovs)}u;\n\n")


def emit_module(prog: Program, prefix: str, out_dir: str, overrides: dict[int, Override] | None = None,
                insns_per_file: int = 12000, audit: bool = False, coverage: bool = False,
                dropped: set[int] = frozenset(), traps: set[int] = frozenset(),
                unhashed: list[tuple[int, int]] = (), heap: dict[int, str] | None = None,
                originals: bool = False) -> dict:
    """Overridden functions (overrides.py) get a declaration and a dispatch
    entry, but no body: the hand-written code defines them. The recompiled
    functions that overrides.py names keep theirs, under that name. The
    functions of `dropped` (the dropped libraries', libraries.py) get
    nothing, those of `traps` (their entries that nothing reaches) a body
    that traps, and `unhashed` ([address, size]) are the ranges the module
    descriptor lists for the state hash to leave out. `audit` adds the stack
    audit's hooks, and the heap audit's to the functions of `heap` (entry ->
    role, heap_functions), and `coverage` a counter of each function's calls
    (rc/coverage.h). With `originals` each hand-written function's original
    is recompiled too, as `<prefix>_orig_<name>`, which calls what the
    original calls (the hand-written functions among it), and the module
    has a table of them for the shadow check (civ3/state/shadow.cpp)."""
    os.makedirs(out_dir, exist_ok=True)
    overrides = overrides or {}
    hand_written = {va for va, ov in overrides.items() if not ov.recompiled}
    funcs = [prog.functions[va] for va in sorted(prog.functions) if va not in dropped]
    mod = ModuleInfo(prog, prefix, {va: f"{prefix}_{ov.name}" for va, ov in overrides.items()}, hand_written, audit,
                     {fn.entry: k for k, fn in enumerate(funcs)} if coverage else None, heap if audit else None,
                     by_address=True)
    img = prog.img
    hdr = f"{prefix}_funcs.h"

    # Every file includes the header and calls functions by their addresses
    # (ModuleInfo.callee), so that a function that overrides.py names or
    # hand-writes changes only the part that holds it: there the address's
    # name is a thunk to the named function.
    with open(os.path.join(out_dir, hdr), "w") as f:
        f.write("// Generated by tools/recomp. Do not edit.\n#pragma once\n#include \"rc/guest.h\"\n")
        f.write("#include \"rc/coverage.h\"\n\n" if coverage else "\n")
        f.write(f"extern rc::HostFn {prefix}_imports[{max(1, len(img.imports))}];\n")
        if coverage:
            f.write(f"extern uint64_t {prefix}_coverage[{len(funcs)}];\n")
        f.write(f"extern const rc::ModuleDesc {prefix}_module;\n\n")
        for fn in funcs:
            f.write(f"void {mod.callee(fn.entry)}(rc::Cpu& c);\n")

    def thunk(va: int) -> str:
        """The address's name for a named function, after its definition or
        (hand-written) its declaration."""
        if mod.fname(va) == mod.callee(va):
            return ""
        return (f"void {mod.fname(va)}(rc::Cpu& c);\n" if va in hand_written else "") + \
            f"void {mod.callee(va)}(rc::Cpu& c) {{ {mod.fname(va)}(c); }}\n"

    # The originals the shadow check can run: those whose code calls or
    # jumps to nothing of the dropped libraries, which is not recompiled.
    def reaches_dropped(fn) -> bool:
        return any(t in dropped for t in fn.calls) or any(
            b.kind in ("tail", "tailcc") and b.target in dropped for b in fn.blocks.values())
    shadowed = {fn.entry for fn in funcs if fn.entry in hand_written and not reaches_dropped(fn)} if originals else set()
    warnings = list(prog.warnings)
    for fn in funcs:
        warnings += [f"{fn.entry:08x}: {r}" for r in fn.trap_reasons]
    stats = Counter()
    lifters = analyze_flags(prog, mod, warnings)
    analyze_returns(prog, warnings)
    check_overrides(prog, overrides)
    stats["overrides"] = len(hand_written)
    parts = []
    cur: list[str] = []
    cur_n = 0

    def flush():
        nonlocal cur, cur_n
        if not cur:
            return
        name = f"{prefix}_part_{len(parts):03d}.cpp"
        with open(os.path.join(out_dir, name), "w") as f:
            f.write(f"// Generated by tools/recomp from {os.path.basename(img.path)}. Do not edit.\n")
            f.write(f'#include "{hdr}"\n\nusing namespace rc;\n\n')
            f.write("\n".join(cur))
        parts.append(name)
        cur, cur_n = [], 0

    # The parts are split by the instructions of every function, those
    # without a body too, so that which functions a part holds does not
    # depend on which are hand-written.
    for fn in funcs:
        n = sum(len(b.insns) for b in fn.blocks.values())
        cur_n += n
        if fn.entry in hand_written:
            if originals and fn.entry in shadowed:
                fl = lifters[fn.entry]
                cur.append(fl.lift(f"{prefix}_orig_{overrides[fn.entry].name}"))
                warnings += fl.warnings
            cur.append(thunk(fn.entry))
        elif fn.entry in traps:
            cur.append(f"void {mod.fname(fn.entry)}(rc::Cpu& c) {{\n    rc::trap(c, 0x{fn.entry:08x}u, "
                       f"\"an entry of a dropped library that nothing should reach\");\n}}\n" + thunk(fn.entry))
        else:
            fl = lifters[fn.entry]
            cur.append(fl.lift() + thunk(fn.entry))
            warnings += fl.warnings
            stats["insns"] += n
            stats["functions"] += 1
        if cur_n >= insns_per_file:
            flush()
    flush()

    with open(os.path.join(out_dir, f"{prefix}_module.cpp"), "w") as f:
        f.write(f'// Generated by tools/recomp. Do not edit.\n#include "{hdr}"\n\n')
        # The table holds the named functions themselves, which the
        # hand-written ones' coverage counters are found by (rc/coverage.h).
        named = [fn.entry for fn in funcs if mod.fname(fn.entry) != mod.callee(fn.entry)]
        f.write("".join(f"void {mod.fname(va)}(rc::Cpu& c);\n" for va in named) + ("\n" if named else ""))
        f.write(f"rc::HostFn {prefix}_imports[{max(1, len(img.imports))}];\n\n")
        f.write(f"static const rc::FnEntry functions[] = {{\n")
        for fn in funcs:
            f.write(f"    {{0x{fn.entry:08x}u, {mod.fname(fn.entry)}}},\n")
        f.write("};\n\n")
        f.write("static const rc::ImportDesc imports[] = {\n")
        for imp in img.imports:
            f.write(f"    {{{cstr(imp.dll)}, {cstr(imp.name)}, 0x{imp.iat:08x}u}},\n")
        if not img.imports:
            f.write("    {nullptr, nullptr, 0},\n")
        f.write("};\n\n")
        f.write("static const rc::ExportDesc exports[] = {\n")
        for name, va in sorted(img.exports.items()):
            f.write(f"    {{{cstr(name)}, 0x{va:08x}u}},\n")
        if not img.exports:
            f.write("    {nullptr, 0},\n")
        f.write("};\n\n")
        f.write("static const rc::MemRange unhashed[] = {\n")
        for a, n in unhashed:
            f.write(f"    {{0x{a:08x}u, 0x{n:x}u}},\n")
        if not unhashed:
            f.write("    {0, 0},\n")
        f.write("};\n\n")
        if originals:
            write_originals(f, prefix, [overrides[fn.entry] for fn in funcs if fn.entry in shadowed])
        f.write(f"const rc::ModuleDesc {prefix}_module = {{\n")
        f.write(f"    {cstr(os.path.basename(img.path))}, {cstr(img.md5)},\n")
        f.write(f"    {img.file_size}ull, 0x{img.fnv1a:016x}ull,\n")
        f.write(f"    0x{img.base:08x}u, 0x{img.size:08x}u, 0x{img.entry:08x}u,\n")
        f.write(f"    functions, {len(funcs)}u,\n")
        f.write(f"    imports, {prefix}_imports, {len(img.imports)}u,\n")
        f.write(f"    exports, {len(img.exports)}u,\n")
        f.write(f"    unhashed, {len(unhashed)}u,\n")
        f.write("};\n")
        if coverage:
            f.write(f"\nuint64_t {prefix}_coverage[{len(funcs)}];\n")
            f.write("static const char* const coverage_names[] = {\n")
            for fn in funcs:
                name = overrides[fn.entry].name if fn.entry in overrides else fn.name
                f.write(f"    {cstr(name)},\n")
            f.write("};\n")
            f.write(f"static const rc::coverage::Module coverage(&{prefix}_module, {prefix}_coverage, coverage_names);\n")

    with open(os.path.join(out_dir, f"{prefix}_sources.cmake"), "w") as f:
        f.write(f"set({prefix.upper()}_GENERATED_SOURCES\n")
        for p in parts + [f"{prefix}_module.cpp"]:
            f.write(f"    ${{CMAKE_CURRENT_LIST_DIR}}/{p}\n")
        f.write(")\n")

    with open(os.path.join(out_dir, f"{prefix}_warnings.txt"), "w") as f:
        f.write("\n".join(warnings) + "\n")
    stats["files"] = len(parts)
    stats["warnings"] = len(warnings)
    return dict(stats)
