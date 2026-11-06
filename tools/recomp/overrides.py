"""Hand-written functions that take the place of recompiled ones
(docs/ARCHITECTURE.md, "Hand-written functions").

civ3/overrides.toml lists them by name, with the function's entry
(`address`) and what the tester's overrides suite needs to call it
(tests/gen_overrides.py). For an overridden function the recompiler emits no
body: its name is `<prefix>_<name>`, which direct calls, tail jumps and the
dispatch table (and so rc::call_indirect) reach, and civ3/ defines it.
An entry with `recompiled = true` is a recompiled function that hand-written
code calls: it keeps its body, under the name `<prefix>_<name>`. A function
that never returns (`noreturn = true`, the C runtime's exit), hand-written
or recompiled, ends what check() takes for the code of the functions that
call it.
Each hand-written function has a `level`, how far it is from a
transcription of the original (LEVELS, docs/ARCHITECTURE.md, "Levels of
hand-written code"); report.py counts them.

Three tables are not functions: [globals] names game globals, with their
address (and the size of a table, for the tester), and [imports] names
the Win32 functions that hand-written code calls through the import
table, by DLL. names() resolves both in the image, and
header() writes them as the constants of `civ3::globals` and
`civ3::imports` (civ3/include/civ3/override.h). [strays] lists the strays
of recompiled functions (load_strays()), as a hand-written function's
`stray` does its own.

sources() lists the hand-written code's files, for the game's build
(`python -m recomp handwritten-sources`, CMakeLists.txt) and the tester's.
"""

from __future__ import annotations

import os
import re
import tomllib
from dataclasses import dataclass, field

import iced_x86 as ix

from . import registers
from .cfg import Program, RecompileError

# Results visible to the caller besides esp and the callee-saved registers:
# eax, a bool in al, a word in ax, none, edx:eax for 64-bit results, or the
# x87 stack's top. Callers may read no more of eax than al, ax or none gives
# (check_returns).
RETURNS = ("eax", "al", "ax", "none", "edx:eax", "st0")
# The parts of eax that callers may read of each kind of result.
RETURNED_EAX = {"al": registers.parse(["al"]), "ax": registers.parse(["ax"]), "none": 0}
# The x87 precision controls the tester's states can start with, in bits.
PRECISIONS = (24, 53, 64)
# Tables of overrides.toml that are not functions.
RESERVED = ("globals", "imports", "strays")
# The tester's dedicated tests (tests/gen_overrides.py), which test an
# override with `test = "<name>"` instead of states made from its args.
TESTS = ("dcl", "flc", "heap", "pcx", "text")
# How far a hand-written function has got (docs/ARCHITECTURE.md, "Levels of
# hand-written code"): it keeps the original's frame, scratch registers and
# return addresses; it keeps only what is known to be read; or it has a C++
# signature that hand-written callers call directly.
LEVELS = ("faithful", "readable", "native")
_NAME = re.compile(r"[A-Za-z_][A-Za-z0-9_]*")
# The directories of civ3/ that are not hand-written game code: the views'
# unit test, which ctest builds, and the golden master's value hash, which
# the HLE runs.
APART = ("test", "state")


@dataclass(frozen=True)
class Override:
    name: str
    entry: int
    args: tuple[str, ...]  # the tester's argument kinds (tests/gen_overrides.py)
    returns: str
    recompiled: bool = False  # called by hand-written code, not hand-written
    # The named globals the tester sets in its states, with their kinds
    # (tests/gen_overrides.py), in the order overrides.toml lists them; a
    # global can be `<global>+<offset>`, a dword in it (global_field).
    globals: tuple[tuple[str, str], ...] = ()
    # Fields of the C runtime's per-thread data block that the tester sets,
    # by byte offset, with their kinds.
    thread: tuple[tuple[int, str], ...] = ()
    # Whether the tester compares the frame the function leaves below its
    # esp, but for return addresses (civ3::push in override.h).
    frame: bool = False
    # Without the frame: the bytes of it that the function keeps, as
    # (offset from its entry esp, length), and the parts of ecx and edx it
    # keeps (registers.py's names), which the tester compares
    # (tools/recomp/data/kept.json lists what later code reads).
    keeps_frame: tuple[tuple[int, int], ...] = ()
    keeps_registers: tuple[str, ...] = ()
    # The x87 precision controls the tester's states start with, a test each.
    precision: tuple[int, ...] = (53,)
    # A function that never returns to its caller.
    noreturn: bool = False
    # The tester's dedicated test of it (TESTS), or "" for states of its args.
    test: str = ""
    # Its level (LEVELS), or "" for a recompiled function.
    level: str = ""
    # An entry of a library that is dropped rather than rewritten
    # (libraries.py): it does what the original does on Windows without the
    # library's work, which the tester does not compare.
    dropped: bool = False
    # The places in it that the scan for code pointers takes for entries of
    # their own from data that holds no pointer.
    strays: tuple[int, ...] = ()
    # A cdecl function whose stack arguments no caller reads after it
    # returns (check_dead_args), so that the tester does not compare what
    # the original leaves in them.
    dead_args: bool = False
    # Immediates of the function's own code that are numbers, not addresses
    # in the image's data, which the tester's copy of it keeps as they are,
    # in the tests of whichever function calls it.
    constants: tuple[int, ...] = ()
    # The tester's random states of it, where its paths are rare in them, or
    # 0 for the suite's number.
    states: int = 0
    # The bytes of the tester's heap in its states, for a function that
    # allocates more than the suite's heap holds, or 0 for that.
    heap: int = 0


@dataclass(frozen=True)
class Names:
    """The named globals and imports: their addresses, and for an import
    its IAT slot's."""
    globals: dict[str, int]
    imports: dict[str, tuple[str, int]]  # name -> (DLL as the image names it, IAT slot)
    # The bytes of the globals that are more than a dword (tables).
    sizes: dict[str, int] = field(default_factory=dict)
    # The entries of the functions overrides.toml names, hand-written and
    # recompiled: the hand-written ones compute the original's return
    # addresses from theirs, and push the others' as the original does.
    entries: dict[str, int] = field(default_factory=dict)


def sources(root: str) -> list[str]:
    """The hand-written code's .cpp files under the repository's civ3/,
    sorted."""
    civ3 = os.path.join(root, "civ3")
    # commonpath normalises its result, so the directories are compared normalised
    # (on Windows, the root CMake passes has '/' where commonpath has '\').
    apart = [os.path.normpath(os.path.join(civ3, d)) for d in APART]
    return sorted(os.path.join(d, f) for d, _, fs in os.walk(civ3)
                  if all(os.path.commonpath([os.path.normpath(d), a]) != a for a in apart)
                  for f in fs if f.endswith(".cpp"))


def _read(path: str) -> dict:
    with open(path, "rb") as f:
        return tomllib.load(f)


def _globals(path: str, table: dict) -> dict[str, dict]:
    """[globals]: name -> {"address": address, "size": bytes}, checked."""
    out = {}
    spec = table.get("globals", {})
    if not isinstance(spec, dict):
        raise RecompileError(f"{path}: [globals] is not a table")
    for name, where in spec.items():
        if not _NAME.fullmatch(name) or not isinstance(where, dict):
            raise RecompileError(f"{path}: global {name} is not a C identifier with a table of its address")
        unknown = set(where) - {"address", "size"}
        if unknown:
            raise RecompileError(f"{path}: global {name} has unknown keys {', '.join(sorted(unknown))}")
        if "address" not in where:
            raise RecompileError(f"{path}: global {name} has no address")
        for key, a in where.items():
            if not isinstance(a, int) or isinstance(a, bool) or not 0 < a < 1 << 32:
                what = "a size" if key == "size" else "an address"
                raise RecompileError(f"{path}: global {name} has {key} = {a!r}, not {what}")
        out[name] = {"size": 4} | where
    return out


def _imports(path: str, table: dict) -> dict[str, tuple[str, str]]:
    """[imports]: C++ identifier -> (DLL, exported name).

    Ordinary imports are strings. A decorated export uses
    { name = "_BinkOpen@8", as = "BinkOpen" } so the header keeps a valid
    C++ identifier while resolution still checks the exact PE import.
    """
    out: dict[str, tuple[str, str]] = {}
    spec = table.get("imports", {})
    if not isinstance(spec, dict):
        raise RecompileError(f"{path}: [imports] is not a table")
    for dll, names in spec.items():
        if not isinstance(names, list):
            raise RecompileError(f"{path}: imports from {dll} are not a list of names")
        for entry in names:
            if isinstance(entry, str):
                name = alias = entry
            elif isinstance(entry, dict) and set(entry) == {"name", "as"} and \
                    isinstance(entry["name"], str) and entry["name"] and isinstance(entry["as"], str):
                name, alias = entry["name"], entry["as"]
            else:
                raise RecompileError(f"{path}: import from {dll} is not a name or a table of name and as")
            if not _NAME.fullmatch(alias):
                raise RecompileError(f"{path}: import {dll}!{alias} is not a C identifier")
            if alias in out:
                raise RecompileError(f"{path}: import {alias} is listed twice")
            out[alias] = (dll.lower().removesuffix(".dll"), name)
    return out


def global_field(path: str, name: str, text: str) -> tuple[str, int]:
    """A key of an override's `globals`: a global, or `<global>+<offset>`,
    the dword at that byte offset in it (an entry of a table)."""
    g, plus, off = text.partition("+")
    try:
        offset = int(off, 0) if plus else 0
    except ValueError:
        offset = -1
    if not _NAME.fullmatch(g) or offset < 0:
        raise RecompileError(f"{path}: [{name}] sets {text!r}, not a global or <global>+<offset>")
    return g, offset


# A function's kept frame bytes, as (offset, length), and register parts.
Keeps = tuple[tuple[tuple[int, int], ...], tuple[str, ...]]


def _keeps(path: str, name: str, keeps) -> Keeps:
    """An override's `keeps`, { frame = [[offset, length], ...], registers =
    [parts] }, checked."""
    if not isinstance(keeps, dict) or set(keeps) - {"frame", "registers"}:
        raise RecompileError(f"{path}: [{name}] has keeps = {keeps!r}, not a table of frame and registers")
    frame = keeps.get("frame", [])
    if not isinstance(frame, list) or not all(
            isinstance(r, list) and len(r) == 2 and all(isinstance(x, int) and not isinstance(x, bool) for x in r)
            and r[1] > 0 for r in frame):
        raise RecompileError(f"{path}: [{name}] keeps frame = {frame!r}, not a list of [offset, length]")
    regs = keeps.get("registers", [])
    try:
        if not isinstance(regs, list) or registers.parse(regs) & ~registers.ECX_EDX:
            raise ValueError
    except ValueError:
        raise RecompileError(f"{path}: [{name}] keeps registers = {regs!r}, not parts of ecx and edx") from None
    return tuple((o, n) for o, n in frame), tuple(regs)


def load(path: str) -> dict[int, Override]:
    """The overrides, by entry."""
    table = _read(path)
    named_globals = _globals(path, table)
    _imports(path, table)
    out: dict[int, Override] = {}
    for name, spec in table.items():
        if name in RESERVED:
            continue
        # A name like `0066b520` would be the generated name of a function.
        if not isinstance(spec, dict) or not _NAME.fullmatch(name) or re.fullmatch(r"[0-9a-f]{8}", name):
            raise RecompileError(f"{path}: [{name}] is not a C identifier with a table of keys")
        recompiled = spec.get("recompiled", False)
        if recompiled is not True and recompiled is not False:
            raise RecompileError(f"{path}: [{name}] has recompiled = {recompiled!r}, not true or false")
        # A recompiled function is not called by the tester, and one that a
        # dedicated test covers gets no states of its own.
        test = spec.get("test", "")
        # The tester calls no entry of a dropped library either.
        dropped = spec.get("dropped", False)
        if dropped is not True and dropped is not False:
            raise RecompileError(f"{path}: [{name}] has dropped = {dropped!r}, not true or false")
        unknown = set(spec) - {"address", "recompiled"} - ({"noreturn"} if recompiled else
                                                           {"dropped", "level"} if dropped else
                                                           {"test", "frame", "keeps", "level", "stray"} if test else
                                                           {"args", "returns", "globals", "thread", "frame",
                                                            "keeps", "precision", "test", "noreturn", "level",
                                                            "stray", "dead_args", "constants", "states", "heap"})
        if unknown:
            raise RecompileError(f"{path}: [{name}] has unknown keys {', '.join(sorted(unknown))}")
        if test and test not in TESTS:
            raise RecompileError(f"{path}: [{name}] has test = {test!r}, not one of {', '.join(TESTS)}")
        level = spec.get("level", "")
        if not recompiled and level not in LEVELS:
            what = "no level" if "level" not in spec else f"level = {level!r}"
            raise RecompileError(f"{path}: [{name}] has {what}, not one of {', '.join(LEVELS)}")
        frame = spec.get("frame", False)
        if frame is not True and frame is not False:
            raise RecompileError(f"{path}: [{name}] has frame = {frame!r}, not true or false")
        keeps = spec.get("keeps", {})
        keeps_frame, keeps_registers = _keeps(path, name, keeps)
        if keeps and frame:
            raise RecompileError(f"{path}: [{name}] keeps parts of its frame, but frame = true keeps all of it")
        noreturn = spec.get("noreturn", False)
        if noreturn is not True and noreturn is not False:
            raise RecompileError(f"{path}: [{name}] has noreturn = {noreturn!r}, not true or false")
        dead_args = spec.get("dead_args", False)
        if dead_args is not True and dead_args is not False:
            raise RecompileError(f"{path}: [{name}] has dead_args = {dead_args!r}, not true or false")
        if dead_args and not stack_args(spec.get("args", ())):
            raise RecompileError(f"{path}: [{name}] has dead_args, but no stack arguments")
        returns = spec.get("returns", "eax")
        if returns not in RETURNS:
            raise RecompileError(f"{path}: [{name}] returns {returns!r}, not one of {', '.join(RETURNS)}")
        precision = spec.get("precision", [53])
        if not isinstance(precision, list) or not precision or not set(precision) <= set(PRECISIONS) or \
                len(set(precision)) != len(precision):
            raise RecompileError(f"{path}: [{name}] has precision = {precision!r}, not a list of distinct "
                                 f"precision controls of {', '.join(map(str, PRECISIONS))} bits")
        sets = spec.get("globals", {})
        if not isinstance(sets, dict) or not all(isinstance(k, str) for k in sets.values()):
            raise RecompileError(f"{path}: [{name}] has globals = {sets!r}, not a table of kinds")
        fields = spec.get("thread", {})
        if not isinstance(fields, dict) or not all(isinstance(k, str) for k in fields.values()):
            raise RecompileError(f"{path}: [{name}] has thread = {fields!r}, not a table of kinds")
        thread = []
        for off, kind in fields.items():
            try:
                thread.append((int(off, 0), kind))
            except ValueError:
                raise RecompileError(f"{path}: [{name}] sets thread field {off!r}, not a byte offset") from None
        stray = spec.get("stray", [])
        if not isinstance(stray, list) or not all(isinstance(a, int) and not isinstance(a, bool) for a in stray):
            raise RecompileError(f"{path}: [{name}] has stray = {stray!r}, not a list of addresses")
        constants = spec.get("constants", [])
        if not isinstance(constants, list) or not all(isinstance(v, int) and not isinstance(v, bool)
                                                      for v in constants):
            raise RecompileError(f"{path}: [{name}] has constants = {constants!r}, not a list of numbers")
        states = spec.get("states", 0)
        if not isinstance(states, int) or isinstance(states, bool) or states < 0:
            raise RecompileError(f"{path}: [{name}] has states = {states!r}, not a number of states")
        heap = spec.get("heap", 0)
        if not isinstance(heap, int) or isinstance(heap, bool) or heap < 0:
            raise RecompileError(f"{path}: [{name}] has heap = {heap!r}, not a number of bytes")
        entry = spec.get("address")
        if not isinstance(entry, int) or isinstance(entry, bool) or not 0 < entry < 1 << 32:
            raise RecompileError(f"{path}: [{name}] has address = {entry!r}, not an address")
        for field_ in sets:
            g, offset = global_field(path, name, field_)
            if g not in named_globals:
                raise RecompileError(f"{path}: [{name}] sets global {g}, which [globals] does not list")
            if offset and offset + 4 > named_globals[g]["size"]:
                raise RecompileError(f"{path}: [{name}] sets {field_}, past the end of {g}")
        if entry in out:
            raise RecompileError(f"{path}: [{name}] and [{out[entry].name}] are both {entry:08x}")
        out[entry] = Override(name, entry, tuple(spec.get("args", ())), returns, recompiled, tuple(sets.items()),
                              tuple(thread), frame, keeps_frame, keeps_registers, tuple(precision), noreturn, test,
                              level, dropped, tuple(stray), dead_args, tuple(constants), states,
                              heap)
    return out


def load_strays(path: str) -> dict[int, tuple[int, ...]]:
    """[strays]: the places in recompiled functions that the scan for code
    pointers takes for entries of their own from data that holds no
    pointer, as `0x<function> = [addresses]`. The report leaves them out."""
    spec = _read(path).get("strays", {})
    if not isinstance(spec, dict):
        raise RecompileError(f"{path}: [strays] is not a table")
    out = {}
    for key, places in spec.items():
        try:
            va = int(key, 16) if key.startswith("0x") else -1
        except ValueError:
            va = -1
        if not 0 < va < 1 << 32:
            raise RecompileError(f"{path}: [strays] has {key}, not the address of a function")
        if not isinstance(places, list) or not places or \
                not all(isinstance(a, int) and not isinstance(a, bool) for a in places):
            raise RecompileError(f"{path}: [strays] has {key} = {places!r}, not a list of addresses")
        out[va] = tuple(places)
    return out


def stack_args(args) -> int:
    """How many of an override's args (its kinds in overrides.toml) are on
    the stack: those not in a register or the x87 stack."""
    return sum("=" not in a for a in args)


def names(path: str, img) -> Names:
    """The named globals and imports of `img` (pe.Image). Each global must
    be data of the image, and every import must be in its import table: a
    missing one is a mistake in overrides.toml (a misspelt name or another
    DLL)."""
    table = _read(path)
    named = _globals(path, table)
    for n, where in named.items():
        a = where["address"]
        sec = img.section_of(a)
        if sec is None or sec.executable or img.section_of(a + where["size"] - 1) is not sec:
            raise RecompileError(f"{path}: global {n} at {a:08x} is not data of the image")
    slots = {}
    for imp in img.imports:
        slots.setdefault((imp.dll.lower().removesuffix(".dll"), imp.name), imp)
    im = {}
    for n, (dll, exported) in _imports(path, table).items():
        imp = slots.get((dll, exported))
        if imp is None:
            raise RecompileError(f"{path}: import {dll}!{exported} is not in the image's import table")
        im[n] = (imp.dll, imp.iat)
    entries = {ov.name: va for va, ov in load(path).items()}
    return Names({n: where["address"] for n, where in named.items()}, im,
                 {n: where["size"] for n, where in named.items() if where["size"] != 4}, entries)


def header(names: Names, what: str) -> str:
    """The C++ header with `names`' constants (civ3/include/civ3/override.h
    includes it as civ3_names.h). `what` says where they come from."""
    out = [f"// Generated by tools/recomp: {what}. Do not edit.", "#pragma once", "", "#include <cstdint>", "",
           "namespace civ3::globals {"]
    out += [f"inline constexpr uint32_t {n} = 0x{a:08x}u;" for n, a in sorted(names.globals.items())]
    out += ["} // namespace civ3::globals", "", "// The IAT slots of the imports.", "namespace civ3::imports {"]
    out += [f"inline constexpr uint32_t {n} = 0x{a:08x}u; // {dll}" for n, (dll, a) in sorted(names.imports.items())]
    out += ["} // namespace civ3::imports", "", "// The entries of the functions.", "namespace civ3::entries {"]
    out += [f"inline constexpr uint32_t {n} = 0x{a:08x}u;" for n, a in sorted(names.entries.items())]
    out += ["} // namespace civ3::entries", ""]
    return "\n".join(out)


def runs(fn, noreturn: set[int]) -> list:
    """The instructions of `fn` that can run: those its entry and resume
    points reach, but not past a call to a function of `noreturn`."""
    out, seen, work = [], set(), [fn.entry, *fn.resumes]
    while work:
        b = fn.blocks.get(work.pop())
        if b is None or b.start in seen:
            continue
        seen.add(b.start)
        for ins in b.insns:
            out.append(ins)
            if ins.i.flow_control == ix.FlowControl.CALL and ins.i.op0_kind == ix.OpKind.NEAR_BRANCH32 and \
                    ins.i.near_branch_target in noreturn:
                break
        else:
            work += b.succs
    return out


def frame_end(fn, ov: Override, noreturn: set[int], functions: dict | None = None) -> int:
    """Where the function's frame ends, by offset from its entry esp: past
    its return address and the arguments its ret pops, and those of a
    function with dead_args, which its callers never read. One that returns
    only through tail jumps (map_reveal) pops what their targets pop,
    as a tail call leaves its caller's arguments where the target's are."""
    return 4 + tail_popped(fn, noreturn, functions or {}) + (4 * stack_args(ov.args) if ov.dead_args else 0)


def tail_popped(fn, noreturn: set[int], functions: dict) -> int:
    """popped(), or for a function without a ret that it reaches, what the
    functions it tail-jumps to pop, where they agree."""
    reached = {ins.ip for ins in runs(fn, noreturn)}
    if any(b.kind == "ret" and b.last.ip in reached for b in fn.blocks.values()):
        return popped(fn, noreturn)
    tails = {b.target for b in fn.blocks.values() if b.kind == "tail" and b.last.ip in reached}
    ns = {popped(functions[t], noreturn) for t in tails if t in functions}
    return ns.pop() if len(ns) == 1 and len(tails) == len([t for t in tails if t in functions]) else popped(fn, noreturn)


def check_dead_args(prog: Program, overrides: dict[int, Override]):
    """Refuses `dead_args` for a function whose callers might read its stack
    arguments after it returns: one that pops them (`ret n`), whose address
    is taken (a relocation to its entry) or that a tail jump reaches, or one
    with a direct call after which the caller does not pop them in a straight
    line of code (pushes, pops, `add`/`sub esp`) without reading them (a pop
    of one into a register reads it). A call
    on that line, before the pop, may only be to a function whose own stack
    arguments the caller pushed since: a hand-written one's by its args, a
    recompiled one's those it addresses (frame.arguments_end; the multiplayer start's initialize_map_music after
    game_start_players). It reads no further."""
    from . import frame
    from .stack import StackDepths
    noreturn = {va for va, ov in overrides.items() if ov.noreturn}
    depths = None

    def reads(target: int) -> int | None:
        """The bytes of stack arguments that a call of `target` may read,
        None if not known."""
        nonlocal depths
        ov = overrides.get(target)
        if ov is not None and not ov.recompiled:
            return 4 * stack_args(ov.args)
        if target not in prog.functions:
            return None
        depths = depths or StackDepths(prog)
        end = frame.arguments_end(prog, prog.functions[target], depths)
        return None if end is None else end - 4

    taken = {prog.img.u32(r) for r in prog.img.relocs}
    for va, ov in sorted(overrides.items()):
        if not ov.dead_args:
            continue

        def refuse(why: str):
            raise RecompileError(f"override {ov.name}: {va:08x} has dead_args, but {why}")

        size = 4 * stack_args(ov.args)
        if popped(prog.functions[va], noreturn):
            refuse("pops its arguments")
        if va in taken:
            refuse("its address is taken")
        for caller in prog.functions.values():
            for b in caller.blocks.values():
                if b.kind in ("tail", "tailcc") and b.target == va:
                    refuse(f"{b.last.ip:08x} jumps to it")
                for k, ins in enumerate(b.insns):
                    if ins.i.mnemonic == ix.Mnemonic.CALL and ins.i.op0_kind == ix.OpKind.NEAR_BRANCH32 and \
                            ins.i.near_branch_target == va:
                        why = _pops_unread(prog, reads, noreturn, caller, b, k + 1, size)
                        if why:
                            refuse(f"after its call at {ins.ip:08x} {why}")


def _pops_unread(prog: Program, reads, noreturn: set[int], caller, b, k: int, size: int) -> str:
    """Why the code from instruction k of block b on might read the `size`
    bytes of arguments at esp before it pops them; "" if it cannot."""
    depth = 0  # bytes pushed since the call returned
    seen = set()
    while True:
        for ins in b.insns[k:]:
            i = ins.i
            for n in range(i.op_count):
                if i.op_kind(n) == ix.OpKind.MEMORY and ix.Register.ESP in (i.memory_base, i.memory_index):
                    disp = (i.memory_displacement ^ 0x80000000) - 0x80000000
                    if i.memory_index == ix.Register.ESP or 0 <= disp - depth < size:
                        return f"{ins.ip:08x} reads them"
                elif i.op_kind(n) == ix.OpKind.REGISTER and i.op_register(n) == ix.Register.ESP and \
                        not (n == 0 and i.mnemonic in (ix.Mnemonic.ADD, ix.Mnemonic.SUB) and
                             i.op1_kind in (ix.OpKind.IMMEDIATE8TO32, ix.OpKind.IMMEDIATE32)):
                    return f"{ins.ip:08x} uses esp"
            if i.mnemonic == ix.Mnemonic.PUSH:
                depth += 4
            elif i.mnemonic == ix.Mnemonic.POP:
                if 0 <= -depth < size:
                    return f"{ins.ip:08x} reads them"
                depth -= 4
            elif i.mnemonic in (ix.Mnemonic.ADD, ix.Mnemonic.SUB) and i.op0_register == ix.Register.ESP:
                imm = (i.immediate(1) & 0xFFFFFFFF ^ 0x80000000) - 0x80000000
                depth += -imm if i.mnemonic == ix.Mnemonic.ADD else imm
            elif i.mnemonic == ix.Mnemonic.CALL:
                n = reads(i.near_branch_target) if i.op0_kind == ix.OpKind.NEAR_BRANCH32 else None
                if n is None or n > depth:
                    return f"{ins.ip:08x} calls code that may reach them"
                depth -= popped(prog.functions[i.near_branch_target], noreturn)
            if depth <= -size:
                return ""
            if depth < 0:
                return f"{ins.ip:08x} pops them in part"
        if b.kind not in ("fall", "jmp") or len(b.succs) != 1 or b.succs[0] in seen:
            return f"{b.last.ip:08x} branches before it pops them"
        seen.add(b.start)
        b, k = caller.blocks[b.succs[0]], 0


def frame_keeps(*tables: dict[int, Override]) -> dict[int, tuple[tuple[int, int], ...]]:
    """The hand-written functions of `tables` that do not keep their whole
    frame, by entry, with the bytes of it that they keep (keeps_frame)."""
    return {va: ov.keeps_frame for t in tables for va, ov in t.items() if not ov.recompiled and not ov.frame}


def popped(fn, noreturn: set[int]) -> int:
    """The argument bytes the function's `ret` pops, of the rets it can reach
    with `noreturn` the functions that do not return (runs()); for a
    function that reaches none (the C runtime's entry, which ends in exit),
    of all of them; none for one that has none (fast_error_exit, which ends
    in ExitProcess)."""
    reached = {ins.ip for ins in runs(fn, noreturn)}
    rets = [b for b in fn.blocks.values() if b.kind == "ret"]
    if not rets:
        return 0
    ns = {b.last.i.immediate(0) if b.last.i.op_count else 0 for b in [b for b in rets if b.last.ip in reached] or rets}
    if len(ns) != 1:
        raise RecompileError(f"{fn.entry:08x} returns with ret {', '.join(map(str, sorted(ns)))}")
    return ns.pop()


def reachable(prog: Program, owners: dict[int, set[int]]) -> set[int]:
    """The functions that can run: those whose code the image's entry, an
    export, a code pointer (in data or an immediate) or a switch table
    points into, and those that they call or tail-jump to, and so on. The
    others only the function discovery's metadata knows of, such as the C
    runtime's math entries that nothing calls."""
    roots = prog.code_pointers | set(prog.img.exports.values()) | {prog.img.entry}
    for fn in prog.functions.values():
        for b in fn.blocks.values():
            if b.kind == "jmpi" and b.switch:
                roots |= set(b.switch)
    work = sorted({f for a in roots for f in owners.get(a, ())} | (roots & prog.functions.keys()))
    live: set[int] = set()
    while work:
        va = work.pop()
        if va in live or va not in prog.functions:
            continue
        live.add(va)
        fn = prog.functions[va]
        work += fn.calls
        work += [b.target for b in fn.blocks.values() if b.kind in ("tail", "tailcc")]
    return live


def stray_of(prog: Program, fn, code: list, f: int) -> bool:
    """Whether `f` is an entry that the scan for code pointers takes from
    within `code`, the instructions of `fn` past its entry: at one of
    them, or inside one, where the bytes it takes for a pointer happen to
    fall."""
    return f != fn.entry and f in prog.scanned and any(ins.ip <= f < ins.ip + ins.len for ins in code)


def check_strays(prog: Program, strays: dict[int, tuple[int, ...]], overrides: dict[int, Override]):
    """Refuses a stray of [strays] (load_strays()) that is no entry the scan
    for code pointers takes from its function's code, and one of a
    hand-written function, whose `stray` has it."""
    noreturn = {va for va, ov in overrides.items() if ov.noreturn}
    for va, places in sorted(strays.items()):
        fn = prog.functions.get(va)
        if fn is None:
            raise RecompileError(f"[strays] has {va:08x}, which is not the entry of a function")
        if va in overrides and not overrides[va].recompiled:
            raise RecompileError(f"[strays] has {va:08x}, which is hand-written: its `stray` lists them")
        code = runs(fn, noreturn)
        for f in places:
            if not stray_of(prog, fn, code, f):
                raise RecompileError(f"[strays]: {f:08x} is no entry that the scan for code pointers takes "
                                     f"from {va:08x}'s code")


def check(prog: Program, overrides: dict[int, Override]):
    """Refuses overrides whose calling convention a hand-written function
    cannot keep: it reads and writes the Cpu at its entry and return only.
    A recompiled function that hand-written code calls must likewise take
    and return nothing in the flags and return to its caller. Runs after
    emit.analyze_flags and emit.analyze_returns.

    A function whose only resume points are __except blocks and catch
    continuations is accepted, without them: only exception dispatch enters
    those, and guest exceptions are never dispatched (the HLE traps in
    RaiseException and RtlUnwind, and a fault traps; docs/ARCHITECTURE.md,
    "Calls"), so no filter or handler of its __try blocks can run. The
    hand-written function leaves its __try blocks out, and the recompiled
    copies of its filters, which _except_handler3 alone calls, stay
    unreachable. A setjmp return is still refused: longjmp reaches it.

    Code past a call to a function that never returns (exit) is not the
    function's either: its CFG runs on into what follows, which can
    be the next function (arena_alloc), but the original never gets
    there.

    Code shared with a function that is hand-written too keeps no
    recompiled copy, and one that nothing can reach (reachable()) keeps one
    that never runs."""
    noreturn = {va for va, ov in overrides.items() if ov.noreturn}
    owners: dict[int, set[int]] = {}  # instruction -> functions whose CFG has it
    for va, fn in prog.functions.items():
        for b in fn.blocks.values():
            for ins in b.insns:
                owners.setdefault(ins.ip, set()).add(va)
    hand_written = {va for va, ov in overrides.items() if not ov.recompiled}
    live = reachable(prog, owners)
    for va, ov in sorted(overrides.items()):
        fn = prog.functions.get(va)
        if fn is None:
            raise RecompileError(f"override {ov.name}: {va:08x} is not the entry of a function")
        why = None
        if ov.recompiled:
            if va in prog.flag_entry_funcs:
                why = f"reads {', '.join(sorted(prog.flag_entry_funcs[va]))} on entry"
            elif va in prog.flag_return_funcs:
                why = "returns a result in the flags"
            elif any(f == va for f, _ in prog.far_rets) or va in prog.return_frames:
                why = "does not always return to its caller"
            if why:
                raise RecompileError(f"recompiled {ov.name}: {va:08x} {why}, which a hand-written caller "
                                     "cannot handle")
            continue
        if va in prog.flag_entry_funcs:
            why = f"reads {', '.join(sorted(prog.flag_entry_funcs[va]))} on entry"
        elif va in prog.flag_return_funcs:
            why = "returns a result in the flags"
        elif any(f == va for f, _ in prog.far_rets):
            why = "returns through another stack slot than its caller's"
        elif va in prog.return_frames:
            why = "can be left by a callee's return through another stack slot"
        elif set(fn.resumes) - set(fn.eh_resumes):
            why = "has resume points that non-local jumps enter"
        else:
            # Code of the function that another function's CFG also holds:
            # that copy would stay recompiled. The filters of its own scope
            # table may share it (the CRT entry's falls through from its
            # code), as they stay unreachable, below, and so may functions
            # that are hand-written too or that nothing reaches. So may the
            # entries of its `stray`: data that the scan for code pointers
            # takes for pointers into it, whose copies never run.
            insns = runs(fn, noreturn)
            code = {ins.ip for ins in insns}
            for f in ov.strays:
                if not stray_of(prog, fn, insns, f):
                    raise RecompileError(f"override {ov.name}: its stray {f:08x} is no entry that the scan for "
                                         "code pointers takes from its code")
            shared = sorted(f for f in {f for ip in code for f in owners[ip]}
                            - {va} - set(fn.eh_filters) - hand_written - set(ov.strays) if f in live)
            if shared:
                why = f"shares code with {', '.join(f'{f:08x}' for f in shared[:4])}"
        if why:
            raise RecompileError(f"override {ov.name}: {va:08x} {why}, which a hand-written function cannot do")


def check_returns(prog: Program, overrides: dict[int, Override], res: registers.Result):
    """Refuses a hand-written function whose result is a bool in al, a word
    in ax or none when its callers read more of eax as a value (registers.py's known
    reads): what they read after an indirect call that might reach it is
    any function's (maybe), and a push that only reserves a slot does not
    read it. Nor does a merge of an upper part with a lower one the code
    wrote since (`mov al, [m]; mov ecx, eax; and ecx, 0FFh`), unless
    data/reads.toml has it among the merges that change the game
    (docs/re/stack.md)."""
    eax = registers.parse(["eax"])
    reads = os.path.join(os.path.dirname(__file__), "data", "reads.toml")
    with open(reads, "rb") as f:
        game = set(tomllib.load(f).get("game", []))
    for va, ov in sorted(overrides.items()):
        if ov.recompiled or ov.returns not in RETURNED_EAX or va not in res.ret:
            continue
        read = res.ret[va] >> registers.VALUE_KNOWN & registers.ALL & eax & ~RETURNED_EAX[ov.returns]
        if read:
            merged = other = 0
            for (_, ip, how), parts in res.trace(va, read, known=True).items():
                if how == "merge" and ip not in game:
                    merged |= parts
                else:
                    other |= parts
            read &= ~(merged & ~other)
        if read:
            raise RecompileError(f"override {ov.name}: {va:08x} returns {ov.returns}, but its callers read "
                                 f"{', '.join(registers.names(read))} after it")
