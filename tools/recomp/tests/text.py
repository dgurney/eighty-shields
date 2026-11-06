"""The overrides suite's test of the engine's text files, search path and
mapped files (civ3/engine/files.cpp, docs/re/engine.md, "Text files, search
paths and mapped files"): the overrides that overrides.toml marks
`test = "text"`.

The text reader reads its files through the C runtime's streams, and finds
them along the search path; the mapped file maps them. The originals do so
through Windows' file functions, the hand-written ones through the
platform's file API. Random states of the functions' arguments would open
no file, so the test builds a world: the file system of files.py (whose
stubs of CreateFileA, ReadFile, CreateFileMappingA, MapViewOfFile and the
others the originals run on, and the platform's file API in the tester,
tests/platform/file.cpp, the hand-written functions) with the test's files,
their bytes in the BIG region (harness.BIG); the C runtime's handle table
and streams, all free; the search path's folders and the key indexes; text
readers and mapped files; and stubs of its own of FindFirstFileA and
FindClose (import_stub_bodies), which compare whole paths, as the search
path needs, as the platform's attributes do.

Each state is a script of calls that a driver runs: the reader's
constructor, open, read_line and close, the global reader's thunks, the
search path's find and fopen, the mapped file's constructor, destructor,
open, create and close, and writes of dwords
between them. After each call it notes the result (but the mapped file's
close's and destructor's, which no caller reads) and hashes of
the object the call worked on and of the reader's line; a read_all reads
lines until read_line returns null. The states are:
- every text file of the installs (the one tested and the checkout's
  game_gog/, with their scenarios'), each content once, each
  a test of its own: read whole through the global reader, then its keys
  (#KEY lines) looked up out of order with a few lines read after each, the
  first and the last among them, a key it lacks, and its keys again through
  a reader of the stack;
- files made for the edge cases: keys in other case, keys that are prefixes
  of others, a key on the last line without a newline, keys with white space
  around them or after the `#`, duplicate keys, empty and blank lines (whose
  trimming reads the bytes before the line), lines of 0x1fe bytes and longer,
  which fgets splits, Ctrl-Z, lone CRs, NULs and bytes from 0x80 up; names
  with and without a dot, in other case, a prefix of the open file's, none,
  not found, found in each of the search path's folders or with a drive;
  the key indexes' offsets, also wrong ones; a read that fails short of the
  end; keys as long as their buffer holds; and the mapped file opened, not found, its mapping or view
  failing, opened again and closed twice, and made new, over a file, empty,
  past the file system's room and failing to be made.

The comparisons are those of the rest of the suite (gen_overrides): the
hand-written functions and the recompiled ones, each against the originals
under Unicorn from the same states; the memory, which holds the call log,
the file system and the streams, and the frames below the driver.
"""

from __future__ import annotations

import hashlib
import os
import random
import struct
import types
from dataclasses import dataclass, field

from .. import registers
from . import files as F
from . import templates as T
from .gen_funcs import copy_snippet, globals_init
from .harness import BIG, ESP0, M32, OPT_FUNC, OPT_NO_DEMAND, STACK, Snippet, StateGen, Test

EXE = "Civ3Conquests.exe"
NAMES = ("text_reader_construct", "text_reader_close", "text_reader_open", "text_reader_read_line", "text_open",
         "text_read_line", "search_path_find", "search_path_fopen", "mapped_file_open", "mapped_file_close",
         "mapped_file_construct", "mapped_file_destruct", "mapped_file_create", "string_strip_newline",
         "string_trim", "string_trim_end", "string_trim_start", "text_close", "text_read_line_pooled",
         "text_reader_read_line_pooled", "text_index_find", "text_index_lookup")
# The functions the driver calls; the reader calls the string functions, the
# key indexes' lookup and the pooled read.
DRIVEN = NAMES[:13] + ("text_close", "text_read_line_pooled")

# The world, at the start of BIG: whether the mapping and the view fail.
# The objects: a reader of the stack (as the game makes them), two mapped
# files, the readers' line and field buffers (with bytes before each, which
# trimming an empty line reads), the strings the script passes, the script,
# the file system, the C runtime's handle table and stream table, the key
# indexes' tables, and the files' bytes.
READER = BIG + 0x100
MAPPED_A, MAPPED_B = BIG + 0x400, BIG + 0x420
BUFFER_SIZE = 0x200
LOCAL_LINE, LOCAL_FIELD, GLOBAL_LINE, GLOBAL_FIELD = (BIG + 0x1000 + 0x400 * k for k in range(4))
STRINGS, STRINGS_END = BIG + 0x2000, BIG + 0x8000
SCRIPT, SCRIPT_END = BIG + 0x8000, BIG + 0x10000
FS_AT = BIG + 0x10000
PIOINFO = BIG + 0x11000
PIOB = BIG + 0x11800
INDEX_TABLES = BIG + 0x12000  # 0x400 bytes each
# The string pool's buffer (text_buffer's arena), which the pooled reads fill.
POOL, POOL_SIZE = BIG + 0x13000, 0x2000
FILES = BIG + 0x20000
READER_SIZE, MAPPED_SIZE = 0x21c, 0x14
# The room of a record without a file, for one the mapped file makes.
SPARE = 0x1000

INDEX_SIZE, INDEXES = 0x124, 4

# The script: operations of OP_SIZE bytes, (op, object in ecx, three
# arguments, two areas whose bytes the note hashes, as address and size).
(OP_END, OP_SET, OP_CONSTRUCT, OP_OPEN, OP_READ, OP_READ_ALL, OP_CLOSE, OP_GOPEN, OP_GREAD, OP_GREAD_ALL, OP_FIND,
 OP_FOPEN, OP_MOPEN, OP_MCLOSE, OP_MCONSTRUCT, OP_MDESTRUCT, OP_MCREATE, OP_GCLOSE, OP_GPOOL) = range(19)
OP_SIZE = 36
SCRIPT_MAX = (SCRIPT_END - SCRIPT) // OP_SIZE

FNV_PRIME = 0x01000193
# Unicorn's (translation blocks) and the lifted code's (seconds) limits: the
# largest files are read whole and searched many times.
LIMITS = (0x80000000, 120)
# How many bytes the searches of a file of the installs go through, at most,
# in all: its keys are looked up while that allows.
SEARCH_BUDGET = 6 << 20


# ------------------------------------------------------- the world's stubs


def import_stub_bodies(last_error: int) -> dict[str, tuple[tuple[str, ...], int]]:
    """The test's stubs of the Win32 functions that files.py's do otherwise,
    as (body, stack arguments) by name; `last_error` is the stubs' last
    error. The original's search path asks FindFirstFileA whether a file is
    there, which the platform's attributes tell the hand-written one (the
    file whose name is the whole path): a search that is at its end at once,
    without a handle record or the find data, and a FindClose of nothing."""
    err = lambda code: f"mov dword ptr [{last_error:#x}], {code}"
    return {"FindFirstFileA": (("push ebx", "push esi", "mov esi, dword ptr [esp+12]", *F.find_file(), "test eax, eax",
                                "mov eax, 0x5a5a", "jnz 28f", err(F.ERROR_FILE_NOT_FOUND), "or eax, -1",
                                "28:", "pop esi", "pop ebx", "ret 8"), 2),
            "FindClose": (("mov eax, 1", "ret 4"), 1)}


# ------------------------------------------------------- the driver


def hash_bytes(address: str, count: str) -> list[str]:
    """Code that leaves in eax an FNV-1a hash of `count` bytes (a register
    other than eax, ecx and esi, which it clears) at `address`, by dwords
    and then bytes. It uses ecx and esi."""
    return [f"mov esi, {address}", f"mov ecx, {count}", "shr ecx, 2", "mov eax, 0x811C9DC5", "jz 2f",
            "1:", "xor eax, dword ptr [esi]", f"imul eax, eax, {FNV_PRIME:#x}", "add esi, 4", "dec ecx", "jnz 1b",
            "2:", f"and {count}, 3", "jz 4f", "3:", "xor al, byte ptr [esi]", f"imul eax, eax, {FNV_PRIME:#x}",
            "inc esi", f"dec {count}", "jnz 3b", "4:"]


# The operations that call a function: the function, its stack arguments
# from the operation's, whether it is cdecl (the driver pops them), and
# whether the call goes on while it returns non-zero, at most the first
# argument's number of times.
CALLS = {OP_CONSTRUCT: ("text_reader_construct", 0, False, False),
         OP_OPEN: ("text_reader_open", 2, False, False),
         OP_READ: ("text_reader_read_line", 0, False, False),
         OP_READ_ALL: ("text_reader_read_line", 0, False, True),
         OP_CLOSE: ("text_reader_close", 0, False, False),
         OP_GOPEN: ("text_open", 2, True, False),
         OP_GREAD: ("text_read_line", 0, True, False),
         OP_GREAD_ALL: ("text_read_line", 0, True, True),
         OP_FIND: ("search_path_find", 1, True, False),
         OP_FOPEN: ("search_path_fopen", 2, True, False),
         OP_MOPEN: ("mapped_file_open", 2, False, False),
         OP_MCLOSE: ("mapped_file_close", 0, False, False),
         OP_MCONSTRUCT: ("mapped_file_construct", 0, False, False),
         OP_MDESTRUCT: ("mapped_file_destruct", 0, False, False),
         OP_MCREATE: ("mapped_file_create", 3, False, False),
         OP_GCLOSE: ("text_close", 0, True, False),
         OP_GPOOL: ("text_read_line_pooled", 0, True, False)}


READS = (OP_READ, OP_READ_ALL, OP_GREAD, OP_GREAD_ALL, OP_GPOOL)

# The operations whose result no caller reads (civ3_registers.json), which
# the driver does not note: the mapped file's close and destructor, whose
# originals leave 1 or 0, or without a file -1.
UNREAD = (OP_MCLOSE, OP_MDESTRUCT)


def driver(name: str, targets: dict[str, str], kept: dict[str, tuple[int, int]]) -> Snippet:
    """The driver at label `name`: it runs the script at SCRIPT, calling
    targets[fn] for the operations, and notes each call (TEXT_note) with its
    index, its result, the hashes of the operation's two areas (TEXT_hash)
    and of the ecx and edx it returned with the bits kept[fn], what the
    function keeps of them. It returns the number of operations."""
    lines = [f"{name}:", "push ebx", "push esi", "push edi", "push ebp", f"mov esi, {SCRIPT:#x}", "xor ebp, ebp",
             "10:", "mov eax, dword ptr [esi]", f"cmp eax, {OP_END}", "je 19f", f"cmp eax, {OP_SET}", "jne 11f",
             "mov ecx, dword ptr [esi+4]", "mov edx, dword ptr [esi+8]", "mov dword ptr [ecx], edx", "jmp 18f", "11:"]
    for op, (fn, nargs, cdecl, _) in CALLS.items():
        if fn not in targets:
            continue
        # A read of a reader without a file (one whose open failed) would
        # read through a null stream: it is skipped, as if it read nothing.
        skip = ["mov ecx, dword ptr [esi+4]", "xor eax, eax", "cmp dword ptr [ecx+0x210], eax", "je 17f"] \
            if op in READS else []
        lines += [f"cmp eax, {op}", f"jne {100 + op}f"] + skip + \
                 [f"push dword ptr [esi+{8 + 4 * k}]" for k in reversed(range(nargs))] + \
                 ["mov ecx, dword ptr [esi+4]", f"call {targets[fn]}"] + \
                 [f"and {r}, {m:#x}" for r, m in zip(("ecx", "edx"), kept[fn]) if m != M32] + \
                 ([f"add esp, {4 * nargs}"] if cdecl and nargs else []) + \
                 (["xor eax, eax"] if op in UNREAD else []) + ["jmp 17f", f"{100 + op}:"]
    repeats = [op for op, (_, _, _, again) in CALLS.items() if again]
    lines += ["jmp 18f",
              "17:", "mov ebx, eax", "push edx", "push ecx", "push dword ptr [esi+32]", "push dword ptr [esi+28]",
              "call TEXT_hash", "add esp, 8", "mov edi, eax", "push dword ptr [esi+24]", "push dword ptr [esi+20]",
              "call TEXT_hash", "add esp, 8", "push edi", "push eax", "push ebx", "push ebp", "call TEXT_note",
              "add esp, 24",
              "mov eax, dword ptr [esi]"]
    for op in repeats:
        lines += [f"cmp eax, {op}", "je 16f"]
    lines += ["jmp 18f",
              "16:", "test ebx, ebx", "jz 18f", "dec dword ptr [esi+8]", "jz 18f", "inc ebp", "jmp 10b",
              "18:", f"add esi, {OP_SIZE}", "inc ebp", "jmp 10b",
              "19:", "mov eax, ebp", "pop ebp", "pop edi", "pop esi", "pop ebx", "ret"]
    return Snippet(lines, name=name)


def driver_guests():
    """The driver's helpers: TEXT_note records its arguments in the call log,
    and TEXT_hash(address, bytes) is an FNV-1a hash of the bytes."""
    from .gen_overrides import Guest
    return {"TEXT_note": Guest(6, ("ret",)),
            "TEXT_hash": Guest(2, ("push esi", "push ebx", "mov ebx, dword ptr [esp+16]")
                               + tuple(hash_bytes("dword ptr [esp+12]", "ebx")) + ("pop ebx", "pop esi", "ret"),
                               recorded=False)}


# ------------------------------------------------------- the states


class Strings:
    """The strings a state's script passes, placed one after another."""

    def __init__(self):
        self.data = bytearray()

    def __call__(self, s: bytes) -> int:
        at = STRINGS + len(self.data)
        self.data += s + b"\0"
        if STRINGS + len(self.data) > STRINGS_END:
            raise ValueError("text: the script's strings do not fit")
        return at


class Script:
    def __init__(self, global_reader: int):
        self.ops = bytearray()
        self.strings = Strings()
        self.reader = global_reader

    def op(self, code: int, obj: int = 0, args=(), watch=(0, 0), line=(0, 0)):
        vals = [code, obj] + list(args) + [0] * (3 - len(args)) + list(watch) + list(line)
        self.ops += b"".join((v & M32).to_bytes(4, "little") for v in vals)
        return self

    def s(self, text: bytes | int | None) -> int:
        """A string's address: the string placed, or an address as it is."""
        if text is None:
            return 0
        return text if isinstance(text, int) else self.strings(text)

    def watch(self, reader: int) -> dict:
        line = GLOBAL_LINE if reader == self.reader else LOCAL_LINE
        return {"watch": (reader, READER_SIZE), "line": (line, BUFFER_SIZE)}

    def set(self, addr: int, value: int):
        return self.op(OP_SET, addr, [value])

    def construct(self, reader: int):
        """The constructor, then the buffers that init would allocate."""
        line, fld = (GLOBAL_LINE, GLOBAL_FIELD) if reader == self.reader else (LOCAL_LINE, LOCAL_FIELD)
        self.op(OP_CONSTRUCT, reader, **self.watch(reader))
        return self.set(reader + 0x214, line).set(reader + 0x218, fld)

    def open(self, reader: int, name, key):
        return self.op(OP_OPEN, reader, [self.s(name), self.s(key)], **self.watch(reader))

    def read(self, reader: int, n: int = 1):
        for _ in range(n):
            self.op(OP_READ, reader, **self.watch(reader))
        return self

    def read_all(self, reader: int, most: int):
        return self.op(OP_READ_ALL, reader, [most], **self.watch(reader))

    def close(self, reader: int):
        return self.op(OP_CLOSE, reader, **self.watch(reader))

    def gopen(self, name, key):
        return self.op(OP_GOPEN, self.reader, [self.s(name), self.s(key)], **self.watch(self.reader))

    def gread(self, n: int = 1):
        for _ in range(n):
            self.op(OP_GREAD, self.reader, **self.watch(self.reader))
        return self

    def gread_all(self, most: int):
        return self.op(OP_GREAD_ALL, self.reader, [most], **self.watch(self.reader))

    def gclose(self):
        return self.op(OP_GCLOSE, self.reader, **self.watch(self.reader))

    def gpool(self, n: int = 1):
        """Lines copied into the string pool, as the label file's load reads
        them: only where the file has them, as it knows its count (a read at
        the end would copy from a null line)."""
        for _ in range(n):
            self.op(OP_GPOOL, self.reader, watch=(self.reader, READER_SIZE), line=(POOL, POOL_SIZE))
        return self

    def find(self, name, buffer: int):
        return self.op(OP_FIND, 0, [self.s(name)], watch=(buffer, 0x100))

    def fopen(self, name, buffer: int):
        return self.op(OP_FOPEN, 0, [self.s(name), self.s(b"rt")], watch=(buffer, 0x100))

    @staticmethod
    def mapped(obj: int) -> dict:
        return {"watch": (obj, MAPPED_SIZE)}

    def mopen(self, mapped: int, path, sequential: int):
        return self.op(OP_MOPEN, mapped, [self.s(path), sequential], **self.mapped(mapped))

    def mclose(self, mapped: int):
        return self.op(OP_MCLOSE, mapped, **self.mapped(mapped))

    def mconstruct(self, mapped: int):
        return self.op(OP_MCONSTRUCT, mapped, **self.mapped(mapped))

    def mdestruct(self, mapped: int):
        return self.op(OP_MDESTRUCT, mapped, **self.mapped(mapped))

    def mcreate(self, mapped: int, path, size: int, sequential: int):
        return self.op(OP_MCREATE, mapped, [self.s(path), size, sequential], **self.mapped(mapped))

    def bytes(self) -> bytes:
        if len(self.ops) // OP_SIZE >= SCRIPT_MAX:
            raise ValueError(f"text: a script of {len(self.ops) // OP_SIZE} operations is too long")
        return bytes(self.ops) + bytes(OP_SIZE)


@dataclass
class File:
    """A file of the file system: its name there (at most 15 bytes), and its
    bytes, or the path of a file the driver reads, and its size."""
    name: bytes
    data: bytes | str
    size: int


@dataclass
class Case:
    """A state: its files, the search path's folders (search, base, last),
    the key indexes (a file's name, as the index has it, and its keys'
    offsets and keys), the script, the bytes before the line buffers, and
    whether reads fail (after how many, with which error), the mapping or
    the view fails, and allocations fail."""
    files: list[File]
    script: Script
    folders: tuple[bytes, bytes, bytes] = (b"", b"", b"")
    indexes: list[tuple[bytes, list[tuple[int, bytes]]]] = field(default_factory=list)
    before: bytes = b"x"
    read_fails: tuple[int, int] = (0, 0)
    map_fails: bool = False
    view_fails: bool = False
    allocations: int = M32


def setup(rng: random.Random, st, case: Case, places: dict[str, int], pctype: tuple[int, int, bytes]):
    """Writes `case`'s world into the state `st` after make_args' (the
    thread, the heap, the call log); `places` are the relocated places of
    the named globals, `pctype` the ctype table's (the global's value, where
    the table's bytes go and the bytes)."""
    from . import gen_overrides as G

    def w32(a: int, *vals: int):
        st.write(a, b"".join((v & M32).to_bytes(4, "little") for v in vals))

    # The files, and the file system over them; no handle open, reads
    # failing as the case says.
    fs = bytearray(F.FS_SIZE)
    at = FILES
    for i, f in enumerate(case.files):
        if isinstance(f.data, str):
            st.write_file(at, f.data)
        else:
            st.write(at, f.data)
        rec = bytearray(F.FILE_SIZE)
        rec[F.F_NAME:F.F_NAME + len(f.name) + 1] = f.name + b"\0"
        for off, v in ((F.F_ATTR, F.ATTR_ARCHIVE), (F.F_SIZE, f.size), (F.F_DATA, at), (F.F_CAP, f.size),
                       (F.F_TYPE, F.TYPE_DISK)):
            rec[off:off + 4] = v.to_bytes(4, "little")
        fs[i * F.FILE_SIZE:(i + 1) * F.FILE_SIZE] = rec
        at += f.size + 0x1000 & ~0xFFF
    # The other records hold no file, but room for one that is made.
    for i in range(len(case.files), F.NFILES):
        fs[i * F.FILE_SIZE + F.F_DATA:i * F.FILE_SIZE + F.F_CAP + 4] = struct.pack("<II", at, SPARE)
        at += SPARE
    fs[F.FS_FAIL:F.FS_FAIL + 8] = struct.pack("<II", *case.read_fails)
    fs[F.FS_MAP_FAIL:F.FS_MAP_FAIL + 8] = struct.pack("<II", case.map_fails, case.view_fails)
    st.write(FS_AT, bytes(fs))
    w32(F.FS_PTR, FS_AT)
    # The C runtime's handle table, a block of free entries, and its
    # streams, _iob's, all free.
    entry = bytearray(F.IOINFO_SIZE)
    entry[0:4] = M32.to_bytes(4, "little")
    entry[F.IOINFO_PIPECH] = 10
    st.write(PIOINFO, bytes(entry) * F.IOINFO_BLOCK)
    w32(places["__pioinfo"], PIOINFO, *[0] * (F.PIOINFO_ENTRIES - 1))
    w32(places["_nhandle"], F.IOINFO_BLOCK)
    st.write(places["_iob"], bytes(F.IOB_ENTRIES * F.FILE_STRUCT))
    w32(PIOB, *[places["_iob"] + i * F.FILE_STRUCT for i in range(F.IOB_ENTRIES)])
    w32(places["__piob"], PIOB)
    w32(places["_nstream"], F.IOB_ENTRIES)
    # The ctype table.
    value, table_at, table = pctype
    w32(places["_pctype"], value)
    st.write(table_at, table)
    # The search path.
    # The script watches the whole result buffer, including bytes past its
    # string; in the game it starts as a zero-initialized global.
    st.write(places["search_path_buffer"], bytes(0x100))
    for g, folder in zip(("search_path_folder", "search_path_base", "search_path_last"), case.folders):
        st.write(places[g], folder + b"\0")
    # The key indexes: a file's name, the number of keys and the arena whose
    # buffer holds them, [offset][key NUL] after each other.
    for k in range(INDEXES):
        idx = places["text_indexes"] + k * INDEX_SIZE
        if k < len(case.indexes):
            name, keys = case.indexes[k]
            table = INDEX_TABLES + 0x400 * k
            blob = b"".join(struct.pack("<I", off & M32) + key + b"\0" for off, key in keys)
            st.write(table, blob)
            st.write(idx + 4, name + b"\0")
            w32(idx + 0x108, len(keys))
            w32(idx + 0x114, table)
        else:
            w32(idx + 0x108, 0)
    # The objects: a reader (at READER, the driver's fill) and mapped files
    # in random states, the global reader as its static constructor leaves
    # it, and what is before the buffers, whose bytes are the fill's.
    w32(MAPPED_A, rng.getrandbits(32), 0, M32, 0, rng.getrandbits(32))
    w32(MAPPED_B, rng.getrandbits(32), 0, M32, 0, rng.getrandbits(32))
    # The string pool as the label file's load leaves it: an arena of its
    # size (0xc320, of which the lines written take the first POOL_SIZE
    # bytes), holding "-Nil-" (string_pool_reset).
    w32(places["text_buffer"], places["string_pool_vtable"], 0, POOL, POOL + 6, 0xc320, 0xc320 - 6, 1)
    st.write(POOL, b"-Nil-\0" + bytes(POOL_SIZE - 6))
    reader = places["text_reader"]
    st.write(reader, bytes(READER_SIZE))
    w32(reader, rng.getrandbits(32))
    w32(reader + 0x214, GLOBAL_LINE, GLOBAL_FIELD)
    # The local reader's bytes and the four buffers, which the note hashes
    # whole, are the state's own random bytes, where the code leaves them,
    # so that the hashes are the state's, not the driver's fill.
    st.write(READER, rng.randbytes(READER_SIZE))
    for buf in (LOCAL_LINE, LOCAL_FIELD, GLOBAL_LINE, GLOBAL_FIELD):
        st.write(buf, rng.randbytes(BUFFER_SIZE))
        st.write(buf - 0x20, (b"\0" * 0x20 + case.before)[-0x20:])
    st.write(STRINGS, bytes(case.script.strings.data))
    st.write(SCRIPT, case.script.bytes())
    # Allocations work (but where the case says), and so does the thread's
    # data block.
    w32(G.ALLOC_LEFT, case.allocations)
    w32(G.TLS_FAILS, 0)


# ------------------------------------------------------- the files


def text_lines(data: bytes) -> list[bytes]:
    """The lines the reader reads of a file's bytes: the C runtime's text mode
    ends the file at a Ctrl-Z and turns CR LF into LF; fgets reads up to 0x1fe
    bytes; the reader cuts the last LF and trims white space."""
    data = data.split(b"\x1a")[0].replace(b"\r\n", b"\n")
    out = []
    pos = 0
    while pos < len(data):
        end = data.find(b"\n", pos, pos + 0x1fe)
        line = data[pos:end + 1 if end >= 0 else pos + 0x1fe]
        pos += len(line)
        out.append(line.split(b"\0")[0].rstrip(b"\n").strip(b" \t\n\v\f\r"))
    return out


def keys_of(data: bytes) -> list[bytes]:
    """The keys of a file: its lines that are `#` and a key, whose key the
    reader's buffer holds."""
    return [ln[1:] for ln in text_lines(data) if ln.startswith(b"#") and 0 < len(ln) - 1 < 0x40]


def corpus_files(roots: list[str]) -> list[tuple[str, int]]:
    """The text files under `roots` (files or directories), each content
    once, smallest first: (path, size)."""
    found: dict[str, tuple[int, str]] = {}
    for root in roots:
        paths = [root] if os.path.isfile(root) else \
            [os.path.join(d, f) for d, _, fs in os.walk(root, followlinks=True) for f in fs]
        for p in sorted(paths):
            if not p.lower().endswith(".txt"):
                continue
            with open(p, "rb") as f:
                data = f.read()
            found.setdefault(hashlib.sha1(data).hexdigest(), (len(data), p))
    return [(p, n) for n, p in sorted(found.values())]


def corpus_case(path: str, size: int, link: str, global_reader: int) -> Case:
    """A text file of the installs, read whole, then searched for its keys out
    of order, a few lines read after each, as its hash picks."""
    with open(path, "rb") as f:
        data = f.read()
    rng = random.Random(hashlib.sha1(data).digest())
    lines = text_lines(data)
    keys = list(dict.fromkeys(keys_of(data)))
    s = Script(global_reader)
    name = b"t\\x"
    s.construct(global_reader).gopen(name, None).gread_all(len(lines) + 2)
    budget = max(4, min(len(keys), SEARCH_BUDGET // max(size, 1)))
    picked = rng.sample(keys, min(budget, len(keys)))
    if keys:
        picked = [keys[-1], keys[0]] + picked
    for k in picked:
        s.gopen(name if rng.random() < 0.3 else None, k).gread(rng.randrange(0, 4))
    s.gopen(None, b"NO SUCH KEY").gread()
    # A reader of the stack, opened on a key at once.
    s.construct(READER)
    for k in picked[:3] + [b"NO SUCH KEY"]:
        s.open(READER, name + b".txt", k).read(READER, 2)
    s.close(READER).close(global_reader)
    return Case([File(b"t\\x.txt", link, size)], s)


def edge_file(rng: random.Random) -> bytes:
    """A file of keys and lines for the edge cases: keys in other case, keys
    that are prefixes of others, duplicate keys, keys with white space around
    them, comments, blank lines, long lines, NULs and bytes from 0x80 up."""
    out = [b"; a comment\r\n", b"#CITY\r\n", b"line one\r\n", b"  \t  spaced\t \r\n", b"#city_name\r\n",
           b"Rome\r\n", b"#CITY_NAME\r\n", b"Athens\r\n", b"\r\n", b"   \r\n", b"\t\r\n",
           b"  #INDENTED  \t\r\n", b"value\r\n", b"# SPACED\r\n", b"after\r\n", b"#KEY ; comment\r\n",
           b"#Mixed_Case\r\n", b"\xe9t\xe9\xa0\x85\r\n", b"with\0nul\r\n", b"lone\rcr\r\n", b"cr cr\r\r\n",
           b"#DUP\r\n", b"first\r\n", b"#DUP\r\n", b"second\r\n",
           b"x" * 0x1fd + b"\r\n", b"y" * 0x1fe + b"\r\n", b"z" * 0x1ff + b"\r\n", b"w" * 0x3fd + b"#SPLIT\r\n",
           b"q" * 0x1fe + b"#AFTER_SPLIT\r\n", b"after split\r\n", b"#LF_ONLY\n", b"lf\n",
           b"#" + rng.randbytes(8).hex().encode() + b"\r\n", b"random\r\n"]
    return b"".join(out)


def edge_cases(rng: random.Random, at: dict[str, int]) -> list[tuple[str, Case]]:
    """The edge cases, by name; `at` are the relocated places of the named
    globals."""
    global_reader, buffer = at["text_reader"], at["search_path_buffer"]
    cases = []
    base = edge_file(rng)
    keys = [b"CITY", b"city", b"CITY_NAME", b"City_Name", b"INDENTED", b"SPACED", b" SPACED", b"KEY",
            b"KEY ; comment", b"mixed_case", b"DUP", b"SPLIT", b"AFTER_SPLIT", b"LF_ONLY", b"CIT", b"NONE", b""]

    def add(name: str, case: Case):
        cases.append((name, case))

    def reader_script() -> Script:
        return Script(global_reader)

    # Every key, in order, out of order and backwards, through both readers,
    # a few lines after each; then read on to the end, and past it.
    for order in ("forwards", "shuffled", "backwards"):
        ks = list(keys)
        if order == "shuffled":
            rng.shuffle(ks)
        elif order == "backwards":
            ks.reverse()
        s = reader_script().construct(global_reader).construct(READER)
        for k in ks:
            s.gopen(b"t\\a", k).gread(3)
            s.open(READER, b"t\\a.txt", k).read(READER, 2)
        s.gread_all(200).gread(2).read_all(READER, 200).read(READER, 2)
        add(f"keys {order}", Case([File(b"t\\a.txt", base, len(base))], s, before=b"q \t \t"))
    # A search on a file just opened goes from its start to its end; one on
    # a file open already starts where the reader is and goes round, also
    # when the name is given again, and after a missing key's search, which
    # leaves the reader at the end.
    s = reader_script().construct(READER).open(READER, b"t\\a", b"DUP").open(READER, b"t\\a", b"CITY")
    s.close(READER).open(READER, b"t\\a", b"LF_ONLY").open(READER, b"t\\b", b"CITY")
    s.open(READER, b"t\\a", b"CITY").open(READER, None, b"NONE").open(READER, None, b"CITY").read(READER, 2)
    add("search from where the reader is", Case([File(b"t\\a.txt", base, len(base)),
                                                File(b"t\\b.txt", base, len(base))], s))
    # A key on the last line, without a newline, with white space after it,
    # or with a CR only; an empty file, and one of only a key.
    for tail in (b"#LAST", b"#LAST  ", b"#LAST\r", b"#LAST\t\r\n", b"#LAST\x1a#HIDDEN\r\n"):
        data = b"#FIRST\r\nline\r\n" + tail
        s = reader_script().construct(READER)
        for k in (b"LAST", b"FIRST", b"LAST", b"HIDDEN", b"FIRST"):
            s.open(READER, b"t\\a", k).read(READER, 2)
        s.read_all(READER, 10)
        add(f"last line {tail!r}", Case([File(b"t\\a.txt", data, len(data))], s))
    for data in (b"", b"#ONLY", b"\r\n", b" ", b"\x1a"):
        s = reader_script().construct(READER).open(READER, b"t\\a", b"ONLY").read(READER, 2)
        s.open(READER, b"t\\a", None).read_all(READER, 4)
        add(f"file {data!r}", Case([File(b"t\\a.txt", data, len(data))], s, before=b"\t\t \x0b\x0c\r\n "))
    # Blank lines whose trimming runs back past the line's start, into the
    # bytes before the buffer: spaces, then a stop, or spaces all the way.
    blank = b"#K\r\n\r\n \r\n\t\t\r\nend\r\n"
    for before in (b"x", b" ", b"a \t", b" " * 0x20, b"\x85 \x0b"):
        s = reader_script().construct(READER).open(READER, b"t\\a", b"K").read_all(READER, 8)
        add(f"blank lines after {before!r}", Case([File(b"t\\a.txt", blank, len(blank))], s, before=before))
    # Names: with a dot or not, in other case, a prefix of the open file's
    # (taken for it), none, not found; through the thunks and the reader.
    names = [b"t\\a", b"t\\a.txt", b"T\\A", b"t\\", b"t", b"t\\b", b"t\\a.TXT", b"t\\c", None, b"t\\a.x", b"t\\ab"]
    files_ = [File(b"t\\a.txt", base, len(base)), File(b"t\\b.txt", b"#CITY\r\nb's\r\n", 12),
              File(b"t\\a.x", b"#CITY\r\nx's\r\n", 12), File(b"T\\A.txt", b"#CITY\r\nT's\r\n", 12),
              File(b"t\\ab.txt", b"#CITY\r\nab's\r\n", 13)]
    for order in range(3):
        ns = list(names)
        rng.shuffle(ns)
        s = reader_script().construct(global_reader).construct(READER)
        for n in ns:
            s.gopen(n, b"CITY").gread(1).open(READER, n, b"CITY").read(READER, 1)
            s.gopen(n, None).open(READER, n, None)
        add(f"names {order}", Case(files_, s))
    # The label file's load: lines copied into the string pool as far as
    # the file has them, the global reader closed, closed again and opened.
    labels = b"#LABELS\r\nfirst\r\n  second  \r\n\r\nfourth\r\nlast"
    s = reader_script().construct(global_reader).gopen(b"t\\a", b"LABELS").gpool(5).gclose().gclose()
    s.gopen(b"t\\a", b"LABELS").gpool(2).gread(1).gpool(1).gclose()
    add("pooled lines", Case([File(b"t\\a.txt", labels, len(labels))], s))
    # The global reader without its constructor (as the game's static
    # constructor leaves it), and a name that is the search path's buffer.
    s = reader_script().gopen(None, b"CITY").gopen(b"t\\a", b"CITY").gread(2)
    s.find(b"t\\b.txt", buffer).gopen(buffer, b"CITY").gread(1)
    add("global reader", Case(files_, s))
    # The search path: found in each folder, in none, with a drive, the
    # buffer itself; and fopen along it.
    folder_sets = [(b"", b"", b""), (b"s\\", b"", b""), (b"s\\", b"b\\", b"l\\"), (b"", b"b\\", b"l\\"),
                   (b"", b"", b"l\\"), (b"q\\", b"r\\", b"")]
    search_files = [File(b"s\\t\\a.txt", b"#K\r\nsearch\r\n", 13), File(b"b\\t\\b.txt", b"#K\r\nbase\r\n", 11),
                    File(b"l\\t\\c.txt", b"#K\r\nlast\r\n", 11), File(b"t\\d.txt", b"#K\r\nhere\r\n", 11),
                    File(b"C:\\d.txt", b"#K\r\ndrive\r\n", 12), File(b"s\\t\\d.txt", b"#K\r\nfirst\r\n", 12),
                    File(b"l\\t\\d.txt", b"#K\r\nlast d\r\n", 13)]
    # A search folder that the name runs past the search buffer from.
    folder_sets.append((b"f" * 0xfa + b"\\", b"b\\", b"l\\"))
    for k, folders in enumerate(folder_sets):
        s = reader_script().construct(READER)
        for n in (b"t\\a.txt", b"t\\b.txt", b"t\\c.txt", b"t\\d.txt", b"C:\\d.txt", b"C:\\e.txt", b"t\\e.txt", b"",
                  b"x:"):
            s.find(n, buffer).fopen(n, buffer)
            s.open(READER, n, b"K").read(READER, 1)
        add(f"search path {k}", Case(search_files, s, folders=folders))
    # The key indexes: a file's keys at their offsets, which open seeks to;
    # an offset in the middle of a line, past the key, past the end, and
    # negative; indexes of other files; a key given with its `#`.
    offset = base.index(b"#CITY_NAME")
    idx = [(b"t\\a.txt", [(offset, b"CITY_NAME"), (offset + 3, b"MID"), (len(base) + 40, b"PAST"),
                          (base.index(b"#DUP", base.index(b"#DUP") + 1), b"DUP"), (-5, b"NEG"),
                          (offset, b"#HASH")]),
           (b"t\\b.txt", [(0, b"CITY")]), (b"T\\A.TXT", [(5, b"CITY")])]
    s = reader_script().construct(READER)
    for k in (b"CITY_NAME", b"MID", b"PAST", b"DUP", b"NEG", b"#HASH", b"HASH", b"CITY", b"NONE"):
        s.open(READER, b"t\\a", k).read(READER, 2)
    s.open(READER, b"t\\b", b"CITY").read(READER, 1).open(READER, b"T\\A", b"CITY")
    add("key indexes", Case(files_, s, indexes=idx))
    # Reads that fail short of the end, in open's search and in read_line;
    # and the streams without a buffer, which read a byte at a time.
    # The errors are the platform's (files.FAIL_ERRORS).
    for after, error in ((1, F.ERROR_ACCESS_DENIED), (2, 1), (3, F.ERROR_DISK_FULL)):
        s = reader_script().construct(READER).open(READER, b"t\\a", b"AFTER_SPLIT").read(READER, 2)
        s.open(READER, b"t\\a", b"CITY").read_all(READER, 60).read(READER, 2).open(READER, b"t\\a", b"CITY")
        add(f"read {after} fails with {error}", Case([File(b"t\\a.txt", base, len(base))], s,
                                                     read_fails=(after, error)))
    small = b"#A\r\none\r\n#B\r\ntwo\r\n"
    s = reader_script().construct(READER).open(READER, b"t\\a", b"B").read(READER, 2).open(READER, None, b"A")
    s.read_all(READER, 5)
    add("unbuffered", Case([File(b"t\\a.txt", small, len(small))], s, allocations=0))
    # Keys as long as their buffer holds: a longer one would run into
    # open's return address.
    longest = 0x4e
    longs = [b"L" * n for n in range(0x3e, longest + 1, 4)] + [b"M" * longest]
    data = b"".join(b"#" + k + b"\r\nline\r\n" for k in longs)
    s = reader_script().construct(READER)
    for k in longs + [b"N" * longest, longs[0]]:
        s.open(READER, b"t\\a", k).read(READER, 1)
    add("long keys", Case([File(b"t\\a.txt", data, len(data))], s))
    # The mapped file: opened (sequential or not), along the search path,
    # not found, its mapping or view failing, opened again, closed twice.
    for k, (map_fails, view_fails) in enumerate(((False, False), (True, False), (False, True))):
        s = reader_script()
        for path, seq in ((b"t\\b.txt", 1), (b"t\\a.x", 0), (b"t\\none", 1), (b"t\\d.txt", 0), (b"C:\\d.txt", 7),
                          (b"t\\c.txt", 1)):
            s.mopen(MAPPED_A, path, seq).mopen(MAPPED_B, path, seq ^ 1).mclose(MAPPED_B)
        s.mclose(MAPPED_A).mclose(MAPPED_A).mclose(MAPPED_B)
        add(f"mapped files {k}", Case(files_ + search_files[2:5], s, folders=(b"", b"", b"l\\"),
                                      map_fails=map_fails, view_fails=view_fails))
        # Made: new, over a file, empty (which has no view), longer than the
        # file's room, failing to be made; and its methods.
        s = reader_script().mconstruct(MAPPED_A).mconstruct(MAPPED_B)
        for path, size in ((b"new.sav", 0x40), (b"t\\b.txt", 8), (b"e.sav", 0), (b"f.sav", 0x3000),
                           (b"", 0x10)):
            s.mcreate(MAPPED_A, path, size, k & 1)
            s.mopen(MAPPED_B, path, 1).mclose(MAPPED_A).mclose(MAPPED_B)
        s.mcreate(MAPPED_B, b"g.sav", 0x20, 0).mdestruct(MAPPED_B).mdestruct(MAPPED_A)
        add(f"mapped files made {k}", Case(files_, s, map_fails=map_fails, view_fails=view_fails))
    return cases


# ------------------------------------------------------- the tests


def text_tests(game: dict, img, prepare, copies: dict[int, Snippet],
               relocated, places: dict[str, int], hand_written: dict[str, str], guest, corpus: list[str],
               data_dir: str, keeps: dict) -> list[Test]:
    """The text test's tests, of the hand-written functions and of the
    recompiled ones: `places` are the game addresses of the named globals,
    which the copies use at their relocated places; `corpus` the files and
    directories to look for text files in; `data_dir` where the links to
    them go (the driver cannot read paths with white space)."""
    from .gen_overrides import make_args
    by_name = {ov.name: (va, ov) for va, ov in game.items() if ov.test == "text"}
    if not by_name:
        return []
    names = set(NAMES)
    if set(by_name) != names:
        raise RuntimeError(f"text: overrides.toml has test = \"text\" for {', '.join(sorted(by_name))}, not "
                           f"{', '.join(sorted(names))}")
    who = types.SimpleNamespace(name="text")
    driven = [n for n in DRIVEN if n in by_name]
    closure, copied, infos, imports, stub_of = prepare([by_name[n][0] for n in driven], who)
    roots = {by_name[n][0] for n in driven}
    from .gen_overrides import closure_copies
    deps = closure_copies(copies, closure, roots)
    if any(infos[f][3] for f in copied):
        raise RuntimeError("text: the reader uses the x87, which its test does not set up")
    init = {}
    for f in copied:
        init.update(infos[f][4])
    # The strings open passes, whose addresses the copies take as
    # immediates, with their bytes.
    for n in ("str_txt", "str_rt", "str_hash", "str_seeking_to"):
        size = len(img.read(places[n], 0x40).split(b"\0")[0]) + 1
        init[relocated(places[n])] = img.read(places[n], size)
    # The ctype table, which _pctype points into, at its relocated place.
    ctype = int.from_bytes(img.read(places["_pctype"], 4), "little")
    pctype = (relocated(ctype), relocated(ctype - 2), img.read(ctype - 2, 0x202))
    at = {n: relocated(a) for n, a in places.items()}
    from .gen_overrides import import_slots, root_copy
    slots = {relocated(a): stub_of[n] for a, n in imports.items()}
    helpers = [guest(n, g) for n, g in driver_guests().items()]

    # The bits of ecx and edx that each driven function keeps.
    kept = {}
    for n in driven:
        ov = by_name[n][1]
        parts = registers.ALL if ov.frame else registers.parse(ov.keeps_registers)
        kept[n] = (registers.part_bits(parts >> 3 & 7), registers.part_bits(parts >> 6 & 7))
    own_copies = {n: copy_snippet(EXE, by_name[n][0], infos[by_name[n][0]], prefix=f"X_{n}", callees="O")
                  for n in driven}
    for n, s in own_copies.items():
        hand_written[s.name] = f"civ3_tested_{n}"
    sides = [("hand-written", driver("TEXT_drive_hand_written", {n: s.name for n, s in own_copies.items()}, kept),
              list(own_copies.values())),
             ("recompiled", driver("TEXT_drive_recompiled", {n: root_copy(copies, by_name[n][0]).name for n in driven},
                                   kept), [])]

    os.makedirs(data_dir, exist_ok=True)
    # The states' seed, which their kept Unicorn results are of.
    rng = random.Random("text:gog")
    reader = at["text_reader"]
    cases: list[tuple[str, list[Case]]] = [(f"edge case {n}", [c]) for n, c in edge_cases(rng, at)]
    for path, size in corpus_files(corpus):
        key = hashlib.sha1(open(path, "rb").read()).hexdigest()
        link = os.path.join(data_dir, key + ".txt")
        if not os.path.islink(link) or os.readlink(link) != os.path.abspath(path):
            if os.path.lexists(link):
                os.unlink(link)
            os.symlink(os.path.abspath(path), link)
        cases.append((os.path.relpath(path), [corpus_case(path, size, link, reader)]))

    tests = []
    for desc, cs in cases:
        def then(rng_, lay, st, index, world, cs=cs):
            setup(rng_, st, cs[index], at, pctype)
        args, _ = make_args([], thread=True, recorded=True, places=at, heap_size=0x8000, then=then)
        for who_, drv, extra in sides:
            ret = f"R_TEXT_{len(tests)}"
            snip = Snippet(["popfd"] + T.save_esp(True) + [f"call {drv.name}", f"{ret}:"] + T.restore_esp(True)
                           + ["ret"])
            snip.deps = [drv] + extra + deps + list(stub_of.values()) + helpers
            gen = StateGen([globals_init(init), import_slots(slots)], df=False, indexed=[args])
            tests.append(Test(snip, "overrides", "text", f"{who_} {desc}", gen, opts=OPT_FUNC | OPT_NO_DEMAND,
                              nstates=len(cs), ret_label=ret, functions=tuple((EXE, f) for f in copied),
                              state_key=f"overrides:text:{desc}", dead=(STACK, ESP0 - T.ESP_SHIFT + 4), keeps=keeps,
                              big=True, limits=LIMITS))
    # The longest first, so that the driver processes share them out evenly.
    return sorted(tests, key=lambda t_: -t_.nstates)
