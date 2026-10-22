"""The overrides suite's test of the C runtime's heap (civ3/crt/heap.cpp,
docs/re/crt.md, "The heap"): the overrides that overrides.toml marks
`test = "heap"`.

The heap keeps its state across calls, and random states of one call's
arguments would make no heap to work on, so the test runs sequences of
calls instead, from _heap_init on: malloc, operator new, _nh_malloc with
and without the new handler, calloc, realloc, free, operator delete and
_msize, mostly on the blocks earlier calls returned, with sizes around the
small-block heap's threshold and the 16-byte rounding, frees in every
order, reallocs that grow in place and move, zero sizes, null pointers,
sizes near 0xFFFFFFE0, and allocations that fail, with and without the new
handler. Each state is a script that a driver runs, two of a pair of tests
as the rest of the suite (gen_overrides): the hand-written functions and
the recompiled ones, each against the originals under Unicorn.

The world is in the BIG region (harness.BIG): the process heap and the
address space that VirtualAlloc reserves, which stubs of the heap's
imports (HeapCreate, HeapAlloc, HeapReAlloc, HeapFree, HeapSize,
HeapDestroy, VirtualAlloc, VirtualFree) hand out: blocks of the process
heap are carved one after another, with their size in a header, and never
reused; a growing HeapReAlloc moves its block, a shrinking one keeps it;
reservations are 64 KiB aligned, and committed pages read as zero, as
Windows' do the first time and after a decommit, which is all the
small-block heap commits. Every call of theirs is recorded in the call
log, and the allocations among them (HeapCreate, HeapAlloc, a growing
HeapReAlloc and VirtualAlloc) fail where the state's 64-bit mask has a bit
for their running count, so that every failure path runs. The new handler
is a guest function that returns 1 as many times as the state says, then
0.

After each call the driver notes in the call log the call's index, every
register it leaves but ebp (eax, ebx, esi, edi and esp, and of ecx and edx
what the function keeps: all of them with `frame = true`, else the parts
its `keeps` lists) and a hash of the heap's bookkeeping: the stubs' state, and
Steam's small-block heap's globals, its region headers, and the
bookkeeping of the region it allocated from last with that region's group
in use, so that a difference shows at the call that makes it. The rest of
memory, the blocks' bytes among it, is compared at the end. Each call runs
on a stack of its own in BIG (the last WINDOWS - 1 calls; the earlier
ones share the first), whose frames are compared as the rest of the suite
compares a function's frame, so that what each call leaves below its
stack is compared too.

realloc's calls of malloc (for a null block) and free (for a size of 0),
and operator delete's of free, reach the stubs of gen_overrides.GAME_STUBS
on both sides, as everywhere in the suite: hand-written code calls them by
name, and the stubs take those names in the tester. So the scripts free
blocks with free, and operator delete's blocks stay allocated.

GOG's runtime uses the process heap alone (its __heap_select chooses it on
Windows XP, which GetVersionExA's stub reports, as the HLE's does), so its
states never reach the small-block heaps; Steam's always uses its
small-block heap. Steam's regions are 1 MiB, of which the world has room
for nine: some states fill more than one, so that new regions, decommitted
groups and released regions come up, and some make the array of headers
look full, so that it grows.
"""

from __future__ import annotations

import random
import types
from dataclasses import dataclass

from .. import registers
from . import templates as T
from .gen_funcs import copy_snippet, globals_init
from .harness import BIG, BIG_SIZE, M32, OPT_FUNC, OPT_NO_DEMAND, STACK, STACK_SIZE, Snippet, StateGen, Test

EXE = "Civ3Conquests.exe"
# The functions the driver calls; it reaches the others through them.
DRIVEN = ("_heap_init", "malloc", "operator_new", "_nh_malloc", "calloc", "realloc", "free", "operator_delete",
          "_msize")

# The world, at the start of BIG: the process heap's next free byte and
# end, the allocations so far and the mask of those that fail (64 bits),
# the next address VirtualAlloc reserves and the end, how many more times
# the new handler says it freed something, the driver's own esp, the
# number of operations and the first that has a stack of its own, and the
# registers of the last call.
W_NEXT, W_END, W_COUNT, W_FAIL, W_FAIL_HI, W_VNEXT, W_VEND, W_NEWH = (BIG + 4 * k for k in range(8))
W_ESP, W_OPS, W_WINDOWED = BIG + 0x20, BIG + 0x24, BIG + 0x28
W_REGS = BIG + 0x40  # eax, ecx, edx, ebx, esi, edi and esp after the last call
REGS = ("eax", "ecx", "edx", "ebx", "esi", "edi", "esp")
# The heap stubs' fields, which the hash covers.
W_HASHED = (W_NEXT, W_COUNT, W_VNEXT, W_NEWH)
LOCKS = BIG + 0x100  # the critical sections of the heap's lock and the lock-table lock
SCRIPT = BIG + 0x1000
OP_SIZE = 12  # (operation, argument, argument)
SCRIPT_MAX = 0xF000 // OP_SIZE
SLOTS = BIG + 0x10000  # each operation's result
QUEUE = BIG + 0x20000  # the generic stubs' results (EnterCriticalSection's)
# The heap of the stubs of malloc and free, which realloc and operator
# delete call (gen_overrides.GAME_STUBS).
STUB_HEAP, STUB_HEAP_SIZE = BIG + 0x30000, 0x10000
STACKS, WINDOW = BIG + 0x40000, 0x2000
WINDOWS = 64
STACK_TOP = STACKS + WINDOWS * WINDOW
LOG_AREA, LOG_AREA_SIZE = BIG + 0xC0000, 0x40000
# What a call log has for an argument that points into a stack (the
# tests' or the heap test's), whose place depends on the depths of the calls
# that lead to the stub; what stubs write through it is compared as memory.
STACK_ARGUMENT = 0x57AC0000
HEAP, HEAP_END = BIG + 0x100000, BIG + 0x700000
VSPACE, VSPACE_END = BIG + 0x700000, BIG + BIG_SIZE
HEAP_HANDLE = 0x00150000
HEAP_MAGIC = 0x50414548  # 'HEAP' in a block's header, which is 16 bytes
FREED_MAGIC = 0x45455246  # 'FREE'

OP_INIT, OP_MALLOC, OP_NEW, OP_NH_MALLOC, OP_CALLOC, OP_REALLOC, OP_FREE, OP_DELETE, OP_MSIZE, OP_SET = range(10)
TARGETS = {OP_INIT: "_heap_init", OP_MALLOC: "malloc", OP_NEW: "operator_new", OP_NH_MALLOC: "_nh_malloc",
           OP_CALLOC: "calloc", OP_REALLOC: "realloc", OP_FREE: "free", OP_DELETE: "operator_delete",
           OP_MSIZE: "_msize"}
# The operations whose first argument is a block, the result of an earlier
# operation (its index), or null for NULL_REF.
BLOCK_OPS = (OP_REALLOC, OP_FREE, OP_DELETE, OP_MSIZE)
NULL_REF = M32

FNV_BASIS, FNV_PRIME = 0x811C9DC5, 0x01000193
# Unicorn's (translation blocks) and the lifted code's (seconds) limits: the
# scripts that fill regions run thousands of calls.
LIMITS = (0x80000000, 60)
RANDOM_STATES = 48

# The small-block heap's (civ3/include/civ3/crt/heap.h): its threshold,
# block and region sizes, a header's and the region bookkeeping's.
THRESHOLD = 0x3F8
HEADER_SIZE, REGION_HEAD, GROUP_SIZE = 0x14, 0x144, 0x204
SBH_GLOBALS = ("__sbh_pHeaderList", "__sbh_cntHeaderList", "__sbh_sizeHeaderList", "__sbh_pHeaderScan",
               "__sbh_pHeaderDefer", "__sbh_indGroupDefer")


# ------------------------------------------------------- guest code


def stack_masked(load: str) -> list[str]:
    """`load` into eax, with a stack address replaced by STACK_ARGUMENT."""
    out = [load]
    for lo, hi in ((STACK, STACK + STACK_SIZE), (STACKS, STACK_TOP)):
        out += [f"cmp eax, {lo:#x}", "jb 47f", f"cmp eax, {hi:#x}", "jae 47f", f"mov eax, {STACK_ARGUMENT:#x}", "47:"]
    return out


def should_fail(reg: str, fail: str) -> list[str]:
    """Code that counts an allocation and jumps to `fail` if the state's mask
    fails it. It uses `reg`."""
    return [f"mov {reg}, dword ptr [{W_COUNT:#x}]", f"inc dword ptr [{W_COUNT:#x}]", f"and {reg}, 63",
            f"bt dword ptr [{W_FAIL:#x}], {reg}", f"jc {fail}"]


def carve(size: str, fail: str) -> list[str]:
    """Code that carves a block of `size` bytes (a register other than eax and
    edx, kept) from the process heap into eax, or jumps to `fail`. It uses
    edx."""
    return [f"mov eax, dword ptr [{W_NEXT:#x}]", f"mov edx, dword ptr [{W_END:#x}]", "sub edx, eax", "sub edx, 0x20",
            f"jb {fail}", f"cmp {size}, edx", f"ja {fail}", f"lea edx, [eax+{size}+0x1f]", "and edx, -16",
            f"mov dword ptr [{W_NEXT:#x}], edx", f"mov dword ptr [eax], {size}",
            f"mov dword ptr [eax+4], {HEAP_MAGIC:#x}", "add eax, 16"]


def import_stubs() -> dict:
    """The heap's imports over the world, and GetVersionExA, which reports
    Windows XP as the HLE's does, with GetEnvironmentVariableA, which finds
    nothing (GOG's __heap_select): Guests by name."""
    from .gen_overrides import Guest
    heap_alloc = should_fail("ecx", "3f") + ["mov ecx, dword ptr [esp+12]", "push edi"] + carve("ecx", "2f") + [
        "test byte ptr [esp+12], 8", "jz 1f", "mov edi, eax", "push eax", "xor eax, eax", "rep stosb", "pop eax",
        "jmp 1f", "2:", "xor eax, eax", "1:", "pop edi", "ret 12", "3:", "xor eax, eax", "ret 12"]
    # A shrinking block keeps its place, a growing one moves.
    heap_realloc = ["push esi", "push edi", "mov esi, dword ptr [esp+20]", "mov ecx, dword ptr [esp+24]",
                    "cmp ecx, dword ptr [esi-16]", "ja 5f", "mov dword ptr [esi-16], ecx", "mov eax, esi", "jmp 9f",
                    "5:"] + should_fail("edx", "8f") + carve("ecx", "8f") + [
        "mov ecx, dword ptr [esi-16]", "mov edi, eax", "rep movsb", "jmp 9f", "8:", "xor eax, eax", "9:",
        "pop edi", "pop esi", "ret 16"]
    # Reservations are 64 KiB aligned; a commit gives zeroed pages.
    virtual_alloc = should_fail("ecx", "3f") + [
        "test dword ptr [esp+12], 0x2000", "jz 5f", f"mov eax, dword ptr [{W_VNEXT:#x}]",
        "mov ecx, dword ptr [esp+8]", "add ecx, 0xffff", "and ecx, -0x10000", f"mov edx, dword ptr [{W_VEND:#x}]",
        "sub edx, eax", "cmp ecx, edx", "ja 3f", "add ecx, eax", f"mov dword ptr [{W_VNEXT:#x}], ecx", "ret 16",
        "5:", "push edi", "mov edi, dword ptr [esp+8]", "mov ecx, dword ptr [esp+12]", "shr ecx, 2",
        "xor eax, eax", "rep stosd", "pop edi", "mov eax, dword ptr [esp+4]", "ret 16",
        "3:", "xor eax, eax", "ret 16"]
    version = ["mov eax, dword ptr [esp+4]", "mov dword ptr [eax+4], 5", "mov dword ptr [eax+8], 1",
               "mov dword ptr [eax+12], 2600", "mov dword ptr [eax+16], 2", "mov eax, 1", "ret 4"]
    stubs = {
        "HeapCreate": Guest(3, tuple(should_fail("ecx", "3f") + [f"mov eax, {HEAP_HANDLE:#x}", "ret 12", "3:",
                                                                 "xor eax, eax", "ret 12"])),
        "HeapDestroy": Guest(1, ("mov eax, 1", "ret 4")),
        "HeapAlloc": Guest(3, tuple(heap_alloc)),
        "HeapReAlloc": Guest(4, tuple(heap_realloc)),
        "HeapFree": Guest(3, ("mov eax, dword ptr [esp+12]", f"mov dword ptr [eax-12], {FREED_MAGIC:#x}",
                              "mov eax, 1", "ret 12")),
        "HeapSize": Guest(3, ("mov eax, dword ptr [esp+12]", "mov eax, dword ptr [eax-16]", "ret 12")),
        "VirtualAlloc": Guest(4, tuple(virtual_alloc)),
        "VirtualFree": Guest(3, ("mov eax, 1", "ret 12")),
        "GetVersionExA": Guest(1, tuple(version)),
        "GetEnvironmentVariableA": Guest(3, ("xor eax, eax", "ret 12")),
        # The locale's lock of strtol's toupper, which __heap_select reaches
        # only with __MSVCRT_HEAP_SELECT set, and never in the C locale.
        "InterlockedIncrement": Guest(1, ("xor eax, eax", "ret 4")),
        "InterlockedDecrement": Guest(1, ("xor eax, eax", "ret 4")),
    }
    return stubs


# The new handler: 1 (it freed something) while W_NEWH counts down, then 0.
NEW_HANDLER = ("xor eax, eax", f"cmp dword ptr [{W_NEWH:#x}], eax", "je 1f", f"dec dword ptr [{W_NEWH:#x}]",
               "inc eax", "1:", "ret")


def hash_dwords(start: str, count: str, n: int) -> list[str]:
    """Code that goes on with the hash in eax over `count` dwords (a register,
    which it clears) from `start` (esi, which it advances)."""
    return [f"{n}:", f"test {count}, {count}", f"jz {n + 1}f", "xor eax, dword ptr [esi]",
            f"imul eax, eax, {FNV_PRIME:#x}", "add esi, 4", f"dec {count}", f"jmp {n}b", f"{n + 1}:"]


def hash_function(places: dict[str, int], sbh: bool) -> tuple[str, ...]:
    """HEAP_hash: an FNV-1a hash of the heap's bookkeeping in eax (see the
    module's docstring), the small-block heap's if `sbh`."""
    out = ["push esi", "push ebx", f"mov eax, {FNV_BASIS:#x}"]
    for a in W_HASHED:
        out += [f"xor eax, dword ptr [{a:#x}]", f"imul eax, eax, {FNV_PRIME:#x}"]
    if sbh:
        lst, cnt, scan = (places[n] for n in ("__sbh_pHeaderList", "__sbh_cntHeaderList", "__sbh_pHeaderScan"))
        for n in SBH_GLOBALS:
            out += [f"xor eax, dword ptr [{places[n]:#x}]", f"imul eax, eax, {FNV_PRIME:#x}"]
        out += [f"mov esi, dword ptr [{lst:#x}]", "test esi, esi", "jz 9f", f"mov ecx, dword ptr [{cnt:#x}]",
                "lea ecx, [ecx+ecx*4]"] + hash_dwords("esi", "ecx", 10)
        # The region allocated from last, if the scan is one of the headers.
        out += [f"mov ebx, dword ptr [{scan:#x}]", f"mov esi, dword ptr [{lst:#x}]", f"mov ecx, dword ptr [{cnt:#x}]",
                "lea ecx, [ecx+ecx*4]", "lea ecx, [esi+ecx*4]", "cmp ebx, esi", "jb 9f", "cmp ebx, ecx", "jae 9f",
                "mov ebx, dword ptr [ebx+16]", "mov esi, ebx", f"mov ecx, {REGION_HEAD // 4}"] + \
            hash_dwords("esi", "ecx", 20) + \
            ["mov ecx, dword ptr [ebx]", "cmp ecx, 32", "jae 9f", f"imul ecx, ecx, {GROUP_SIZE}",
             f"lea esi, [ebx+ecx+{REGION_HEAD}]", f"mov ecx, {GROUP_SIZE // 4}"] + hash_dwords("esi", "ecx", 30)
    return tuple(out + ["9:", "pop ebx", "pop esi", "ret"])


def driver(name: str, targets: dict[str, str], kept: dict[str, tuple[int, int]]) -> Snippet:
    """The driver at label `name`: it runs the script at SCRIPT, calling
    targets[fn] for the operations on the stack of each (window 0 for those
    before W_WINDOWED, then one each), keeps each result in SLOTS, and notes
    each call (HEAP_note) with its index, the registers it left (REGS, of
    ecx and edx the bits kept[fn]) and HEAP_hash's hash. A block argument
    is an earlier result, which free and delete use up, and realloc too
    unless it fails; a used one is null. _msize of a null block is not
    called (its result is -1). It stops after a failed _heap_init, and
    returns the number of operations run."""
    lines = [f"{name}:", "push ebx", "push esi", "push edi", "push ebp", f"mov dword ptr [{W_ESP:#x}], esp",
             f"mov esi, {SCRIPT:#x}", "xor ebp, ebp",
             "10:", f"cmp ebp, dword ptr [{W_OPS:#x}]", "jae 19f",
             "mov eax, ebp", f"sub eax, dword ptr [{W_WINDOWED:#x}]", "jge 11f", "mov eax, -1", "11:", "inc eax",
             "shl eax, 13", f"mov esp, {STACK_TOP:#x}", "sub esp, eax",
             "mov eax, dword ptr [esi]",
             f"cmp eax, {OP_SET}", "jne 13f", "mov ecx, dword ptr [esi+4]", "mov edx, dword ptr [esi+8]",
             "mov dword ptr [ecx], edx", "jmp 15f", "13:"]
    for op, fn in TARGETS.items():
        lines += [f"cmp eax, {op}", f"jne {30 + op}f"]
        if op in BLOCK_OPS:
            # The block argument, in edi.
            lines += ["xor edi, edi", "mov ecx, dword ptr [esi+4]", f"cmp ecx, {NULL_REF:#x}", "je 12f",
                      f"mov edi, dword ptr [{SLOTS:#x}+ecx*4]", "12:"]
        if op == OP_MSIZE:
            lines += ["or eax, -1", "test edi, edi", "jz 15f"]
        if op in BLOCK_OPS:
            lines += ["push dword ptr [esi+8]"] if op == OP_REALLOC else []
            lines += ["push edi"]
        elif op in (OP_NH_MALLOC, OP_CALLOC):
            lines += ["push dword ptr [esi+8]", "push dword ptr [esi+4]"]
        else:
            lines += ["push dword ptr [esi+4]"]
        lines += [f"call {targets[fn]}"]
        lines += [f"and {r}, {m:#x}" for r, m in zip(("ecx", "edx"), kept[fn]) if m != M32]
        lines += ["jmp 15f", f"{30 + op}:"]
    lines += ["jmp 19f",
              "15:", *(f"mov dword ptr [{W_REGS + 4 * k:#x}], {r}" for k, r in enumerate(REGS)),
              f"mov esp, dword ptr [{W_ESP:#x}]",
              f"mov dword ptr [{SLOTS:#x}+ebp*4], eax",
              # The block used up.
              "mov ecx, dword ptr [esi]", f"cmp ecx, {OP_FREE}", "je 16f", f"cmp ecx, {OP_DELETE}", "je 16f",
              f"cmp ecx, {OP_REALLOC}", "jne 17f", "test eax, eax", "jnz 16f", "cmp dword ptr [esi+8], 0", "jne 17f",
              "16:", "mov ecx, dword ptr [esi+4]", f"cmp ecx, {NULL_REF:#x}", "je 17f",
              f"mov dword ptr [{SLOTS:#x}+ecx*4], 0",
              "17:", "call HEAP_hash", "push eax",
              *(f"push dword ptr [{W_REGS + 4 * k:#x}]" for k in reversed(range(len(REGS)))),
              "push ebp", "call HEAP_note", f"add esp, {4 * (len(REGS) + 2)}",
              f"cmp dword ptr [esi], {OP_INIT}", "jne 18f", f"cmp dword ptr [{W_REGS:#x}], 0", "je 19f",
              "18:", f"add esi, {OP_SIZE}", "inc ebp", "jmp 10b",
              "19:", f"mov esp, dword ptr [{W_ESP:#x}]", "mov eax, ebp", "pop ebp", "pop edi", "pop esi",
              "pop ebx", "ret"]
    return Snippet(lines, name=name)


# ------------------------------------------------------- the scripts


class Script:
    """A script of operations, with the blocks it expects to be live (the
    driver uses up blocks by their results, so a guess that is wrong only
    gives a null)."""

    def __init__(self, rng: random.Random, release: str):
        self.rng = rng
        self.release = release
        self.ops: list[tuple[int, int, int]] = []
        self.live: list[int] = []

    def op(self, code: int, a: int = 0, b: int = 0) -> int:
        self.ops.append((code, a & M32, b & M32))
        return len(self.ops) - 1

    def init(self, mtflag: int = 1):
        return self.op(OP_INIT, mtflag)

    def alloc(self, code: int, a: int, b: int = 0) -> int:
        i = self.op(code, a, b)
        self.live.append(i)
        return i

    def take(self, i: int | None = None) -> int:
        """A live block (or `i`), which the caller uses up."""
        if i is None:
            i = self.live.pop(self.rng.randrange(len(self.live))) if self.live else NULL_REF
        elif i in self.live:
            self.live.remove(i)
        return i

    def free(self, i: int | None = None, delete: bool = False):
        return self.op(OP_DELETE if delete else OP_FREE, self.take(i))

    def realloc(self, size: int, i: int | None = None):
        j = self.op(OP_REALLOC, self.take(i), size)
        self.live.append(j)
        return j

    def set(self, addr: int, value: int):
        return self.op(OP_SET, addr, value)

    def bytes(self) -> bytes:
        if len(self.ops) > SCRIPT_MAX:
            raise ValueError(f"heap: a script of {len(self.ops)} operations is too long")
        return b"".join(v.to_bytes(4, "little") for op in self.ops for v in op)


def rand_size(rng: random.Random) -> int:
    """A size: small, around the threshold or a multiple of 16, larger ones up
    to the region's size, and now and then one too large to allocate."""
    r = rng.random()
    if r < 0.4:
        return rng.randrange(0x400)
    if r < 0.55:
        return THRESHOLD + rng.randrange(-24, 25)
    if r < 0.7:
        return rng.randrange(1, 0x80) * 16 + rng.choice((-1, 0, 1))
    if r < 0.85:
        return rng.randrange(0x400, 0x8000)
    if r < 0.95:
        return rng.randrange(0x8000, 0x80000)
    return rng.choice((0xFFFFFFE0, 0xFFFFFFDF, 0xFFFFFFE1, 0xFFFFFFF0, M32, 0x7FFFFFFF, 0x80000000, 0x10000000,
                       0x01000000))


def rand_ops(s: Script, n: int, places: dict[str, int]):
    """n random operations, mostly on the live blocks."""
    rng = s.rng
    weights = {OP_MALLOC: 24, OP_NEW: 8, OP_NH_MALLOC: 4, OP_CALLOC: 7, OP_REALLOC: 16, OP_FREE: 22, OP_DELETE: 7,
               OP_MSIZE: 6, OP_SET: 2}
    for _ in range(n):
        code = rng.choices(list(weights), list(weights.values()))[0]
        if code in (OP_MALLOC, OP_NEW):
            s.alloc(code, rand_size(rng))
        elif code == OP_NH_MALLOC:
            s.alloc(code, rand_size(rng), rng.choice((0, 1, 2, M32)))
        elif code == OP_CALLOC:
            count = rng.choice((0, 1, 2, 3, 7, 16, 0x10000, 0x80000001)) if rng.random() < 0.3 else rng.randrange(64)
            size = rand_size(rng) if rng.random() < 0.3 else rng.randrange(0x40)
            s.alloc(code, count, size)
        elif code == OP_REALLOC:
            i = NULL_REF if rng.random() < 0.05 else None
            s.realloc(0 if rng.random() < 0.05 else rand_size(rng), i)
        elif code in (OP_FREE, OP_DELETE):
            s.free(NULL_REF if rng.random() < 0.05 else None, delete=code == OP_DELETE)
        elif code == OP_MSIZE:
            s.op(OP_MSIZE, rng.choice(s.live) if s.live and rng.random() < 0.9 else NULL_REF)
        else:
            what = rng.randrange(4)
            if what == 0:
                s.set(places["_newmode"], rng.randrange(2))
            elif what == 1:
                s.set(W_NEWH, rng.choice((0, 1, 2, 5)))
            elif what == 2:
                s.set(W_FAIL, rng.getrandbits(32) & rng.getrandbits(32) & rng.getrandbits(32))
            else:
                s.set(W_FAIL, 0)


def frees(s: Script, blocks: list[int], order: str):
    """Frees `blocks` in allocation order, the reverse, every other one first,
    or at random. (Not with operator delete, whose free is the stub's.)"""
    blocks = list(blocks)
    if order == "reverse":
        blocks.reverse()
    elif order == "random":
        s.rng.shuffle(blocks)
    elif order == "alternate":
        blocks = blocks[::2] + blocks[1::2]
    for i in blocks:
        s.free(i)


@dataclass
class Case:
    """A state: its script, and the world's settings: the mask of the
    allocations that fail, _newmode, whether there is a new handler and how
    many times it says it freed something, and where the process heap and
    the address space end."""
    script: Script
    fail: int = 0
    newmode: int = 0
    handler: bool = False
    newh: int = 0
    heap_end: int = HEAP_END
    vspace_end: int = VSPACE_END


def setup(rng: random.Random, st, case: Case, places: dict[str, int], handler: int):
    """Writes `case`'s world into the state `st`; `places` are the relocated
    places of the named globals, `handler` the new handler's entry."""
    from . import gen_overrides as G

    def w32(a: int, *vals: int):
        st.write(a, b"".join((v & M32).to_bytes(4, "little") for v in vals))

    n = len(case.script.ops)
    w32(BIG, HEAP, case.heap_end, 0, case.fail & M32, case.fail >> 32, VSPACE, case.vspace_end, case.newh)
    w32(W_ESP, 0, n, max(0, n - (WINDOWS - 1)))
    st.write(SCRIPT, case.script.bytes())
    locks = places["_locktable"]
    w32(locks + 4 * 9, LOCKS)
    w32(locks + 4 * 0x11, LOCKS + 0x18)
    w32(places["_newmode"], case.newmode)
    w32(places["_pnhHeap"], handler if case.handler else 0)
    # The generic stubs' thread, heap, call log and queue of results (the
    # critical sections' functions return 0).
    for a, v in ((G.TLS, 0), (G.LAST_ERROR, 0), (G.THREAD_ID, 1), (G.HEAP, STUB_HEAP), (G.HEAP_START, STUB_HEAP),
                 (G.HEAP_END, STUB_HEAP + STUB_HEAP_SIZE), (G.ALLOC_LEFT, M32), (G.TLS_FAILS, 0), (G.LOG_COUNT, 0),
                 (G.LOG_HASH, G.FNV_BASIS), (G.LOG_PTR, LOG_AREA), (G.LOG_END, LOG_AREA + LOG_AREA_SIZE), (G.RESULTS, QUEUE),
                 (G.RESULTS_START, QUEUE), (G.RESULTS_END, QUEUE + 0x40)):
        w32(a, v)
    st.write(QUEUE, bytes(0x40))


def fill(s: Script, n: int, small: bool) -> list[int]:
    """n blocks of the threshold's size, or of small random sizes."""
    rng = s.rng
    return [s.alloc(OP_MALLOC, rng.randrange(1, 0x100) if small and rng.random() < 0.5 else THRESHOLD)
            for _ in range(n)]


def edge_cases(rng: random.Random, release: str, places: dict[str, int]) -> list[Case]:
    """States made for the edge cases (the module's docstring)."""
    sbh = release == "steam"
    out: list[Case] = []

    def script() -> Script:
        s = Script(rng, release)
        s.init()
        return s

    # Zero sizes, null blocks, every size of the small-block heap's lists
    # and the threshold's neighbours, each freed or deleted after its size
    # is asked.
    s = script()
    blocks = [s.alloc(OP_MALLOC, n) for n in (0, 1, 15, 16, 17, 0x3e8, 0x3ef, 0x3f0, 0x3f1, 0x3f7, 0x3f8, 0x3f9,
                                               0x400, 0x401)]
    blocks += [s.alloc(OP_NEW, 0), s.alloc(OP_CALLOC, 0, 0), s.alloc(OP_CALLOC, 3, 7), s.alloc(OP_CALLOC, 0x3f8, 1),
               s.alloc(OP_CALLOC, 0x3f9, 1), s.alloc(OP_NH_MALLOC, 0, 1)]
    for i in blocks:
        s.op(OP_MSIZE, i)
    s.op(OP_MSIZE, NULL_REF)
    s.free(NULL_REF)
    s.free(NULL_REF, delete=True)
    s.realloc(0x20, NULL_REF)
    s.realloc(0, blocks[3])
    frees(s, blocks[4:], "alternate")
    for size in range(0, 0x410, 8):
        s.op(OP_MSIZE, s.alloc(OP_MALLOC, size))
    out.append(Case(s))

    # Reallocs that grow into the free block after them, shrink, move to
    # the process heap and back.
    s = script()
    a, b, c = (s.alloc(OP_MALLOC, 0x20) for _ in range(3))
    s.free(b)
    a = s.realloc(0x30, a)
    a = s.realloc(0x40, a)
    a = s.realloc(0x10, a)
    a = s.realloc(0x3f8, a)
    a = s.realloc(0x3f9, a)
    a = s.realloc(0x2000, a)
    a = s.realloc(0x100, a)
    a = s.realloc(0x10, a)
    s.free(c)
    for size in (0x18, 0x28, 0x3f0, 0x3f8, 0x1000, 0x3f8, 0x8, 0):
        a = s.realloc(size, a)
    rand_ops(s, 200, places)
    out.append(Case(s))

    # Blocks freed in every order, merging with the free blocks before and
    # after them; with Steam's small-block heap, a few groups' worth, so that
    # groups empty and are decommitted, and committed again.
    for order in ("order", "reverse", "alternate", "random"):
        s = script()
        blocks = fill(s, 80, small=order == "random")
        frees(s, blocks, order)
        blocks = fill(s, 40, small=True)
        frees(s, blocks[20:], "random")
        rand_ops(s, 100, places)
        out.append(Case(s))

    # More than a region's worth (Steam's regions hold some 750 blocks of
    # the threshold's size), freed, so that regions come and go.
    for order in ("random", "reverse"):
        s = script()
        blocks = fill(s, 900, small=False)
        frees(s, blocks, order)
        rand_ops(s, 150, places)
        out.append(Case(s))

    # Allocations that fail, with and without the new handler: sizes it
    # cannot have, a process heap that is full, and failures by the mask.
    for newmode, handler, newh in ((0, False, 0), (1, False, 0), (1, True, 0), (1, True, 3), (0, True, 2)):
        s = script()
        for size in (0xFFFFFFE0, 0xFFFFFFE1, 0xFFFFFFDF, 0xFFFFFFF0, M32, 0x7FFFFFFF):
            s.alloc(OP_MALLOC, size)
            s.alloc(OP_NEW, size)
            s.alloc(OP_NH_MALLOC, size, 1)
            s.alloc(OP_CALLOC, 1, size)
            s.realloc(size)
        s.alloc(OP_CALLOC, 0x10000, 0x10001)
        s.alloc(OP_CALLOC, 0x80000001, 2)
        blocks = [s.alloc(OP_MALLOC, n) for n in (0x10, 0x3f8, 0x400, 0x8000)]
        s.set(W_FAIL, 0x55555555)
        rand_ops(s, 120, places)
        out.append(Case(s, fail=0x0F00F000F0F00000, newmode=newmode, handler=handler, newh=newh,
                        heap_end=HEAP + 0x40000))

    # _heap_init's failures: HeapCreate's, then the small-block heap's
    # headers' (Steam's), and in a state with nothing left to reserve,
    # the regions'.
    for fail in (1, 2, 4):
        s = script()
        rand_ops(s, 20, places)
        out.append(Case(s, fail=fail))
    s = script()
    rand_ops(s, 100, places)
    out.append(Case(s, vspace_end=VSPACE + 0x80000))

    if sbh:
        # The array of region headers made to look full, so that a new region
        # grows it, and failures of a region's bookkeeping, its reservation
        # and its groups' commits, by the mask.
        s = script()
        s.set(places["__sbh_sizeHeaderList"], 0)
        rand_ops(s, 150, places)
        out.append(Case(s))
        s = script()
        s.set(places["__sbh_sizeHeaderList"], 1)
        fill(s, 800, small=False)
        rand_ops(s, 50, places)
        out.append(Case(s))
        # And the array's growth failing: every allocation fails once the
        # first region is full (768 blocks of the threshold's size, 3 a
        # page), so that the second region's is the first to try.
        s = script()
        s.set(places["__sbh_sizeHeaderList"], 1)
        fill(s, 768, small=False)
        s.set(W_FAIL, M32)
        s.set(W_FAIL_HI, M32)
        fill(s, 60, small=False)
        s.set(W_FAIL, 0)
        s.set(W_FAIL_HI, 0)
        fill(s, 60, small=False)
        rand_ops(s, 50, places)
        out.append(Case(s))
        for fail in (1 << 3 | 1 << 4, 1 << 5, 1 << 6 | 1 << 7 | 1 << 8, 0xF0F0F0F0F0F0F000):
            s = script()
            fill(s, 60, small=True)
            rand_ops(s, 150, places)
            out.append(Case(s, fail=fail))
    return out


def random_case(rng: random.Random, release: str, places: dict[str, int]) -> Case:
    """A random script, with random settings of the world."""
    s = Script(rng, release)
    s.init(rng.randrange(2))
    rand_ops(s, rng.randrange(50, 400), places)
    r = rng.random()
    fail = 0 if r < 0.6 else rng.getrandbits(64) & rng.getrandbits(64) & ~3 if r < 0.9 else rng.getrandbits(64) & ~3
    return Case(s, fail=fail, newmode=int(rng.random() < 0.2), handler=rng.random() < 0.5, newh=rng.randrange(4),
                heap_end=HEAP_END if rng.random() < 0.8 else HEAP + rng.randrange(0x1000, 0x100000))


# ------------------------------------------------------- the tests


def heap_tests(game: dict, release: str, places: dict[str, int], prepare, data_places, check_places,
               copies: dict[int, Snippet], relocated, hand_written: dict[str, str], guest, keeps: dict) -> list[Test]:
    """The heap's tests, of the hand-written functions and of the recompiled
    ones, if overrides.toml lists them for this test: `places` are the game
    addresses of the named globals, which the copies use at their relocated
    places. A root that some test stubs has its copy at copies[-entry]
    (gen_overrides.generate)."""
    from .gen_overrides import Guest, import_slots
    by_name = {ov.name: (va, ov) for va, ov in game.items() if ov.test == "heap"}
    if not by_name:
        return []
    missing = [n for n in DRIVEN if n not in by_name]
    if missing:
        raise RuntimeError(f"heap: overrides.toml has test = \"heap\" for {', '.join(sorted(by_name))}, but not "
                           f"for {', '.join(missing)}, which its driver calls")
    who = types.SimpleNamespace(name="heap")
    closure, copied, infos, imports, stub_of = prepare([by_name[n][0] for n in DRIVEN], who)
    if any(infos[f][3] for f in copied):
        raise RuntimeError("heap: the heap uses the x87, which its test does not set up")
    init = {}
    for f in copied:
        init.update(infos[f][4])
    sbh = release == "steam"
    used = ("_newmode", "_pnhHeap", "_locktable") + (SBH_GLOBALS if sbh else ())
    refs = {places[n]: 0xc0 if n == "_locktable" else 4 for n in used}
    data_places(copied, refs)
    check_places("the heap test", refs, relocated)
    at = {n: relocated(a) for n, a in places.items()}
    slots = {relocated(a): stub_of[n] for a, n in imports.items()}
    helpers = [guest("HEAP_note", Guest(len(REGS) + 2, ("ret",))),
               guest("HEAP_hash", Guest(0, hash_function(at, sbh), recorded=False))]
    handler = guest("HEAP_newh", Guest(1, NEW_HANDLER))

    def copy_of(va: int) -> Snippet:
        return copies[-va] if -va in copies else copies[va]

    # The bits of ecx and edx that each driven function keeps.
    kept = {}
    for n in DRIVEN:
        ov = by_name[n][1]
        parts = registers.ALL if ov.frame else registers.parse(ov.keeps_registers)
        kept[n] = (registers.part_bits(parts >> 3 & 7), registers.part_bits(parts >> 6 & 7))
    own = {n: copy_snippet(EXE, by_name[n][0], infos[by_name[n][0]], prefix=f"HP_{n}", callees="O")
           for n in DRIVEN}
    for n, s in own.items():
        hand_written[s.name] = f"civ3_tested_{n}"
    sides = [("hand-written", driver("HEAP_drive_hand_written", {n: s.name for n, s in own.items()}, kept),
              list(own.values())),
             ("recompiled", driver("HEAP_drive_recompiled", {n: copy_of(by_name[n][0]).name for n in DRIVEN}, kept),
              [])]
    # The copies of the closure, and the stubs that they reach of the roots
    # that the other tests stub.
    roots = {by_name[n][0] for n in DRIVEN}
    deps = [copies[k] for f in closure for k in ((-f, f) if f in roots and -f in copies else (f,)) if k in copies]

    rng = random.Random(f"heap:{release}")
    groups = [("edge cases", edge_cases(rng, release, at)),
              ("random", [random_case(rng, release, at) for _ in range(RANDOM_STATES)])]
    tests = []
    for desc, cases in groups:
        for who_, drv, extra in sides:
            ret = f"R_HEAP_{len(tests)}"
            snip = Snippet(["popfd"] + T.save_esp(True) + [f"call {drv.name}", f"{ret}:"] + T.restore_esp(True)
                           + ["ret"])
            snip.deps = [drv] + extra + deps + list(stub_of.values()) + helpers + [handler]

            def make(rng_, st, index, cases=cases):
                setup(rng_, st, cases[index], at, handler.entry)
            gen = StateGen([globals_init(init), import_slots(slots)], df=False, indexed=[make])
            tests.append(Test(snip, "overrides", "heap", f"{who_} {desc}", gen, opts=OPT_FUNC | OPT_NO_DEMAND,
                              nstates=len(cases), ret_label=ret, functions=tuple((EXE, f) for f in copied),
                              state_key=f"overrides:heap:{desc}", dead=(STACKS, STACK_TOP), keeps=keeps, big=True,
                              limits=LIMITS))
    return tests


