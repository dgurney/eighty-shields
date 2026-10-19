"""The overrides suite's file system: an in-memory one that the stubs of the
Win32 file functions run on, and the C runtime's state over it (the "stdio
world": the low-level handle table, the streams and the files they are
open on), for the C runtime's file functions (civ3/crt/osfhandle.cpp,
lowio.cpp, stdbuf.cpp, stdio.cpp).

The file system is guest memory, a block in the data region that FS_PTR
points to, so that both sides run the same stubs over the same files and
the files are compared with the rest of memory:

- NFILES file records of FILE_SIZE bytes: the name (at most 15 bytes and a
  NUL, compared exactly: Windows compares names without case, which the C
  runtime does not depend on), the attributes (0 for a record that holds no
  file), the size, the data and its capacity, the three FILETIMEs and what
  GetFileType says of it (disk, character device or pipe). A write beyond
  the capacity fails as a full disk;
- NHANDLES handle records of HANDLE_SIZE bytes: the file, the position, the
  access asked for and the kind (0 free, 1 file, 2 directory search). The
  handle of record i is HANDLE_BASE + i;
- a countdown of ReadFile and WriteFile calls, after which one fails with a
  given error (an access-denied, a broken pipe, a full disk), so that the
  error paths of the C runtime's reads and writes run.

The stubs keep Windows' rules where the C runtime can see them: the
dispositions of CreateFileA, read-only files and directories that cannot be
opened for writing or deleted, open files that cannot be deleted, reads at
and past the end, writes past the end that fill the gap with zeros,
negative seeks refused, and the last error of each failure.
"""

from __future__ import annotations

import random

from .harness import DATA, DATA_SIZE

M32 = 0xFFFFFFFF

# Where the stubs find the file system (the data region's first bytes are
# the stubs' process state, gen_overrides.TLS and on).
FS_PTR = DATA + 0x58

NFILES, FILE_SIZE = 8, 0x40
F_NAME, F_ATTR, F_SIZE, F_DATA, F_CAP, F_CTIME, F_ATIME, F_MTIME, F_TYPE = \
    0x00, 0x10, 0x14, 0x18, 0x1C, 0x20, 0x28, 0x30, 0x38
NAME_MAX = 16  # with the NUL
FS_HANDLES = NFILES * FILE_SIZE
NHANDLES, HANDLE_SIZE = 24, 0x28
H_FILE, H_POS, H_ACCESS, H_KIND, H_NEXT, H_PATTERN = 0x00, 0x04, 0x08, 0x0C, 0x10, 0x14
FS_FAIL = FS_HANDLES + NHANDLES * HANDLE_SIZE
FS_FAIL_ERROR = FS_FAIL + 4
FS_SIZE = FS_FAIL + 8
HANDLE_BASE = 0x100

# Win32's attributes, access rights, dispositions, file types and errors.
ATTR_READONLY, ATTR_DIRECTORY, ATTR_ARCHIVE, ATTR_NORMAL = 0x01, 0x10, 0x20, 0x80
GENERIC_READ, GENERIC_WRITE = 0x80000000, 0x40000000
CREATE_NEW, CREATE_ALWAYS, OPEN_EXISTING, OPEN_ALWAYS, TRUNCATE_EXISTING = 1, 2, 3, 4, 5
TYPE_DISK, TYPE_CHAR, TYPE_PIPE = 1, 2, 3
ERROR_FILE_NOT_FOUND, ERROR_PATH_NOT_FOUND, ERROR_TOO_MANY_OPEN_FILES, ERROR_ACCESS_DENIED = 2, 3, 4, 5
ERROR_INVALID_HANDLE, ERROR_SHARING_VIOLATION, ERROR_FILE_EXISTS, ERROR_INVALID_PARAMETER = 6, 32, 80, 87
ERROR_BROKEN_PIPE, ERROR_DISK_FULL, ERROR_INVALID_NAME, ERROR_NEGATIVE_SEEK = 109, 112, 123, 131
# The errors the countdown fails with: those the C runtime's reads and
# writes treat apart (ERROR_ACCESS_DENIED is EBADF, ERROR_BROKEN_PIPE the end
# of a read), and others.
FAIL_ERRORS = [ERROR_ACCESS_DENIED, ERROR_BROKEN_PIPE, ERROR_DISK_FULL, ERROR_INVALID_HANDLE, 33, 0x1F, 0]


def last_error(code: str, last: int) -> str:
    return f"mov dword ptr [{last:#x}], {code}"


def find_file(name_reg: str = "esi") -> list[str]:
    """Code that looks up the file named by the string at `name_reg`: eax its
    record, or 0. It keeps every register but eax, ecx, edx and the flags."""
    return ["push ebx", f"mov eax, dword ptr [{FS_PTR:#x}]", f"mov ecx, {NFILES}",
            "40:", f"cmp dword ptr [eax+{F_ATTR}], 0", "je 42f", "xor edx, edx",
            "41:", f"mov bl, byte ptr [{name_reg}+edx]", "cmp bl, byte ptr [eax+edx]", "jne 42f", "test bl, bl",
            "je 43f", "inc edx", f"cmp edx, {NAME_MAX}", "jb 41b",
            "42:", f"add eax, {FILE_SIZE}", "dec ecx", "jnz 40b", "xor eax, eax", "43:", "pop ebx"]


def free_file() -> list[str]:
    """eax a record that holds no file, or 0; keeps all but eax, ecx, flags."""
    return [f"mov eax, dword ptr [{FS_PTR:#x}]", f"mov ecx, {NFILES}",
            "44:", f"cmp dword ptr [eax+{F_ATTR}], 0", "je 45f", f"add eax, {FILE_SIZE}", "dec ecx", "jnz 44b",
            "xor eax, eax", "45:"]


def handle_record(kind: int | None = 1) -> list[str]:
    """The handle record of the handle in eax, in eax: 0 if it is not one, or
    not of `kind` (None: any kind but free). Keeps all but eax, flags."""
    check = [f"cmp dword ptr [eax+{H_KIND}], {kind}", "je 47f"] if kind else \
        [f"cmp dword ptr [eax+{H_KIND}], 0", "jne 47f"]
    # Tests without the file system have none (FS_PTR is 0).
    return [f"cmp dword ptr [{FS_PTR:#x}], 0", "je 46f", f"sub eax, {HANDLE_BASE:#x}", f"cmp eax, {NHANDLES}", "jae 46f",
            f"imul eax, eax, {HANDLE_SIZE}",
            f"add eax, dword ptr [{FS_PTR:#x}]", f"add eax, {FS_HANDLES}"] + check + ["46:", "xor eax, eax", "47:"]


def free_handle() -> list[str]:
    """eax a free handle record, or 0, and ecx its index; keeps all but eax,
    ecx and the flags."""
    return [f"mov eax, dword ptr [{FS_PTR:#x}]", f"add eax, {FS_HANDLES}", "xor ecx, ecx",
            "48:", f"cmp dword ptr [eax+{H_KIND}], 0", "je 49f", f"add eax, {HANDLE_SIZE}", "inc ecx",
            f"cmp ecx, {NHANDLES}", "jb 48b", "xor eax, eax", "49:"]


def countdown(fail: str) -> list[str]:
    """Code that counts a read or write down and jumps to `fail` with the
    error in ecx when it runs out. Keeps all but ecx, edx and the flags."""
    return [f"mov edx, dword ptr [{FS_PTR:#x}]", f"cmp dword ptr [edx+{FS_FAIL}], 0", "je 39f",
            f"dec dword ptr [edx+{FS_FAIL}]", "jnz 39f", f"mov ecx, dword ptr [edx+{FS_FAIL_ERROR}]",
            f"jmp {fail}", "39:"]


def stub_bodies(last: int, result: tuple[str, ...]) -> dict[str, tuple[tuple[str, ...], int]]:
    """The stubs' bodies by import name, with their stack arguments: `last` is
    the stubs' last error, `result` the code that takes the next result of
    the queue (gen_overrides.RESULT)."""
    err = lambda code: last_error(code, last)
    out = {}
    # CreateFileA(name, access, share, security, disposition, flags, template).
    # After the three pushes the arguments are at esp+16.
    name, access, disposition, flags = "[esp+16]", "[esp+20]", "[esp+32]", "[esp+36]"
    out["CreateFileA"] = ((
        "push ebx", "push esi", "push edi", f"mov esi, dword ptr {name}", *find_file(), "mov ebx, eax",
        f"mov edx, dword ptr {disposition}", "test ebx, ebx", "jz 20f",
        # An existing file.
        f"cmp edx, {CREATE_NEW}", "jne 21f", f"mov ecx, {ERROR_FILE_EXISTS}", "jmp 29f",
        "21:", f"test byte ptr [ebx+{F_ATTR}], {ATTR_DIRECTORY}", "jz 22f", f"mov ecx, {ERROR_ACCESS_DENIED}",
        "jmp 29f",
        "22:", f"test dword ptr {access}, {GENERIC_WRITE:#x}", "jz 23f", f"test byte ptr [ebx+{F_ATTR}], {ATTR_READONLY}",
        "jz 23f", f"mov ecx, {ERROR_ACCESS_DENIED}", "jmp 29f",
        "23:", f"cmp edx, {CREATE_ALWAYS}", "je 24f", f"cmp edx, {TRUNCATE_EXISTING}", "jne 26f",
        "24:", f"mov dword ptr [ebx+{F_SIZE}], 0", "jmp 26f",
        # None: created, unless the disposition only opens.
        "20:", f"cmp edx, {OPEN_EXISTING}", "je 25f", f"cmp edx, {TRUNCATE_EXISTING}", "je 25f",
        f"cmp edx, {CREATE_NEW}", "jb 27f", f"cmp edx, {TRUNCATE_EXISTING}", "ja 27f",
        "xor ecx, ecx", "30:", "cmp byte ptr [esi+ecx], 0", "je 31f", "inc ecx", f"cmp ecx, {NAME_MAX}", "jb 30b",
        f"mov ecx, {ERROR_INVALID_NAME}", "jmp 29f",
        "31:", "test ecx, ecx", "jnz 32f", f"mov ecx, {ERROR_PATH_NOT_FOUND}", "jmp 29f",
        "32:", *free_file(), "test eax, eax", "jnz 33f", f"mov ecx, {ERROR_DISK_FULL}", "jmp 29f",
        "33:", "mov ebx, eax", "push esi", "mov edi, ebx", f"mov ecx, {NAME_MAX}", "rep movsb", "pop esi",
        f"mov eax, dword ptr {flags}", f"and eax, {ATTR_READONLY}", f"or eax, {ATTR_ARCHIVE}",
        f"mov dword ptr [ebx+{F_ATTR}], eax", f"mov dword ptr [ebx+{F_SIZE}], 0",
        f"mov dword ptr [ebx+{F_TYPE}], {TYPE_DISK}",
        # Open it.
        "26:", *free_handle(), "test eax, eax", "jnz 34f", f"mov ecx, {ERROR_TOO_MANY_OPEN_FILES}", "jmp 29f",
        "34:", f"mov dword ptr [eax+{H_FILE}], ebx", f"mov dword ptr [eax+{H_POS}], 0",
        f"mov edx, dword ptr {access}", f"mov dword ptr [eax+{H_ACCESS}], edx", f"mov dword ptr [eax+{H_KIND}], 1",
        f"lea eax, [ecx+{HANDLE_BASE:#x}]", err("0"), "jmp 28f",
        "25:", f"mov ecx, {ERROR_FILE_NOT_FOUND}", "jmp 29f",
        "27:", f"mov ecx, {ERROR_INVALID_PARAMETER}",
        "29:", f"mov dword ptr [{last:#x}], ecx", "or eax, -1",
        "28:", "pop edi", "pop esi", "pop ebx", "ret 28"), 7)
    # ReadFile(handle, buffer, count, read, overlapped), from esp+16.
    out["ReadFile"] = ((
        "push ebx", "push esi", "push edi", "mov eax, dword ptr [esp+16]", *handle_record(), "test eax, eax",
        "jz 20f", "mov ebx, eax", *countdown("23f"),
        f"test dword ptr [ebx+{H_ACCESS}], {GENERIC_READ:#x}", "jnz 22f", f"mov ecx, {ERROR_ACCESS_DENIED}",
        "jmp 23f",
        "22:", f"mov esi, dword ptr [ebx+{H_FILE}]", f"mov ecx, dword ptr [esi+{F_SIZE}]",
        f"sub ecx, dword ptr [ebx+{H_POS}]", "jg 24f", "xor ecx, ecx",
        "24:", "cmp ecx, dword ptr [esp+24]", "jbe 25f", "mov ecx, dword ptr [esp+24]",
        "25:", "mov edx, dword ptr [esp+28]", "mov dword ptr [edx], ecx", "mov edi, dword ptr [esp+20]",
        f"mov esi, dword ptr [esi+{F_DATA}]", f"add esi, dword ptr [ebx+{H_POS}]",
        f"add dword ptr [ebx+{H_POS}], ecx", "rep movsb", "mov eax, 1", "jmp 26f",
        "20:", f"mov ecx, {ERROR_INVALID_HANDLE}",
        "23:", f"mov dword ptr [{last:#x}], ecx", "mov edx, dword ptr [esp+28]", "mov dword ptr [edx], 0",
        "xor eax, eax",
        "26:", "pop edi", "pop esi", "pop ebx", "ret 20"), 5)
    # WriteFile(handle, buffer, count, written, overlapped), from esp+16. A
    # write past the end fills the gap with zeros; one past the capacity
    # writes what fits and fails as a full disk.
    out["WriteFile"] = ((
        "push ebx", "push esi", "push edi", "mov eax, dword ptr [esp+16]", *handle_record(), "test eax, eax",
        "jz 20f", "mov ebx, eax", *countdown("23f"),
        f"test dword ptr [ebx+{H_ACCESS}], {GENERIC_WRITE:#x}", "jnz 22f", f"mov ecx, {ERROR_ACCESS_DENIED}",
        "jmp 23f",
        "22:", f"mov esi, dword ptr [ebx+{H_FILE}]", f"mov ecx, dword ptr [ebx+{H_POS}]",
        f"cmp ecx, dword ptr [esi+{F_CAP}]", "jbe 24f", f"mov ecx, dword ptr [esi+{F_CAP}]",
        "24:", f"mov edx, dword ptr [esi+{F_SIZE}]", "cmp ecx, edx", "jbe 25f", "push ecx",
        f"mov edi, dword ptr [esi+{F_DATA}]", "add edi, edx", "sub ecx, edx", "xor eax, eax", "rep stosb",
        "pop ecx", f"mov dword ptr [esi+{F_SIZE}], ecx",
        "25:", f"mov ecx, dword ptr [esi+{F_CAP}]", f"sub ecx, dword ptr [ebx+{H_POS}]", "ja 26f", "xor ecx, ecx",
        "26:", "cmp ecx, dword ptr [esp+24]", "jbe 27f", "mov ecx, dword ptr [esp+24]",
        "27:", "mov edx, dword ptr [esp+28]", "mov dword ptr [edx], ecx", "push ecx", "push esi",
        f"mov edi, dword ptr [esi+{F_DATA}]", f"add edi, dword ptr [ebx+{H_POS}]", "mov esi, dword ptr [esp+28]",
        "rep movsb", "pop esi", "pop ecx", f"add dword ptr [ebx+{H_POS}], ecx", f"mov eax, dword ptr [ebx+{H_POS}]",
        f"cmp eax, dword ptr [esi+{F_SIZE}]", "jbe 28f", f"mov dword ptr [esi+{F_SIZE}], eax",
        "28:", "mov eax, 1", "cmp ecx, dword ptr [esp+24]", "je 30f", f"mov ecx, {ERROR_DISK_FULL}",
        f"mov dword ptr [{last:#x}], ecx", "xor eax, eax", "jmp 30f",
        "20:", f"mov ecx, {ERROR_INVALID_HANDLE}",
        "23:", f"mov dword ptr [{last:#x}], ecx", "mov edx, dword ptr [esp+28]", "mov dword ptr [edx], 0",
        "xor eax, eax",
        "30:", "pop edi", "pop esi", "pop ebx", "ret 20"), 5)
    # SetFilePointer(handle, low, high, method): the C runtime passes no high
    # dword, so positions are those of 31 bits.
    out["SetFilePointer"] = ((
        "mov eax, dword ptr [esp+4]", *handle_record(), "test eax, eax", "jnz 20f",
        err(str(ERROR_INVALID_HANDLE)), "or eax, -1", "ret 16",
        "20:", "push ebx", "mov ebx, eax", "mov ecx, dword ptr [esp+20]", "xor eax, eax", "cmp ecx, 1", "jb 21f",
        f"mov eax, dword ptr [ebx+{H_POS}]", "je 21f", f"mov eax, dword ptr [ebx+{H_FILE}]",
        f"mov eax, dword ptr [eax+{F_SIZE}]", "cmp ecx, 2", "je 21f", f"mov ecx, {ERROR_INVALID_PARAMETER}",
        "jmp 23f",
        "21:", "add eax, dword ptr [esp+12]", "js 22f", f"mov dword ptr [ebx+{H_POS}], eax", err("0"), "jmp 24f",
        "22:", f"mov ecx, {ERROR_NEGATIVE_SEEK}",
        "23:", f"mov dword ptr [{last:#x}], ecx", "or eax, -1",
        "24:", "pop ebx", "ret 16"), 4)
    out["CloseHandle"] = ((
        "mov eax, dword ptr [esp+4]", *handle_record(), "test eax, eax", "jnz 20f", err(str(ERROR_INVALID_HANDLE)),
        "ret 4", "20:", f"mov dword ptr [eax+{H_KIND}], 0", "mov eax, 1", "ret 4"), 1)
    # A file's type; any other handle (the standard ones _ioinit asks about)
    # gets the queue's.
    out["GetFileType"] = ((
        "mov eax, dword ptr [esp+4]", *handle_record(), "test eax, eax", "jz 20f", f"mov eax, dword ptr [eax+{H_FILE}]",
        f"mov eax, dword ptr [eax+{F_TYPE}]", "ret 4", "20:", *result, "ret 4"), 1)
    out["FlushFileBuffers"] = ((
        "mov eax, dword ptr [esp+4]", *handle_record(), "test eax, eax", "jnz 20f", err(str(ERROR_INVALID_HANDLE)),
        "ret 4", "20:", "mov eax, 1", "ret 4"), 1)
    # The end of the file at the position, the gap filled with zeros.
    out["SetEndOfFile"] = ((
        "push ebx", "push esi", "push edi", "mov eax, dword ptr [esp+16]", *handle_record(), "test eax, eax", "jnz 20f",
        f"mov ecx, {ERROR_INVALID_HANDLE}", "jmp 23f",
        "20:", "mov ebx, eax", f"test dword ptr [ebx+{H_ACCESS}], {GENERIC_WRITE:#x}", "jnz 21f",
        f"mov ecx, {ERROR_ACCESS_DENIED}", "jmp 23f",
        "21:", f"mov esi, dword ptr [ebx+{H_FILE}]", f"mov ecx, dword ptr [ebx+{H_POS}]",
        f"cmp ecx, dword ptr [esi+{F_CAP}]", "jbe 22f", f"mov ecx, {ERROR_DISK_FULL}", "jmp 23f",
        "22:", f"mov edx, dword ptr [esi+{F_SIZE}]", "cmp ecx, edx", "jbe 24f",
        f"mov edi, dword ptr [esi+{F_DATA}]", "add edi, edx", "sub ecx, edx", "xor eax, eax", "rep stosb",
        f"mov ecx, dword ptr [ebx+{H_POS}]",
        "24:", f"mov dword ptr [esi+{F_SIZE}], ecx", "mov eax, 1", "jmp 25f",
        "23:", f"mov dword ptr [{last:#x}], ecx", "xor eax, eax",
        "25:", "pop edi", "pop esi", "pop ebx", "ret 4"), 1)
    # DeleteFileA(name): not a directory, a read-only file or an open one.
    out["DeleteFileA"] = ((
        "push esi", "mov esi, dword ptr [esp+8]", *find_file(), "test eax, eax", "jnz 20f",
        f"mov ecx, {ERROR_FILE_NOT_FOUND}", "jmp 23f",
        "20:", f"test byte ptr [eax+{F_ATTR}], {ATTR_DIRECTORY | ATTR_READONLY}", "jz 21f",
        f"mov ecx, {ERROR_ACCESS_DENIED}", "jmp 23f",
        "21:", f"mov edx, dword ptr [{FS_PTR:#x}]", f"add edx, {FS_HANDLES}", f"mov ecx, {NHANDLES}",
        "22:", f"cmp dword ptr [edx+{H_KIND}], 1", "jne 24f", f"cmp dword ptr [edx+{H_FILE}], eax", "jne 24f",
        f"mov ecx, {ERROR_SHARING_VIOLATION}", "jmp 23f",
        "24:", f"add edx, {HANDLE_SIZE}", "dec ecx", "jnz 22b", f"mov dword ptr [eax+{F_ATTR}], 0", "mov eax, 1",
        "jmp 25f",
        "23:", f"mov dword ptr [{last:#x}], ecx", "xor eax, eax",
        "25:", "pop esi", "ret 4"), 1)
    out["GetFileAttributesA"] = ((
        "push esi", "mov esi, dword ptr [esp+8]", *find_file(), "test eax, eax", "jz 20f",
        f"mov eax, dword ptr [eax+{F_ATTR}]", "pop esi", "ret 4",
        "20:", err(str(ERROR_FILE_NOT_FOUND)), "or eax, -1", "pop esi", "ret 4"), 1)
    # The console's standard handles, which only a console program sets.
    out["SetStdHandle"] = ((*result, "ret 8"), 2)
    return out


# The names the world's files take, and others that no file has. Some differ
# only in case, which the stubs tell apart.
FILE_NAMES = [b"a", b"b.txt", b"B.TXT", b"save.sav", b"Rules.bic", b"x y.biq", b"long name 12.ab", b"dir", b"Saves",
              b"t.tmp", b"conquests.biq", b"c"]
OTHER_NAMES = [b"none", b"z.zz", b"", b"a name too long for it", b"A"]

# The C runtime's ioinfo entries and their osfile bits.
IOINFO_SIZE, IOINFO_BLOCK, IOINFO_OSFILE, IOINFO_PIPECH, IOINFO_LOCKINIT = 0x24, 32, 4, 5, 8
FOPEN, FEOFLAG, FCRLF, FPIPE, FNOINHERIT, FAPPEND, FDEV, FTEXT = 0x01, 0x02, 0x04, 0x08, 0x10, 0x20, 0x40, 0x80
PIOINFO_ENTRIES = 64
# The streams: FILE's fields, the size of a stream beyond _iob (with its
# lock) and the flags.
FILE_STRUCT, FILEX = 0x20, 0x38
S_PTR, S_CNT, S_BASE, S_FLAG, S_FILE, S_CHARBUF, S_BUFSIZ, S_TMPFNAME = 0, 4, 8, 0xC, 0x10, 0x14, 0x18, 0x1C
IOREAD, IOWRT, IONBF, IOMYBUF, IOEOF, IOERR, IOSTRG, IORW, IOYOURBUF, IOSETVBUF = \
    0x1, 0x2, 0x4, 0x8, 0x10, 0x20, 0x40, 0x80, 0x100, 0x400
IOFLRTN, IOCTRLZ, IOCOMMIT = 0x1000, 0x2000, 0x4000
IOB_ENTRIES = 20
BUFSIZ = 0x1000
# The large files' capacity, beyond the C runtime's buffer.
BIG_FILE = 0x1400


class World:
    """One state's stdio world, as the argument kinds pick from it."""

    def __init__(self):
        self.fs = 0
        self.files: list[tuple[bytes, int, int]] = []  # name, attributes, size
        self.open_fhs: list[int] = []
        self.closed_fhs: list[int] = []
        self.nhandle = 0
        self.streams: list[int] = []  # in use
        self.idle_streams: list[int] = []
        self.iob_streams: list[int] = []  # _iob's
        self.std_streams: list[int] = []  # stdin, stdout and stderr
        self.table: list[int] = []  # __piob's entries
        self.iob = 0  # _iob's place, whose streams are there whatever __piob holds


def text_bytes(rng: random.Random, n: int) -> bytes:
    """Contents of a file or a buffer: words and the bytes the C runtime's
    text mode treats apart, mostly as lines ending in CR LF or LF, with a
    lone CR and a Ctrl-Z now and then; or now and then any bytes."""
    if rng.random() < 0.2:
        return rng.randbytes(n)
    out = bytearray()
    while len(out) < n:
        out += bytes(rng.choice(b"abcdefXYZ 01") for _ in range(rng.randrange(1, 24)))
        out += rng.choices((b"\r\n", b"\n", b"\r", b" ", b"\x1a", b"\r\r\n"), (8, 5, 2, 4, 1, 1))[0]
    return bytes(out[:n])


def file_size(rng: random.Random, cap: int) -> int:
    r = rng.random()
    if r < 0.15:
        return 0
    if r < 0.3:
        return rng.randrange(1, 8)
    if r < 0.5 and cap > BUFSIZ + 2:
        return BUFSIZ + rng.randrange(-2, 3)
    if r < 0.6:
        return cap
    return rng.randrange(cap + 1)


def make_world(rng: random.Random, lay, st, places: dict[str, int], streams: bool = True) -> World:
    """A file system and the C runtime's handle table and streams over it,
    written to the state; `lay` places them in the data region, `places` are
    the named globals' places (_iob, __pioinfo, _nhandle, __piob and
    _nstream). Without `streams` the stream globals are left alone."""
    w = World()
    # Two files large enough for reads and writes across the C runtime's
    # buffer, the others small, so that writes fill some up. Their data is
    # one placement, as the region has little room to spare.
    caps = [BIG_FILE, BIG_FILE] + [rng.choice((0x10, 0x80, 0x100, 0x200)) for _ in range(NFILES - 2)]
    rng.shuffle(caps)
    blob = lay.place(sum(caps), 0)
    w.fs = lay.place(FS_SIZE, 0)
    fs = bytearray(FS_SIZE)
    names = rng.sample(FILE_NAMES, NFILES)
    for i in range(NFILES):
        r = rng.random()
        attr = 0 if r < 0.3 else ATTR_DIRECTORY if r < 0.37 else \
            rng.choice((ATTR_ARCHIVE, ATTR_NORMAL, ATTR_ARCHIVE | ATTR_READONLY, ATTR_READONLY))
        size = file_size(rng, caps[i]) if attr and not attr & ATTR_DIRECTORY else 0
        data = blob + sum(caps[:i])
        st.write(data, text_bytes(rng, caps[i]))
        ftype = TYPE_DISK if rng.random() < 0.9 else rng.choice((TYPE_CHAR, TYPE_PIPE, 0))
        rec = bytearray(FILE_SIZE)
        rec[F_NAME:F_NAME + len(names[i]) + 1] = names[i] + b"\0"
        for off, v in ((F_ATTR, attr), (F_SIZE, size), (F_DATA, data), (F_CAP, caps[i]), (F_TYPE, ftype)):
            rec[off:off + 4] = v.to_bytes(4, "little")
        for off in (F_CTIME, F_ATIME, F_MTIME):
            rec[off:off + 8] = filetime(rng).to_bytes(8, "little")
        fs[i * FILE_SIZE:(i + 1) * FILE_SIZE] = rec
        w.files.append((names[i], attr, size))
    # The handle records the handle table's open entries hold.
    handles = 0

    def open_handle() -> int:
        nonlocal handles
        files = [i for i, (_, attr, _) in enumerate(w.files) if attr and not attr & ATTR_DIRECTORY]
        # Half the handles at most, so that opening files works.
        if handles == NHANDLES // 2 or not files:
            return rng.getrandbits(32)
        i = rng.choice(files)
        access = rng.choice((GENERIC_READ, GENERIC_WRITE, GENERIC_READ | GENERIC_WRITE))
        pos = rng.choices((0, w.files[i][2], rng.randrange(w.files[i][2] + 8)), (8, 3, 9))[0]
        h = FS_HANDLES + handles * HANDLE_SIZE
        for off, v in ((H_FILE, w.fs + i * FILE_SIZE), (H_POS, pos), (H_ACCESS, access), (H_KIND, 1)):
            fs[h + off:h + off + 4] = v.to_bytes(4, "little")
        handles += 1
        return HANDLE_BASE + handles - 1

    if rng.random() < 0.15:
        fs[FS_FAIL:FS_FAIL + 4] = rng.randrange(1, 5).to_bytes(4, "little")
        fs[FS_FAIL_ERROR:FS_FAIL_ERROR + 4] = rng.choice(FAIL_ERRORS).to_bytes(4, "little")
    # The handle table: a block of 32 entries, or two, with entries free,
    # open on a file of the file system (now and then on another handle) or
    # neither, with the osfile bits mostly as _sopen sets them.
    # Now and then every entry is open, so that _alloc_osfhnd makes a new
    # block, or all 64 blocks are (the same blocks over and over), so that it
    # finds none.
    blocks = 1 if rng.random() < 0.8 else 2
    r = rng.random()
    full = r < 0.1
    every = r < 0.03
    pioinfo = [0] * PIOINFO_ENTRIES
    table = lay.place(blocks * IOINFO_SIZE * IOINFO_BLOCK, 0)
    for b in range(blocks):
        block = bytearray(IOINFO_SIZE * IOINFO_BLOCK)
        for k in range(IOINFO_BLOCK):
            fh = b * IOINFO_BLOCK + k
            r = rng.random()
            e = bytearray(rng.randbytes(IOINFO_SIZE))
            if full:
                r = 0.5
            if r < 0.4:
                osfhnd, osfile = M32, 0
                w.closed_fhs.append(fh)
            elif r < 0.9:
                osfhnd = open_handle() if rng.random() < 0.9 else rng.getrandbits(32)
                osfile = FOPEN | sum(bit for bit, p in ((FTEXT, 0.5), (FAPPEND, 0.15), (FEOFLAG, 0.1), (FCRLF, 0.1),
                                                      (FDEV, 0.05), (FPIPE, 0.05), (FNOINHERIT, 0.1))
                                     if rng.random() < p)
                w.open_fhs.append(fh)
            else:
                osfhnd, osfile = rng.choice((M32, rng.getrandbits(32))), rng.getrandbits(8) & ~FOPEN
                w.closed_fhs.append(fh)
            e[0:4] = osfhnd.to_bytes(4, "little")
            e[IOINFO_OSFILE] = osfile
            e[IOINFO_PIPECH] = 10 if rng.random() < 0.8 else rng.randrange(256)
            e[IOINFO_LOCKINIT:IOINFO_LOCKINIT + 4] = rng.choice((0, 1)).to_bytes(4, "little")
            block[k * IOINFO_SIZE:(k + 1) * IOINFO_SIZE] = e
        pioinfo[b] = table + b * len(block)
        st.write(pioinfo[b], bytes(block))
    if every:
        pioinfo = [pioinfo[b % blocks] for b in range(PIOINFO_ENTRIES)]
    w.nhandle = (PIOINFO_ENTRIES if every else blocks) * IOINFO_BLOCK
    st.write(places["__pioinfo"], b"".join(p.to_bytes(4, "little") for p in pioinfo))
    st.write(places["_nhandle"], w.nhandle.to_bytes(4, "little"))
    st.write(w.fs, bytes(fs))
    st.write(FS_PTR, w.fs.to_bytes(4, "little"))
    if streams:
        make_streams(rng, lay, st, places, w)
    return w


def make_streams(rng: random.Random, lay, st, places: dict[str, int], w: World):
    """_iob's 20 streams and __piob's table of _nstream pointers to them and
    to streams beyond them (with their locks), some in use: on a handle of
    the world, reading, writing or both, with a buffer of their own, of the
    program's or none, and part of it read or written."""
    w.iob = places["_iob"]
    nstream = IOB_ENTRIES + rng.choice((0, 4, 12)) if rng.random() < 0.97 else rng.choice((0, 3))
    table = []
    own_buffers = 0
    iob = bytearray(IOB_ENTRIES * FILE_STRUCT)
    for i in range(nstream):
        if i < IOB_ENTRIES:
            a = places["_iob"] + i * FILE_STRUCT
            w.iob_streams.append(a)
            if i < 3:
                w.std_streams.append(a)
            if rng.random() < 0.02:
                table.append(0)
                continue
        elif rng.random() < 0.5:
            table.append(0)
            continue
        else:
            a = lay.place(FILEX, 0)
        table.append(a)
        f = bytearray(rng.randbytes(FILEX))
        flag = 0
        if rng.random() < 0.6:
            mode = rng.choice((IOREAD, IOWRT, IORW, IORW | IOREAD, IORW | IOWRT))
            if rng.random() < 0.03:
                mode = 0
            flag = mode | sum(bit for bit, p in ((IOEOF, 0.1), (IOERR, 0.1), (IOSTRG, 0.03), (IOSETVBUF, 0.05),
                                                 (IOFLRTN, 0.05), (IOCTRLZ, 0.05), (IOCOMMIT, 0.1))
                              if rng.random() < p)
            r = rng.random()
            if r < 0.4 and own_buffers < 2:
                # The C runtime's own buffer, now and then of fseek's small
                # size.
                own_buffers += 1
                flag |= IOMYBUF
                size = BUFSIZ if rng.random() < 0.8 else 0x200
            elif r < 0.55:
                flag |= IOYOURBUF
                size = rng.choice((0x10, 0x200))
            elif r < 0.65:
                flag |= IONBF
                size = 2
            else:
                size = 0
            base = (a + S_CHARBUF if flag & IONBF else lay.place(size, 0)) if size else 0
            if size and not flag & IONBF:
                st.write(base, text_bytes(rng, size))
            used = rng.randrange(size + 1) if size else 0
            cnt = rng.randrange(size - used + 1) if flag & IOREAD and size else size - used if flag & IOWRT else 0
            # Now and then a pointer below the buffer or a negative count,
            # which only a program's own misuse makes.
            if rng.random() < 0.03:
                used = -rng.randrange(1, 16)
            if rng.random() < 0.03:
                cnt = -rng.randrange(1, 16)
            fh = rng.choice(w.open_fhs) if w.open_fhs and rng.random() < 0.9 else \
                rng.choice(w.closed_fhs + [M32]) if rng.random() < 0.7 else rng.getrandbits(32)
            tmpfname = 0 if rng.random() < 0.9 else lay.place(8, 0)
            for off, v in ((S_PTR, base + used if size else 0), (S_CNT, cnt), (S_BASE, base), (S_FILE, fh),
                           (S_BUFSIZ, size), (S_TMPFNAME, tmpfname)):
                f[off:off + 4] = (v & M32).to_bytes(4, "little")
            w.streams.append(a)
        else:
            w.idle_streams.append(a)
        f[S_FLAG:S_FLAG + 4] = flag.to_bytes(4, "little")
        if i < IOB_ENTRIES:
            iob[i * FILE_STRUCT:(i + 1) * FILE_STRUCT] = f[:FILE_STRUCT]
        else:
            st.write(a, bytes(f))
    w.table = table
    st.write(places["_iob"], bytes(iob))
    piob = lay.place(4 * nstream, 0)
    st.write(piob, b"".join(p.to_bytes(4, "little") for p in table + [0] * (nstream - len(table))))
    st.write(places["__piob"], piob.to_bytes(4, "little"))
    st.write(places["_nstream"], nstream.to_bytes(4, "little"))


def filetime(rng: random.Random) -> int:
    """A FILETIME between 1980 and 2037, now and then 0 or any."""
    r = rng.random()
    if r < 0.05:
        return 0
    if r < 0.1:
        return rng.getrandbits(64)
    return rng.randrange(0x01A8E79FE1D58000, 0x01DB3B0A0C3F8000)
