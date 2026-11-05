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

The stubs keep the rules of the platform the game runs on (platform/file.h,
whose Win32 adapters are the HLE's), which are Windows' where the C runtime
can see them but for those the HLE does not keep: the dispositions of
CreateFileA, read-only files that cannot be opened for writing, directories
that cannot be opened or deleted, reads at and past the end, writes past
the end that fill the gap with zeros, negative seeks refused, and the last
error of each failure; but every file is a disk file, a new file is never
read-only, a file can be deleted or renamed while it is open or read-only,
and SetFileAttributesA does nothing. The INI file is a table of keys and
their values (FS_PROFILE), whatever the file and the section, which the
stubs of GetPrivateProfileStringA and WritePrivateProfileStringA and the
tester's definitions of the platform's INI files (tests/platform/ini.cpp)
work on alike.

Hand-written code reaches the file system through the platform's file API,
whose definitions in the tester (tests/platform/file.cpp) work on the same
records as the stubs, as the stubs do: a platform handle is a handle record,
and a failure gives the stubs' last error its Win32 error, which those
definitions turn into the platform's error in one place. They take the
records' places and layout from header() (tester_files.h). The stubs that
the platform's work stands in for (PLATFORM_STUBS) are not in the call log,
as hand-written code does not call them; the records show what each side
did.
"""

from __future__ import annotations

import datetime
import random

from .harness import DATA, DATA_SIZE, Sparse

M32 = 0xFFFFFFFF

# Where the stubs find the file system (the data region's first bytes are
# the stubs' process state, gen_overrides.TLS and on).
FS_PTR = DATA + 0x58
# The current directory where CWD_MARK holds CWD_MAGIC (the file browser's
# tests, file_browser.py): where it is, the browser's folder, which
# GetCurrentDirectoryA gives and SetCurrentDirectoryA sets, and in which the
# tester's definitions of the platform's file functions take a path by its
# name in it, as the stubs take a relative name. Elsewhere it is the game's
# folder (ini_file.GAME_FOLDER). The mark keeps the other tests, whose data
# region holds random words there, as they were.
CWD_PTR, CWD_MARK, CWD_MAGIC = DATA + 0xA4, DATA + 0xA8, 0x21445743

NFILES, FILE_SIZE = 8, 0x40
F_NAME, F_ATTR, F_SIZE, F_DATA, F_CAP, F_CTIME, F_ATIME, F_MTIME, F_TYPE, F_SIZE_HIGH = \
    0x00, 0x10, 0x14, 0x18, 0x1C, 0x20, 0x28, 0x30, 0x38, 0x3C
NAME_MAX = 16  # with the NUL
FS_HANDLES = NFILES * FILE_SIZE
NHANDLES, HANDLE_SIZE = 24, 0x28
H_FILE, H_POS, H_ACCESS, H_KIND, H_NEXT, H_PATTERN = 0x00, 0x04, 0x08, 0x0C, 0x10, 0x14
FS_FAIL = FS_HANDLES + NHANDLES * HANDLE_SIZE
FS_FAIL_ERROR = FS_FAIL + 4
# The time zone: the bias FileTimeToLocalFileTime subtracts (in FILETIME
# units), GetTimeZoneInformation's result and its TIME_ZONE_INFORMATION;
# then FileTimeToSystemTime's table of FILETIMEs and their SYSTEMTIMEs,
# which the states fill with every time the files' times can become.
FS_BIAS = FS_FAIL + 8
FS_TZ_ID = FS_BIAS + 8
FS_TZI = FS_TZ_ID + 4
TZI_SIZE = 0xAC
FS_TIMES = FS_TZI + TZI_SIZE
NTIMES, TIME_ENTRY = 3 * 2 * NFILES + 8, 0x18
# The time now, as GetSystemTime and GetLocalTime give it.
FS_NOW = FS_TIMES + NTIMES * TIME_ENTRY
FS_NOW_LOCAL = FS_NOW + 0x10
# Whether a file mapping, and a view of one, fails (ERROR_NOT_ENOUGH_MEMORY).
FS_MAP_FAIL = FS_NOW_LOCAL + 0x10
FS_VIEW_FAIL = FS_MAP_FAIL + 4
# The INI file's keys and their values, the profile functions' (whatever the
# file and section): NPROFILE entries of a key (a NUL-terminated string of
# PROFILE_KEY bytes at most, empty for no entry) and its value.
FS_PROFILE = FS_VIEW_FAIL + 4
NPROFILE, PROFILE_KEY, PROFILE_VALUE = 6, 0x20, 0x40
PROFILE_ENTRY = PROFILE_KEY + PROFILE_VALUE
FS_SIZE = FS_PROFILE + NPROFILE * PROFILE_ENTRY
HANDLE_BASE = 0x100

# Win32's attributes, access rights, dispositions, file types and errors.
ATTR_READONLY, ATTR_DIRECTORY, ATTR_ARCHIVE, ATTR_NORMAL = 0x01, 0x10, 0x20, 0x80
GENERIC_READ, GENERIC_WRITE = 0x80000000, 0x40000000
CREATE_NEW, CREATE_ALWAYS, OPEN_EXISTING, OPEN_ALWAYS, TRUNCATE_EXISTING = 1, 2, 3, 4, 5
TYPE_DISK = 1
ERROR_FILE_NOT_FOUND, ERROR_PATH_NOT_FOUND, ERROR_TOO_MANY_OPEN_FILES, ERROR_ACCESS_DENIED = 2, 3, 4, 5
ERROR_INVALID_HANDLE, ERROR_FILE_EXISTS, ERROR_INVALID_PARAMETER = 6, 80, 87
ERROR_DISK_FULL, ERROR_INVALID_NAME, ERROR_NEGATIVE_SEEK = 112, 123, 131
ERROR_NO_MORE_FILES, ERROR_ALREADY_EXISTS = 18, 183
ERROR_NOT_ENOUGH_MEMORY, ERROR_FILE_INVALID = 8, 1006
# The C runtime's _finddata_t.
FIND_T = 0x118
# WIN32_FIND_DATAA: the attributes, the three times, the size and the name.
FD_ATTR, FD_CTIME, FD_ATIME, FD_MTIME, FD_SIZE_HIGH, FD_SIZE, FD_NAME, FD_ALT_NAME, FIND_DATA = \
    0x00, 0x04, 0x0C, 0x14, 0x1C, 0x20, 0x2C, 0x130, 0x140
# The errors the countdown fails with, those the platform's reads and writes
# give: ERROR_ACCESS_DENIED, which the C runtime treats apart (EBADF), a full
# disk, a bad handle and ERROR_INVALID_FUNCTION, the HLE's for the others.
FAIL_ERRORS = [ERROR_ACCESS_DENIED, ERROR_DISK_FULL, ERROR_INVALID_HANDLE, 1]
# The stubs of the functions that the platform's file API does the work of
# (platform/file.h): the tester's definitions of it (tests/platform/file.cpp)
# work on the same records without calling them, so their calls are not
# logged, and the records show what they did. The file times' conversions
# are the C runtime's own on the platform (civ3/crt/fileops.cpp).
# Hand-written code that still calls them (the C runtime's startup asks
# GetFileType of the standard handles) has its arguments checked only
# through what the stubs do with them.
PLATFORM_STUBS = {"CreateFileA", "ReadFile", "WriteFile", "SetFilePointer", "CloseHandle", "GetFileType",
                  "FlushFileBuffers", "SetEndOfFile", "DeleteFileA", "GetFileAttributesA", "SetFileAttributesA",
                  "CreateDirectoryA", "MoveFileA", "FindFirstFileA", "FindNextFileA", "FindClose",
                  "FileTimeToLocalFileTime", "FileTimeToSystemTime", "CreateFileMappingA", "MapViewOfFile",
                  "UnmapViewOfFile", "GetFileSize", "GetPrivateProfileStringA", "WritePrivateProfileStringA"}


def header(last: int) -> str:
    """tester_files.h: the file system's places and records for the tester's
    definitions of the platform's file API (tests/platform/file.cpp); `last`
    is the stubs' last error."""
    consts = {"FS_PTR": FS_PTR, "LAST_ERROR": last, "NFILES": NFILES, "FILE_SIZE": FILE_SIZE, "F_NAME": F_NAME,
              "F_ATTR": F_ATTR, "F_SIZE": F_SIZE, "F_DATA": F_DATA, "F_CAP": F_CAP, "F_CTIME": F_CTIME,
              "F_ATIME": F_ATIME, "F_MTIME": F_MTIME, "F_TYPE": F_TYPE, "F_SIZE_HIGH": F_SIZE_HIGH,
              "NAME_MAX": NAME_MAX, "FS_HANDLES": FS_HANDLES, "NHANDLES": NHANDLES, "HANDLE_SIZE": HANDLE_SIZE,
              "H_FILE": H_FILE, "H_POS": H_POS, "H_ACCESS": H_ACCESS, "H_KIND": H_KIND, "H_NEXT": H_NEXT,
              "H_PATTERN": H_PATTERN, "FS_FAIL": FS_FAIL, "FS_FAIL_ERROR": FS_FAIL_ERROR, "HANDLE_BASE": HANDLE_BASE,
              "FS_MAP_FAIL": FS_MAP_FAIL, "FS_VIEW_FAIL": FS_VIEW_FAIL, "FS_PROFILE": FS_PROFILE,
              "NPROFILE": NPROFILE, "PROFILE_KEY": PROFILE_KEY, "PROFILE_VALUE": PROFILE_VALUE,
              "PROFILE_ENTRY": PROFILE_ENTRY,
              "ATTR_READONLY": ATTR_READONLY, "ATTR_DIRECTORY": ATTR_DIRECTORY, "ATTR_NORMAL": ATTR_NORMAL,
              "GENERIC_READ": GENERIC_READ, "GENERIC_WRITE": GENERIC_WRITE, "TYPE_DISK": TYPE_DISK,
              "DIALOG_ANSWER": DATA + 0x88, "CWD_PTR": CWD_PTR, "CWD_MARK": CWD_MARK, "CWD_MAGIC": CWD_MAGIC} | \
        {name.lower(): value for name, value in globals().items() if name.startswith("ERROR_")}
    return "// Written by tools/recomp/tests/files.py.\n#pragma once\n#include <cstdint>\n\nnamespace tester_files {\n" + \
        "".join(f"inline constexpr uint32_t {k} = {v:#x};\n" for k, v in consts.items()) + "}\n"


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


def copy_name() -> list[str]:
    """Code that copies the name at esi into a record's name at edi: its
    bytes and NULs to NAME_MAX, as Windows keeps a name, so that the bytes
    past the NUL of the string it is given, which nothing reads, are not the
    file system's. Keeps all but eax, ecx and the flags."""
    return ["push esi", "push edi", f"mov ecx, {NAME_MAX}",
            "72:", "mov al, byte ptr [esi]", "mov byte ptr [edi], al", "inc edi", "test al, al", "jz 73f", "inc esi",
            "73:", "dec ecx", "jnz 72b", "pop edi", "pop esi"]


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
    return [f"cmp dword ptr [{FS_PTR:#x}], 0", "je 46f", f"sub eax, {HANDLE_BASE:#x}", f"cmp eax, {NHANDLES}",
            "jae 46f",
            f"imul eax, eax, {HANDLE_SIZE}",
            f"add eax, dword ptr [{FS_PTR:#x}]", f"add eax, {FS_HANDLES}"] + check + ["46:", "xor eax, eax", "47:"]


def mapping_handle(other: str) -> list[str]:
    """Code that goes on if the handle at [esp+4] is a file mapping's (where a
    file's bytes are), and jumps to `other` if not. Keeps all but eax, ecx,
    edx and the flags."""
    return ["mov eax, dword ptr [esp+4]", f"mov edx, dword ptr [{FS_PTR:#x}]", "test edx, edx", f"jz {other}",
            "test eax, eax", f"jz {other}", f"mov ecx, {NFILES}",
            "53:", f"cmp eax, dword ptr [edx+{F_DATA}]", "je 54f", f"add edx, {FILE_SIZE}", "dec ecx", "jnz 53b",
            f"jmp {other}", "54:"]


def string_length(reg: str) -> list[str]:
    """Code that leaves in ecx the length of the string at `reg`; keeps all
    but ecx, edi, eax and the flags."""
    return [f"mov edi, {reg}", "or ecx, -1", "xor eax, eax", "repne scasb", "not ecx", "dec ecx"]


def profile_entry(key: str) -> list[str]:
    """Code that leaves in edx the profile table's entry whose key is the
    string at the dword `key` (an esp-relative operand, read before it pushes
    nothing), compared without ASCII case, or 0. Keeps all but eax, ecx, edx,
    ebx, edi and the flags."""
    def fold(r: str, done: int) -> list[str]:
        return [f"cmp {r}, 0x41", f"jb {done}f", f"cmp {r}, 0x5a", f"ja {done}f", f"add {r}, 0x20", f"{done}:"]
    return [f"mov edi, dword ptr {key}", f"mov edx, dword ptr [{FS_PTR:#x}]", f"add edx, {FS_PROFILE}",
            f"mov ebx, {NPROFILE}",
            "55:", "cmp byte ptr [edx], 0", "je 57f", "xor ecx, ecx",
            "56:", "mov al, byte ptr [edi+ecx]", "mov ah, byte ptr [edx+ecx]", *fold("al", 58), *fold("ah", 59),
            "cmp al, ah", "jne 57f", "test al, al", "je 54f", "inc ecx", f"cmp ecx, {PROFILE_KEY}", "jb 56b",
            "57:", f"add edx, {PROFILE_ENTRY}", "dec ebx", "jnz 55b", "xor edx, edx", "54:"]


def free_handle() -> list[str]:
    """eax a free handle record, or 0, and ecx its index; keeps all but eax,
    ecx and the flags."""
    return [f"mov eax, dword ptr [{FS_PTR:#x}]", f"add eax, {FS_HANDLES}", "xor ecx, ecx",
            "48:", f"cmp dword ptr [eax+{H_KIND}], 0", "je 49f", f"add eax, {HANDLE_SIZE}", "inc ecx",
            f"cmp ecx, {NHANDLES}", "jb 48b", "xor eax, eax", "49:"]


def name_length(fail: str) -> list[str]:
    """Code that checks the name at esi for a file record (1 to 15 bytes):
    else to `fail` with the error in ecx. Keeps all but ecx and the flags."""
    return ["xor ecx, ecx", "50:", "cmp byte ptr [esi+ecx], 0", "je 51f", "inc ecx", f"cmp ecx, {NAME_MAX}", "jb 50b",
            f"mov ecx, {ERROR_INVALID_NAME}", f"jmp {fail}", "51:", "test ecx, ecx", "jnz 52f",
            f"mov ecx, {ERROR_PATH_NOT_FOUND}", f"jmp {fail}", "52:"]


def find_match() -> list[str]:
    """Code that looks for the next file whose name the pattern of the search
    handle record at ebx matches, from its next index: if one does, it fills
    the WIN32_FIND_DATAA at edi, moves the index past it and goes on at 60f
    with eax 1; if none, at 61f. A '*' matches any bytes, a '?' any one byte
    (as the C runtime's patterns use them; Windows' quirks with dots are not
    kept). Keeps ebx, edi and ebp."""
    return [
        "push esi",
        "62:", f"mov eax, dword ptr [ebx+{H_NEXT}]", f"cmp eax, {NFILES}", "jae 69f", f"inc dword ptr [ebx+{H_NEXT}]",
        f"imul eax, eax, {FILE_SIZE}", f"add eax, dword ptr [{FS_PTR:#x}]", f"cmp dword ptr [eax+{F_ATTR}], 0",
        "je 62b",
        # The match: esi the pattern, ecx the name, with the last star's
        # places in the stack.
        "push eax", "push edi", "push ebx", f"lea esi, [ebx+{H_PATTERN}]", "mov edi, eax", "xor ebx, ebx",
        "63:", "mov al, byte ptr [edi]", "mov dl, byte ptr [esi]", "cmp dl, 0x2a", "je 64f", "test al, al", "jz 66f",
        "cmp dl, 0x3f", "je 65f", "cmp dl, al", "jne 67f",
        "65:", "inc esi", "inc edi", "jmp 63b",
        "64:", "inc esi", "mov ebx, esi", "mov ecx, edi", "jmp 63b",
        "67:", "test ebx, ebx", "jz 68f", "inc ecx", "mov edi, ecx", "mov esi, ebx", "jmp 63b",
        "66:", "test dl, dl", "jnz 68f", "pop ebx", "pop edi", "pop eax", "jmp 70f",
        "68:", "pop ebx", "pop edi", "pop eax", "jmp 62b",
        "69:", "pop esi", "jmp 61f",
        # The find data.
        "70:", f"mov ecx, dword ptr [eax+{F_ATTR}]", f"mov dword ptr [edi+{FD_ATTR}], ecx",
        *[ln for src, dst in ((F_CTIME, FD_CTIME), (F_ATIME, FD_ATIME), (F_MTIME, FD_MTIME))
          for half in (0, 4)
          for ln in (f"mov ecx, dword ptr [eax+{src + half}]", f"mov dword ptr [edi+{dst + half}], ecx")],
        f"mov ecx, dword ptr [eax+{F_SIZE_HIGH}]", f"mov dword ptr [edi+{FD_SIZE_HIGH}], ecx",
        f"mov ecx, dword ptr [eax+{F_SIZE}]", f"mov dword ptr [edi+{FD_SIZE}], ecx",
        f"mov byte ptr [edi+{FD_ALT_NAME}], 0", "push edi", "mov esi, eax", f"add edi, {FD_NAME}",
        f"mov ecx, {NAME_MAX}", "rep movsb", "pop edi", "pop esi", "mov eax, 1", "jmp 60f"]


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
        "22:", f"test dword ptr {access}, {GENERIC_WRITE:#x}", "jz 23f",
        f"test byte ptr [ebx+{F_ATTR}], {ATTR_READONLY}",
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
        "33:", "mov ebx, eax", "mov edi, ebx", *copy_name(),
        f"mov dword ptr [ebx+{F_ATTR}], {ATTR_NORMAL}", f"mov dword ptr [ebx+{F_SIZE}], 0",
        f"mov dword ptr [ebx+{F_TYPE}], {TYPE_DISK}",
        # Open it.
        "26:", *free_handle(), "test eax, eax", "jnz 34f", f"mov ecx, {ERROR_TOO_MANY_OPEN_FILES}", "jmp 29f",
        "34:", f"mov dword ptr [eax+{H_FILE}], ebx", f"mov dword ptr [eax+{H_POS}], 0",
        f"mov edx, dword ptr {access}", f"and edx, {GENERIC_READ | GENERIC_WRITE:#x}",
        f"mov dword ptr [eax+{H_ACCESS}], edx", f"mov dword ptr [eax+{H_KIND}], 1",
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
        # The size grows to the end of what was written, never past the
        # capacity (a write from past it writes nothing).
        f"cmp eax, dword ptr [esi+{F_CAP}]", "ja 28f",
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
    # CloseHandle(handle): a file's or a search's, or a mapping's, which
    # CreateFileMappingA makes of its file's bytes (below).
    out["CloseHandle"] = ((
        *mapping_handle("21f"), "mov eax, 1", "ret 4",
        "21:", "mov eax, dword ptr [esp+4]", *handle_record(), "test eax, eax", "jnz 20f",
        err(str(ERROR_INVALID_HANDLE)), "ret 4", "20:", f"mov dword ptr [eax+{H_KIND}], 0", "mov eax, 1", "ret 4"), 1)
    # CreateFileMappingA(handle, security, protect, high, low, name): where its
    # file's bytes are, which MapViewOfFile gives as the view (as the
    # platform's mapped file keeps its view for the mapping), unless the
    # file is empty or the file system says it fails.
    out["CreateFileMappingA"] = ((
        "mov eax, dword ptr [esp+4]", *handle_record(), "test eax, eax", "jnz 20f",
        err(str(ERROR_INVALID_HANDLE)), "ret 24",
        "20:", f"mov edx, dword ptr [{FS_PTR:#x}]", f"cmp dword ptr [edx+{FS_MAP_FAIL}], 0", "je 21f",
        err(str(ERROR_NOT_ENOUGH_MEMORY)), "xor eax, eax", "ret 24",
        "21:", f"mov eax, dword ptr [eax+{H_FILE}]", f"cmp dword ptr [eax+{F_SIZE}], 0", "jne 22f",
        err(str(ERROR_FILE_INVALID)), "xor eax, eax", "ret 24",
        "22:", f"mov eax, dword ptr [eax+{F_DATA}]", "ret 24"), 6)
    # MapViewOfFile(mapping, access, high, low, bytes): the file's bytes where
    # the file system keeps them, unless it says the view fails.
    out["MapViewOfFile"] = ((
        f"mov edx, dword ptr [{FS_PTR:#x}]", "xor eax, eax", f"cmp dword ptr [edx+{FS_VIEW_FAIL}], eax", "jne 20f",
        "mov eax, dword ptr [esp+4]", "ret 20",
        "20:", err(str(ERROR_NOT_ENOUGH_MEMORY)), "ret 20"), 5)
    out["UnmapViewOfFile"] = (("mov eax, 1", "ret 4"), 1)
    # GetPrivateProfileStringA(section, key, default, buffer, size, file): the
    # key's value in the table, its key compared without ASCII case, or the
    # default without the spaces at its end, cut to the buffer's size less
    # one with a NUL after; the bytes copied. From esp+16 after the pushes.
    out["GetPrivateProfileStringA"] = ((
        "push ebx", "push esi", "push edi", *profile_entry("[esp+20]"), "test edx, edx", "jz 30f",
        f"lea esi, [edx+{PROFILE_KEY}]", *string_length("esi"), "jmp 31f",
        "30:", "mov esi, dword ptr [esp+24]", *string_length("esi"),
        "32:", "test ecx, ecx", "jz 31f", "cmp byte ptr [esi+ecx-1], 0x20", "jne 31f", "dec ecx", "jmp 32b",
        "31:", "mov edx, dword ptr [esp+32]", "xor eax, eax", "test edx, edx", "jz 34f", "dec edx", "cmp ecx, edx",
        "jbe 33f", "mov ecx, edx", "33:", "mov eax, ecx", "mov edi, dword ptr [esp+28]", "rep movsb",
        "mov byte ptr [edi], 0",
        "34:", "pop edi", "pop esi", "pop ebx", "ret 24"), 6)
    # WritePrivateProfileStringA(section, key, value, file): the key's entry,
    # or a free one, given the value; 0 for a key or a value too long for an
    # entry, or no entry free.
    out["WritePrivateProfileStringA"] = ((
        "push ebx", "push esi", "push edi", "mov esi, dword ptr [esp+20]", *string_length("esi"),
        f"cmp ecx, {PROFILE_KEY}", "jae 39f", "mov esi, dword ptr [esp+24]", *string_length("esi"),
        f"cmp ecx, {PROFILE_VALUE}", "jae 39f", *profile_entry("[esp+20]"), "test edx, edx", "jnz 36f",
        f"mov edx, dword ptr [{FS_PTR:#x}]", f"add edx, {FS_PROFILE}", f"mov ebx, {NPROFILE}",
        "35:", "cmp byte ptr [edx], 0", "je 37f", f"add edx, {PROFILE_ENTRY}", "dec ebx", "jnz 35b", "jmp 39f",
        "37:", "mov esi, dword ptr [esp+20]", *string_length("esi"), "inc ecx", "mov edi, edx", "rep movsb",
        "36:", "mov esi, dword ptr [esp+24]", *string_length("esi"), "inc ecx", f"lea edi, [edx+{PROFILE_KEY}]",
        "rep movsb", "mov eax, 1", "jmp 38f",
        "39:", "xor eax, eax",
        "38:", "pop edi", "pop esi", "pop ebx", "ret 16"), 4)
    # GetFileSize(handle, &high): the size's low dword, as the seeks have it.
    out["GetFileSize"] = ((
        "mov eax, dword ptr [esp+4]", *handle_record(), "test eax, eax", "jnz 20f",
        err(str(ERROR_INVALID_HANDLE)), "or eax, -1", "ret 8",
        "20:", "mov ecx, dword ptr [esp+8]", "test ecx, ecx", "jz 21f", "mov dword ptr [ecx], 0",
        "21:", f"mov eax, dword ptr [eax+{H_FILE}]", f"mov eax, dword ptr [eax+{F_SIZE}]", "ret 8"), 2)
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
    # DeleteFileA(name): not a directory.
    out["DeleteFileA"] = ((
        "push esi", "mov esi, dword ptr [esp+8]", *find_file(), "test eax, eax", "jnz 20f",
        f"mov ecx, {ERROR_FILE_NOT_FOUND}", "jmp 23f",
        "20:", f"test byte ptr [eax+{F_ATTR}], {ATTR_DIRECTORY}", "jz 21f",
        f"mov ecx, {ERROR_ACCESS_DENIED}", "jmp 23f",
        "21:", f"mov dword ptr [eax+{F_ATTR}], 0", "mov eax, 1", "jmp 25f",
        "23:", f"mov dword ptr [{last:#x}], ecx", "xor eax, eax",
        "25:", "pop esi", "ret 4"), 1)
    out["GetFileAttributesA"] = ((
        "push esi", "mov esi, dword ptr [esp+8]", *find_file(), "test eax, eax", "jz 20f",
        f"mov eax, dword ptr [eax+{F_ATTR}]", "pop esi", "ret 4",
        "20:", err(str(ERROR_FILE_NOT_FOUND)), "or eax, -1", "pop esi", "ret 4"), 1)
    # The console's standard handles, which only a console program sets.
    out["SetStdHandle"] = ((*result, "ret 8"), 2)
    # SetFileAttributesA(name, attributes) does nothing, as the HLE's.
    out["SetFileAttributesA"] = (("mov eax, 1", "ret 8"), 2)
    # CreateDirectoryA(name, security).
    out["CreateDirectoryA"] = ((
        "push ebx", "push esi", "push edi", "mov esi, dword ptr [esp+16]", *find_file(), "test eax, eax", "jz 20f",
        f"mov ecx, {ERROR_ALREADY_EXISTS}", "jmp 29f",
        "20:", *name_length("29f"), *free_file(), "test eax, eax", "jnz 21f", f"mov ecx, {ERROR_DISK_FULL}",
        "jmp 29f",
        "21:", "mov edi, eax", "mov ebx, eax", *copy_name(),
        f"mov dword ptr [ebx+{F_ATTR}], {ATTR_DIRECTORY}", f"mov dword ptr [ebx+{F_SIZE}], 0", "mov eax, 1",
        "jmp 28f",
        "29:", f"mov dword ptr [{last:#x}], ecx", "xor eax, eax",
        "28:", "pop edi", "pop esi", "pop ebx", "ret 8"), 2)
    # MoveFileA(old, new): not onto a name that is there.
    out["MoveFileA"] = ((
        "push ebx", "push esi", "push edi", "mov esi, dword ptr [esp+16]", *find_file(), "test eax, eax", "jnz 20f",
        f"mov ecx, {ERROR_FILE_NOT_FOUND}", "jmp 29f",
        "20:", "mov ebx, eax", "mov esi, dword ptr [esp+20]", *find_file(), "test eax, eax", "jz 21f",
        f"mov ecx, {ERROR_ALREADY_EXISTS}", "jmp 29f",
        "21:", *name_length("29f"), "mov edi, ebx", *copy_name(),
        "mov eax, 1", "jmp 28f",
        "29:", f"mov dword ptr [{last:#x}], ecx", "xor eax, eax",
        "28:", "pop edi", "pop esi", "pop ebx", "ret 8"), 2)
    # FindFirstFileA(pattern, data): the pattern's last component, against
    # the names (the file system has no directories of its own).
    out["FindFirstFileA"] = ((
        "push ebx", "push esi", "push edi", "mov esi, dword ptr [esp+16]", "mov edi, dword ptr [esp+20]",
        "mov eax, esi", "20:", "mov cl, byte ptr [eax]", "inc eax", "test cl, cl", "jz 21f", "cmp cl, 0x5c",
        "jne 20b", "mov esi, eax", "jmp 20b",
        "21:", *name_length("29f"), *free_handle(), "test eax, eax", "jnz 22f",
        f"mov ecx, {ERROR_TOO_MANY_OPEN_FILES}", "jmp 29f",
        "22:", "mov ebx, eax", "push ecx", "push edi", f"lea edi, [ebx+{H_PATTERN}]", *copy_name(),
        "pop edi", f"mov dword ptr [ebx+{H_KIND}], 2", f"mov dword ptr [ebx+{H_NEXT}], 0",
        *find_match(),
        "61:", "pop ecx", f"mov dword ptr [ebx+{H_KIND}], 0", f"mov ecx, {ERROR_FILE_NOT_FOUND}", "jmp 29f",
        "60:", "pop ecx", f"lea eax, [ecx+{HANDLE_BASE:#x}]", err("0"), "jmp 28f",
        "29:", f"mov dword ptr [{last:#x}], ecx", "or eax, -1",
        "28:", "pop edi", "pop esi", "pop ebx", "ret 8"), 2)
    out["FindNextFileA"] = ((
        "push ebx", "push esi", "push edi", "mov eax, dword ptr [esp+16]", *handle_record(2), "test eax, eax",
        "jnz 20f", f"mov ecx, {ERROR_INVALID_HANDLE}", "jmp 29f",
        "20:", "mov ebx, eax", "mov edi, dword ptr [esp+20]", *find_match(),
        "61:", f"mov ecx, {ERROR_NO_MORE_FILES}", "jmp 29f",
        "60:", "jmp 28f",
        "29:", f"mov dword ptr [{last:#x}], ecx", "xor eax, eax",
        "28:", "pop edi", "pop esi", "pop ebx", "ret 8"), 2)
    out["FindClose"] = ((
        "mov eax, dword ptr [esp+4]", *handle_record(2), "test eax, eax", "jnz 20f", err(str(ERROR_INVALID_HANDLE)),
        "ret 4", "20:", f"mov dword ptr [eax+{H_KIND}], 0", "mov eax, 1", "ret 4"), 1)
    # FileTimeToLocalFileTime(utc, local): less the bias, which is the time
    # zone's now, whatever the date (as Windows').
    out["FileTimeToLocalFileTime"] = ((
        "push esi", "push edi", "mov esi, dword ptr [esp+12]", "mov edi, dword ptr [esp+16]",
        f"mov edx, dword ptr [{FS_PTR:#x}]", "mov eax, dword ptr [esi]", "mov ecx, dword ptr [esi+4]",
        f"sub eax, dword ptr [edx+{FS_BIAS}]", f"sbb ecx, dword ptr [edx+{FS_BIAS + 4}]", "mov dword ptr [edi], eax",
        "mov dword ptr [edi+4], ecx", "mov eax, 1", "pop edi", "pop esi", "ret 8"), 2)
    # FileTimeToSystemTime(time, system): from the table; a time not in it is
    # one Windows refuses (from 2^63 on, which the states do not leave out
    # of the table otherwise), without a last error, as the platform has
    # none.
    out["FileTimeToSystemTime"] = ((
        "push esi", "push edi", "mov esi, dword ptr [esp+12]", f"mov edx, dword ptr [{FS_PTR:#x}]",
        f"add edx, {FS_TIMES}", f"mov ecx, {NTIMES}",
        "20:", "mov eax, dword ptr [esi]", "cmp eax, dword ptr [edx]", "jne 21f", "mov eax, dword ptr [esi+4]",
        "cmp eax, dword ptr [edx+4]", "jne 21f", "test eax, eax", "js 21f", "lea esi, [edx+8]",
        "mov edi, dword ptr [esp+16]", "mov ecx, 4", "rep movsd", "mov eax, 1", "jmp 22f",
        "21:", f"add edx, {TIME_ENTRY}", "dec ecx", "jnz 20b", "xor eax, eax",
        "22:", "pop edi", "pop esi", "ret 8"), 2)
    for name, at in (("GetSystemTime", FS_NOW), ("GetLocalTime", FS_NOW_LOCAL)):
        out[name] = ((
            "push esi", "push edi", f"mov esi, dword ptr [{FS_PTR:#x}]", f"add esi, {at}",
            "mov edi, dword ptr [esp+12]", "mov ecx, 4", "rep movsd", "pop edi", "pop esi", "ret 4"), 1)
    out["GetTimeZoneInformation"] = ((
        "push esi", "push edi", f"mov esi, dword ptr [{FS_PTR:#x}]", f"add esi, {FS_TZI}",
        "mov edi, dword ptr [esp+12]",
        f"mov ecx, {TZI_SIZE // 4}", "rep movsd", f"mov eax, dword ptr [{FS_PTR:#x}]",
        f"mov eax, dword ptr [eax+{FS_TZ_ID}]", "pop edi", "pop esi", "ret 4"), 1)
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
# The C runtime's lock table: its entries, those with a critical section in
# its data (_mtinitlocks'), and a critical section's size.
LOCKS, STATIC_LOCKS, CRITICAL_SECTION = 0x30, (1, 9, 13, 0x11), 0x18
BUFSIZ = 0x1000
# The large files' capacity, beyond the C runtime's buffer.
BIG_FILE = 0x1400
# Every file's capacity in a roomy world (make_world), as a disk has room
# for a whole scenario's sections (scenario_file.py's writer).
ROOMY_CAP = 0x4000


# The profile table's keys, and values that the preferences' atoi reads
# otherwise than a plain parse would (white space, signs, letters after the
# digits, numbers past 32 bits) or not at all, and that the text reader's
# field reads otherwise than atoi (a comma, its prefixes, bits past 32). The
# autosave reads Max Autosaves, the new-game setup's reader and writer the
# keys from Difficulty on (an array's first and last among them), the
# start-up Language.
PROFILE_KEYS = [b"KeepRes", b"Prefs Format", b"Video Mode", b"Speed", b"Last Name", b"Bits",
                b"Max Autosaves", b"Difficulty", b"Top Menu", b"Faction0", b"Preferences", b"CustomLeaderName",
                b"WorldSeedName", b"ActualCiv30", b"Language"]
PROFILE_VALUES = [b"1", b"2", b"0", b"12abc", b"  -7", b"\t+5", b"4294967296", b"2147483648", b"-2147483649", b"abc",
                  b"", b"-", b"x" * (PROFILE_VALUE - 1), b"0x1F", b"0b1011", b"0d42", b"12,34", b"1" * 33,
                  b" 5 ", b"0101,1"]

# The new-game setup (civ3/include/civ3/game/game.h): its size, and its
# texts' offsets and sizes, the custom names' and the seed's name's.
NEW_GAME_SIZE = 0x264
NEW_GAME_TEXTS = [(0xe4, 0x20), (0x104, 0x18), (0x11c, 0x28), (0x144, 0x28), (0x16c, 0x28), (0x1bc, 10)]
# A world setting as the set-up's screen chooses it (0 to 3, the last
# random), or now and then as a preferences file edited by hand has it,
# which the new game's start clamps (main_menu_new_game).
WORLD_SETTING = (1, 0, 2, 3) * 3 + (-1, 6)
# The set-up's numbers that the preferences keep, by their places, each the
# default (civ3/game/prefs.cpp's keys) or others its screens choose; the
# factions' and the final civilizations' (0x10, 0x1e4) apart.
NEW_GAME_NUMBERS = [
    (0x000, (1, 0, 2, 3)), (0x004, (0x0198A7FE, 0x0198A7FC, 0x01000000)), (0x008, (0, 1, 3, 5, 7)),
    (0x00C, (0x000481DF, 0x000481DE, 0x00048000)), (0x08C, (540, 200, 0)), (0x090, (50000, 10000)),
    (0x094, (1, 3)), (0x098, (20000, 10000)), (0x09C, (100000, 50000)), (0x0A0, (66, 50)), (0x0A4, (66, 50)),
    (0x0A8, (10, 5)), (0x0AC, (10, 5)), (0x0B0, (5, 2)), (0x0B4, (100, 50)), (0x0B8, (25, 10)),
    (0x0BC, (1000, 500)), (0x0C4, (2, 0, 4)), (0x0C8, (127, 0, 64)), (0x0CC, (127, 0, 64)), (0x0D0, (127, 0, 64)),
    (0x0D4, (0x0001AE80, 0)), (0x0D8, (0, 0x41)), (0x0DC, (0x18, 0)), (0x0E0, (0, 0x6)), (0x194, (0, 1)),
    (0x19C, WORLD_SETTING), (0x1A0, (1, 0, 2, 3, 4, 1, 0, 2, 3, 4, -1, 7)), (0x1A4, WORLD_SETTING),
    (0x1A8, WORLD_SETTING), (0x1AC, WORLD_SETTING), (0x1B0, WORLD_SETTING), (0x1B4, (2, 0, 4, 5)),
    (0x1B8, (0, 12345, 0x7FFFFFFF)),
    (0x1C8, (1, 0, 2)), (0x1CC, (1, 0, 4)), (0x1D0, (1, 0, 2)), (0x1D4, (1, 0, 2)), (0x1D8, (1, 0, 2)),
    (0x1DC, (1, 0, 2)), (0x1E0, (2, 0, 5)), (0x260, (0, 1, 0x80000002)),
]


def search(rng: random.Random, fs, h: int):
    """A directory search under way at handle record `h` of `fs`, as
    _findfirst leaves it (or at its end)."""
    pattern = rng.choice((b"*", b"*.*", b"?", b"*t*", b"b*", b"x"))
    fs[h + H_KIND:h + H_KIND + 4] = (2).to_bytes(4, "little")
    fs[h + H_NEXT:h + H_NEXT + 4] = rng.randrange(NFILES + 1).to_bytes(4, "little")
    fs[h + H_PATTERN:h + H_PATTERN + len(pattern)] = pattern


class World:
    """One state's stdio world, as the argument kinds pick from it."""

    def __init__(self):
        self.profile: list[bytes] = []  # the profile table's keys
        self.prefs_text = 0  # the preferences' value buffer
        self.fs = 0
        self.files: list[tuple[bytes, int, int]] = []  # name, attributes, size
        self.records: list[tuple[int, int, int]] = []  # the files' data, size and capacity
        self.open_fhs: list[int] = []
        self.closed_fhs: list[int] = []
        self.nhandle = 0
        self.streams: list[int] = []  # in use
        self.read_streams: list[int] = []  # in use for reading (_IOREAD)
        self.unbuffered: list[int] = []  # in use without a buffer yet, which _getbuf allocates
        self.idle_streams: list[int] = []
        self.iob_streams: list[int] = []  # _iob's
        self.std_streams: list[int] = []  # stdin, stdout and stderr
        self.table: list[int] = []  # __piob's entries
        self.iob = 0  # _iob's place, whose streams are there whatever __piob holds
        self.find_handles: list[int] = []  # directory searches, some at their end
        self.free_handle = 0  # the handle table's first free record
        self.pioinfo: list[int] = []  # __pioinfo's blocks of ioinfo entries, by fh >> 5
        self.now = b""  # the SYSTEMTIME of the time now, in UTC
        self.times: list[int] = []  # the files' FILETIMEs


def text_bytes(rng: random.Random, n: int) -> bytes:
    """Contents of a file or a buffer: words and the bytes the C runtime's
    text mode treats apart, mostly as lines ending in CR LF or LF, with a
    lone CR and a Ctrl-Z now and then; or now and then any bytes."""
    native = getattr(rng, "text_bytes", None)
    if native is not None:
        return native(n, TEXT_CHARS, TEXT_ENDINGS, TEXT_WEIGHTS)
    if rng.random() < 0.2:
        return rng.randbytes(n)
    out = bytearray()
    while len(out) < n:
        # Characters as rng.choice(TEXT_CHARS) picks them, from the same
        # numbers: each the one the top 4 bits of the generator's next 32-bit
        # number pick, until they are below 12. The numbers are drawn in
        # batches of no more than are still needed.
        m = rng.randrange(1, 24)
        while m:
            got = rng.getrandbits(32 * m).to_bytes(4 * m, "little")[3::4].translate(_TEXT_BY_TOP, _TEXT_REJECTED)
            out += got
            m -= len(got)
        out += rng.choices(TEXT_ENDINGS, TEXT_WEIGHTS)[0]
    return bytes(out[:n])


TEXT_CHARS = b"abcdefXYZ 01"
TEXT_ENDINGS = (b"\r\n", b"\n", b"\r", b" ", b"\x1a", b"\r\r\n")
TEXT_WEIGHTS = (8, 5, 2, 4, 1, 1)
# By the top byte of a 32-bit number: the character its top 4 bits choose.
_TEXT_BY_TOP = bytes(TEXT_CHARS[b >> 4] if b >> 4 < len(TEXT_CHARS) else 0 for b in range(256))
_TEXT_REJECTED = bytes(b for b in range(256) if b >> 4 >= len(TEXT_CHARS))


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


def text_read_boundary(lay, st, w, fh: int, case: int) -> int:
    """A disk text read ending on CR, with LF, another byte or EOF next."""
    payload, count = ((b"\r\n", 1), (b"a\r\n", 2), (b"\rX", 1), (b"a\rX", 2),
                      (b"a\r", 2), (b"\r", 1))[case % 6]
    data = lay.place(len(payload), 0)
    st.write(data, payload)
    for off, value in ((F_ATTR, ATTR_NORMAL), (F_DATA, data), (F_SIZE, len(payload)), (F_CAP, len(payload)),
                       (F_TYPE, TYPE_DISK), (F_SIZE_HIGH, 0)):
        st.write(w.fs + off, value.to_bytes(4, "little"))
    for off, value in ((H_FILE, w.fs), (H_POS, 0), (H_ACCESS, GENERIC_READ), (H_KIND, 1)):
        st.write(w.fs + FS_HANDLES + off, value.to_bytes(4, "little"))
    st.write(w.fs + FS_FAIL, M32.to_bytes(4, "little"))
    entry = w.pioinfo[fh >> 5] + IOINFO_SIZE * (fh & 31)
    st.write(entry, HANDLE_BASE.to_bytes(4, "little"))
    st.write(entry + IOINFO_OSFILE, bytes([FOPEN | FTEXT, 10]))
    return count


def one_file(name: bytes, data: int, size: int, exists: bool, map_fails: bool = False,
             view_fails: bool = False) -> bytes:
    """A file system of one file (the first record), for the tests whose
    world has a file the engine's mapped file maps (flc.py, pcx.py): its name
    (cut where a record's ends, so that a longer one is found by no path),
    its bytes and size, whether it is there, and whether its mapping or its
    view fails. Its records' places are the file system's place plus
    F_NAME, F_ATTR, F_SIZE and F_DATA."""
    fs = bytearray(FS_SIZE)
    fs[F_NAME:F_NAME + NAME_MAX] = name[:NAME_MAX - 1].ljust(NAME_MAX, b"\0")
    for off, v in ((F_ATTR, ATTR_NORMAL if exists else 0), (F_SIZE, size), (F_DATA, data), (F_CAP, 1 << 24),
                   (F_TYPE, TYPE_DISK), (FS_MAP_FAIL, map_fails), (FS_VIEW_FAIL, view_fails)):
        fs[off:off + 4] = int(v).to_bytes(4, "little")
    return bytes(fs)


# The lock table's entries that the C runtime's data initialises (1, 9, 0xd
# and 0x11).
STATIC_LOCKS = (1, 9, 0xD, 0x11)


def make_world(rng: random.Random, lay, st, places: dict[str, int], streams: bool = True,
               large: bool = True, roomy: bool = False) -> World:
    """A file system and the C runtime's handle table and streams over it,
    written to the state; `lay` places them in the data region, `places` are
    the named globals' places (_iob, __pioinfo, _nhandle, __piob and
    _nstream). Without `streams` the stream globals are left alone; without
    `large` every file is small, for a test whose heap needs the room; with
    `roomy` each has ROOMY_CAP bytes of room, in a block of its own (the
    tests of WIDE_KINDS, gen_overrides.py)."""
    w = World()
    # Two files large enough for reads and writes across the C runtime's
    # buffer, the others small, so that writes fill some up. Their data is
    # one placement, as the region has little room to spare. Of each file's
    # room the state writes its contents, as far as its size: a read stops
    # there, and a write past it fills the gap with zeros.
    caps = [BIG_FILE if large else rng.choice((0x100, 0x200)) for _ in range(2)] + \
        [rng.choice((0x10, 0x80, 0x100, 0x200)) for _ in range(NFILES - 2)]
    rng.shuffle(caps)
    blob = 0 if roomy else lay.place(sum(caps), 0)
    w.fs = lay.place(FS_SIZE, 0)
    fs = bytearray(FS_SIZE)
    names = rng.sample(FILE_NAMES, NFILES)
    for i in range(NFILES):
        r = rng.random()
        attr = 0 if r < 0.3 else ATTR_DIRECTORY if r < 0.37 else rng.choice((ATTR_NORMAL, ATTR_ARCHIVE | ATTR_READONLY))
        size = file_size(rng, caps[i]) if attr and not attr & ATTR_DIRECTORY else 0
        cap = ROOMY_CAP if roomy else caps[i]
        data = lay.place(cap, 0) if roomy else blob + sum(caps[:i])
        if size:
            st.write(data, text_bytes(rng, size))
        rec = bytearray(FILE_SIZE)
        rec[F_NAME:F_NAME + len(names[i]) + 1] = names[i] + b"\0"
        for off, v in ((F_ATTR, attr), (F_SIZE, size), (F_DATA, data), (F_CAP, cap), (F_TYPE, TYPE_DISK)):
            rec[off:off + 4] = v.to_bytes(4, "little")
        for off in (F_CTIME, F_ATIME, F_MTIME):
            rec[off:off + 8] = filetime(rng).to_bytes(8, "little")
        # What only the find data shows: a size of 4 GiB or more.
        if rng.random() < 0.05:
            rec[F_SIZE_HIGH:F_SIZE_HIGH + 4] = rng.randrange(1, 4).to_bytes(4, "little")
        fs[i * FILE_SIZE:(i + 1) * FILE_SIZE] = rec
        w.files.append((names[i], attr, size))
        w.records.append((data, size, cap))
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

    w.now = time_zone(rng, fs)
    keys = rng.sample(PROFILE_KEYS, NPROFILE)
    # The format mostly among them, which the string reader asks for, as
    # the table has fewer entries than keys.
    if b"Prefs Format" not in keys and rng.random() < 0.6:
        keys[rng.randrange(NPROFILE)] = b"Prefs Format"
    for i, key in enumerate(keys):
        if rng.random() < 0.3:
            continue
        at = FS_PROFILE + i * PROFILE_ENTRY
        # The format that has the string reader ask the file, mostly, and
        # the one after which the setup's top menu is one more.
        r = rng.random()
        value = rng.choice(PROFILE_VALUES) if key != b"Prefs Format" or r >= 0.8 else b"2" if r < 0.6 else b"1"
        fs[at:at + len(key)] = key
        fs[at + PROFILE_KEY:at + PROFILE_KEY + len(value)] = value
        w.profile.append(key)
    w.times = [int.from_bytes(fs[i * FILE_SIZE + off:i * FILE_SIZE + off + 8], "little")
               for i in range(NFILES) for off in (F_CTIME, F_ATIME, F_MTIME)]
    # Directory searches under way, as _findfirst leaves them.
    for _ in range(rng.choice((0, 1, 2))):
        search(rng, fs, FS_HANDLES + handles * HANDLE_SIZE)
        w.find_handles.append(HANDLE_BASE + handles)
        handles += 1
    w.free_handle = handles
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
        block = Sparse(IOINFO_SIZE * IOINFO_BLOCK)
        for k in range(IOINFO_BLOCK):
            fh = b * IOINFO_BLOCK + k
            r = rng.random()
            e = k * IOINFO_SIZE
            if full:
                r = 0.5
            # A closed entry as _close and _free_osfhnd leave it, and as a new
            # block's entries start: no handle and no flags.
            if r < 0.5:
                osfhnd, osfile = M32, 0
                w.closed_fhs.append(fh)
            else:
                osfhnd = open_handle() if rng.random() < 0.9 else rng.getrandbits(32)
                osfile = FOPEN | sum(bit for bit, p in ((FTEXT, 0.5), (FAPPEND, 0.15), (FEOFLAG, 0.1), (FCRLF, 0.1),
                                                      (FDEV, 0.05), (FPIPE, 0.05), (FNOINHERIT, 0.1))
                                     if rng.random() < p)
                w.open_fhs.append(fh)
            block.pack_into("<I", e, osfhnd)
            block[e + IOINFO_OSFILE] = osfile
            block[e + IOINFO_PIPECH] = 10 if rng.random() < 0.8 else rng.randrange(256)
            # The padding before the lock's flag too, so that the entry's
            # fields are one run of the state's writes.
            block[e + IOINFO_PIPECH + 1:e + IOINFO_LOCKINIT] = bytes(IOINFO_LOCKINIT - IOINFO_PIPECH - 1)
            block.pack_into("<I", e + IOINFO_LOCKINIT, rng.choice((0, 1)))
            # Its lock, a critical section the first lock initialises, which
            # holds what the heap held in the block _ioinit allocated, or the
            # section's: the state's own random bytes.
            block[e + IOINFO_LOCKINIT + 4:e + IOINFO_SIZE] = rng.randbytes(IOINFO_SIZE - IOINFO_LOCKINIT - 4)
        pioinfo[b] = table + b * len(block)
        st.write(pioinfo[b], block)
    if every:
        pioinfo = [pioinfo[b % blocks] for b in range(PIOINFO_ENTRIES)]
    w.pioinfo = pioinfo
    w.nhandle = (PIOINFO_ENTRIES if every else blocks) * IOINFO_BLOCK
    st.write(places["__pioinfo"], b"".join(p.to_bytes(4, "little") for p in pioinfo))
    st.write(places["_nhandle"], w.nhandle.to_bytes(4, "little"))
    st.write(w.fs, bytes(fs))
    st.write(FS_PTR, w.fs.to_bytes(4, "little"))
    # The C runtime's time zone, which __tzset has set up from ZONE (0
    # seconds from UTC, no daylight saving).
    st.write(places["tzset_done"], (1).to_bytes(4, "little"))
    st.write(places["_timezone"], bytes(4))
    st.write(places["_daylight"], bytes(4))
    # The lock table: its static locks with their critical sections, as the
    # C runtime's data has them, and the others, the handles' and the
    # streams', made already, sharing one, as the stubs keep nothing in a
    # critical section and the region has little room to spare. A lock not
    # made yet has _lock allocate it, under the lock-table lock, which it
    # would take again without end were that not there; its failure ends
    # the process (_amsg_exit), which _lock's own tests have.
    made = lay.place(CRITICAL_SECTION, 0)
    table = b"".join((lay.place(CRITICAL_SECTION, 0) if i in STATIC_LOCKS else made).to_bytes(4, "little")
                     for i in range(LOCKS))
    st.write(places["_locktable"], table)
    if streams:
        make_streams(rng, lay, st, places, w)
    return w


def make_streams(rng: random.Random, lay, st, places: dict[str, int], w: World):
    """_iob's 20 streams and __piob's table of _nstream pointers to them and
    to streams beyond them (with their locks), some in use: on an open
    handle of the world, reading, writing or both, with a buffer of their
    own, of the program's or none, and part of it read or written. The
    others are as _getstream or fclose leave them: no count, the pointer at
    the buffer's start (none, or the one-byte buffer in the stream) and the
    handle -1 or the one that the stream was open on."""
    w.iob = places["_iob"]
    nstream = IOB_ENTRIES + rng.choice((0, 4, 12)) if rng.random() < 0.97 else rng.choice((0, 3))
    table = []
    own_buffers = 0
    # _iob's entries that hold no stream are zeros, as the C runtime's data
    # has them.
    iob = Sparse(IOB_ENTRIES * FILE_STRUCT)
    made = min(nstream, IOB_ENTRIES) * FILE_STRUCT
    iob[made:] = bytes(len(iob) - made)
    for i in range(nstream):
        if i < IOB_ENTRIES:
            a = places["_iob"] + i * FILE_STRUCT
            w.iob_streams.append(a)
            if i < 3:
                w.std_streams.append(a)
            if rng.random() < 0.02:
                table.append(0)
                iob[i * FILE_STRUCT:(i + 1) * FILE_STRUCT] = bytes(FILE_STRUCT)
                continue
        elif rng.random() < 0.5:
            table.append(0)
            continue
        else:
            a = lay.place(FILEX, 0)
        table.append(a)
        f, at = (iob, i * FILE_STRUCT) if i < IOB_ENTRIES else (Sparse(FILEX), 0)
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
            used = rng.randrange(size + 1) if size else 0
            cnt = rng.randrange(size - used + 1) if flag & IOREAD and size else size - used if flag & IOWRT else 0
            # Of the buffer the bytes that a read or ftell can reach: from
            # its start those read or written, and those left to read.
            reach = min(size, max(0, used + (cnt if flag & IOREAD else 0)))
            if reach and not flag & IONBF:
                st.write(base, text_bytes(rng, reach))
            fh = rng.choice(w.open_fhs) if w.open_fhs else M32
            tmpfname = 0 if rng.random() < 0.9 else lay.place(8, 0)
            for off, v in ((S_PTR, base + used if size else 0), (S_CNT, cnt), (S_BASE, base), (S_FILE, fh),
                           (S_BUFSIZ, size), (S_TMPFNAME, tmpfname)):
                f.pack_into("<I", at + off, v & M32)
            w.streams.append(a)
            if not size:
                w.unbuffered.append(a)
            if flag & IOREAD:
                w.read_streams.append(a)
        else:
            # Its last handle stays in the table, open again or not.
            base = a + S_CHARBUF if rng.random() < 0.2 else 0
            fh = M32 if rng.random() < 0.5 else rng.choice(w.open_fhs + w.closed_fhs + [M32])
            for off, v in ((S_PTR, base), (S_CNT, 0), (S_BASE, base), (S_FILE, fh),
                           (S_BUFSIZ, 2 if base else rng.choice((0, BUFSIZ))), (S_TMPFNAME, 0)):
                f.pack_into("<I", at + off, v & M32)
            w.idle_streams.append(a)
        f.pack_into("<I", at + S_FLAG, flag)
        # Its one-byte buffer (and the padding after it), which holds the
        # last byte an unbuffered stream moved: the state's own.
        f[at + S_CHARBUF:at + S_CHARBUF + 4] = rng.randbytes(4)
        if i >= IOB_ENTRIES:
            st.write(a, f)
    w.table = table
    st.write(places["_iob"], iob)
    piob = lay.place(4 * nstream, 0)
    st.write(piob, b"".join(p.to_bytes(4, "little") for p in table + [0] * (nstream - len(table))))
    st.write(places["__piob"], piob.to_bytes(4, "little"))
    st.write(places["_nstream"], nstream.to_bytes(4, "little"))


def read_stream(rng: random.Random, lay, st, w: World | None, data: bytes, other: int | None = None) -> int:
    """A stream that reads a file of `data` from its start, for the readers
    of a file's records (biq.py, rules.py, sections.py): one of the world's
    files rewritten to hold it, with bytes after its size that a read must
    not reach, opened for reading through the last handle record and an
    entry of the handle table's first block, with the stream's buffer not
    made yet, the C runtime's own (of fseek's small size, in room for the
    whole of it), the program's or none. No ReadFile fails: the
    reads' errors are the C runtime's tests'. With `other`, a stream of
    write_stream's open beside it (gen_overrides' streams of a copy), it is
    on another file, handle record and entry."""
    if w is None:
        raise RuntimeError("a stream of a file's records needs the stdio world")
    i = rng.randrange(NFILES)
    blob = lay.place(len(data) + 0x10, 0)
    if data:
        st.write(blob, data)
    fh = _game_file(rng, st, w, i, blob, len(data), len(data) + rng.choice((0, 0x10)), 0, GENERIC_READ, other)
    f = Sparse(FILEX)
    flag, size = rng.choices(((IOREAD, 0), (IOREAD | IOMYBUF, 0x200), (IOREAD | IOYOURBUF, 0x200),
                              (IOREAD | IOYOURBUF, 0x40), (IOREAD | IOYOURBUF, 0x13), (IOREAD | IONBF, 2)),
                             (2, 2, 1, 1, 2, 2))[0]
    a = lay.place(FILEX, 0)
    # The C runtime's own buffer is _getbuf's BUFSIZ bytes, of which the
    # size fseek leaves is a part: the first _filbuf after it gives the
    # buffer its whole size back, and the next fills all of it.
    room = BUFSIZ if flag & IOMYBUF else size
    base = (a + S_CHARBUF if flag & IONBF else lay.place(room, 0)) if size else 0
    for off, v in ((S_PTR, base), (S_CNT, 0), (S_BASE, base), (S_FLAG, flag), (S_FILE, fh), (S_BUFSIZ, size),
                   (S_TMPFNAME, 0)):
        f.pack_into("<I", off, v)
    st.write(a, f)
    return a


def write_stream(rng: random.Random, lay, st, w: World | None, roomy: bool = False) -> int:
    """A stream that writes a file, as the game's writers of a scenario's
    or a save's records get it (fopen's "wb", then the records before
    theirs): one of the world's files rewritten, empty or holding what was
    written before, at its end, opened for writing through the last handle
    record and an entry of the handle table's first block, with the
    stream's buffer not made yet (nothing written to it yet), the C
    runtime's own (of fseek's small size, as the region has little room to
    spare) or the program's, part full, or none. Its file has room for what
    a record writes (ROOMY_CAP with `roomy`, the tests of
    gen_overrides.WIDE_KINDS), or now and then little, as a full disk
    leaves it. No WriteFile fails otherwise: the writes' errors are the C
    runtime's tests'."""
    if w is None:
        raise RuntimeError("a stream of a file's records needs the stdio world")
    i = rng.randrange(NFILES)
    # A full disk, which the writers do not check for: the C runtime's
    # writes fail and set the stream's error.
    cap = rng.choice((0, 0x10, 0x40)) if rng.random() < 0.05 else ROOMY_CAP if roomy else 0x1000
    blob = lay.place(max(cap, 4), 0)
    size = min(cap, rng.choice((0, 0, rng.randrange(1, 0x40))))
    if size:
        st.write(blob, rng.randbytes(size))
    fh = _game_file(rng, st, w, i, blob, size, cap, size, GENERIC_WRITE)
    f = Sparse(FILEX)
    flag, bufsiz = rng.choices(((IOWRT, 0), (IOWRT | IOMYBUF, 0x200), (IOWRT | IOYOURBUF, 0x200),
                                (IOWRT | IOYOURBUF, 0x40), (IOWRT | IOYOURBUF, 0x13), (IOWRT | IONBF, 2)),
                               (3, 3, 1, 1, 1, 1))[0]
    a = lay.place(FILEX, 0)
    base = (a + S_CHARBUF if flag & IONBF else lay.place(bufsiz, 0)) if bufsiz else 0
    # What the buffer holds of the bytes written before, not flushed yet;
    # a buffer is made by the first write, which leaves a count of what is
    # left of it.
    used = rng.randrange(bufsiz) if bufsiz and not flag & IONBF and rng.random() < 0.6 else 0
    if used:
        st.write(base, rng.randbytes(used))
    cnt = bufsiz - used if used else 0
    for off, v in ((S_PTR, base + used), (S_CNT, cnt), (S_BASE, base), (S_FLAG, flag), (S_FILE, fh),
                   (S_BUFSIZ, bufsiz), (S_TMPFNAME, 0)):
        f.pack_into("<I", off, v)
    st.write(a, f)
    return a


def _game_file(rng: random.Random, st, w: World, i: int, blob: int, size: int, cap: int, pos: int,
               access: int, other: int | None = None) -> int:
    """The world's file i rewritten to hold `size` bytes of `cap` at `blob`,
    open at `pos` with `access` through the last handle record and an entry
    of the handle table's first block, whose index it returns (read_stream,
    write_stream); beside the stream `other` (one of those), through the
    record before the last, on another file and entry."""
    if other is not None:
        taken = st_read32(st, other + S_FILE)
        i = (st_file_of(st, w, taken) + 1 + rng.randrange(NFILES - 1)) % NFILES
    rec = bytearray(FILE_SIZE)
    rec[F_NAME:F_NAME + 6] = b"r.biq\0"
    for off, v in ((F_ATTR, ATTR_ARCHIVE), (F_SIZE, size), (F_DATA, blob), (F_CAP, cap), (F_TYPE, TYPE_DISK)):
        rec[off:off + 4] = v.to_bytes(4, "little")
    st.write(w.fs + i * FILE_SIZE, bytes(rec))
    h = NHANDLES - 1 if other is None else NHANDLES - 2
    hrec = bytearray(HANDLE_SIZE)
    for off, v in ((H_FILE, w.fs + i * FILE_SIZE), (H_POS, pos), (H_ACCESS, access), (H_KIND, 1)):
        hrec[off:off + 4] = v.to_bytes(4, "little")
    st.write(w.fs + FS_HANDLES + h * HANDLE_SIZE, bytes(hrec))
    st.write(w.fs + FS_FAIL, bytes(4))
    fh = rng.randrange(IOINFO_BLOCK)
    if other is not None and fh == taken:
        fh = (fh + 1) % IOINFO_BLOCK
    entry = Sparse(IOINFO_SIZE)
    entry.pack_into("<I", 0, HANDLE_BASE + h)
    entry[IOINFO_OSFILE] = FOPEN
    entry[IOINFO_PIPECH] = 10
    entry.pack_into("<I", IOINFO_LOCKINIT, rng.choice((0, 1)))
    st.write(w.pioinfo[0] + fh * IOINFO_SIZE, entry)
    return fh


def st_read32(st, a: int) -> int:
    """The dword at `a` of the state's last writes there."""
    try:
        return st.read_word32(a)
    except KeyError:
        raise RuntimeError(f"the state does not write {a:#x}") from None


def st_file_of(st, w: World, fh: int) -> int:
    """The index of the world's file that a game stream's entry fh is open
    on (through its handle record)."""
    h = st_read32(st, w.pioinfo[0] + fh * IOINFO_SIZE) - HANDLE_BASE
    return (st_read32(st, w.fs + FS_HANDLES + h * HANDLE_SIZE + H_FILE) - w.fs) // FILE_SIZE


# Time zones as GetTimeZoneInformation gives them: the bias in minutes, the
# standard and daylight names, the dates the changes are on (SYSTEMTIMEs:
# year, month, day of the week, the week of the month from 1 to 5, the last,
# hour; a year of 0 is a rule every year) and their biases. UTC and India
# have no daylight time; New York's and Berlin's change in the northern
# hemisphere's spring and autumn, Sydney's and Santiago's the other way
# round; Newfoundland's bias has half hours; one zone's dates are absolute
# (a year given, the day a day of the month), as some old ones were.
# The HLE's time zone in deterministic mode, which the golden master plays
# in: UTC, without daylight saving. The C runtime's time zone is set up
# from it already (make_world), as the platform's directory search gives
# times in UTC (docs/re/crt.md, "File system, directory search and time").
ZONE = (0, "Coordinated Universal Time", None, 0, "Coordinated Universal Time", None, 0)
TIME_ZONE_UNKNOWN = 0


def systemtime(year: int, month: int, dow: int, day: int, hour: int = 0, minute: int = 0, second: int = 0,
               ms: int = 0) -> bytes:
    return b"".join(v.to_bytes(2, "little") for v in (year, month, dow, day, hour, minute, second, ms))


def tzi_bytes(zone: tuple) -> bytes:
    """A TIME_ZONE_INFORMATION of `zone`."""
    bias, std_name, std_date, std_bias, dst_name, dst_date, dst_bias = zone
    tzi = bytearray(TZI_SIZE)
    tzi[0:4] = (bias & M32).to_bytes(4, "little")
    for at, name in ((4, std_name), (0x58, dst_name)):
        tzi[at:at + 64] = name.encode("utf-16-le")[:62].ljust(64, b"\0")
    for at, date in ((0x44, std_date), (0x98, dst_date)):
        tzi[at:at + 16] = systemtime(*date) if date else bytes(16)
    tzi[0x54:0x58] = (std_bias & M32).to_bytes(4, "little")
    tzi[0xA8:0xAC] = (dst_bias & M32).to_bytes(4, "little")
    return bytes(tzi)


def time_zone(rng: random.Random, fs: bytearray) -> bytes:
    """The file system's time zone (ZONE), FileTimeToSystemTime's table (the
    SYSTEMTIMEs of the files' times, and of random ones) and the time now.
    Returns the time now's SYSTEMTIME."""
    fs[FS_BIAS:FS_BIAS + 8] = bytes(8)
    fs[FS_TZ_ID:FS_TZ_ID + 4] = TIME_ZONE_UNKNOWN.to_bytes(4, "little")
    fs[FS_TZI:FS_TZI + TZI_SIZE] = tzi_bytes(ZONE)
    times = [int.from_bytes(fs[i * FILE_SIZE + off:i * FILE_SIZE + off + 8], "little")
             for i in range(NFILES) for off in (F_CTIME, F_ATIME, F_MTIME)]
    times += EDGE_TIMES
    times += [filetime(rng) for _ in range(NTIMES - len(times))]
    for k, t in enumerate(times):
        st = system_time(t)
        entry = t.to_bytes(8, "little") + (st or bytes(16))
        if st is None:
            entry = (1 << 63 | t).to_bytes(8, "little") + bytes(16)  # never matches: the stub refuses the time
        fs[FS_TIMES + k * TIME_ENTRY:FS_TIMES + (k + 1) * TIME_ENTRY] = entry
    now = rng.randrange(0x01A8E79FE1D58000, 0x01DB3B0A0C3F8000)
    utc = system_time(now)
    fs[FS_NOW:FS_NOW + 16] = utc
    fs[FS_NOW_LOCAL:FS_NOW_LOCAL + 16] = utc
    return utc


def system_time(t: int) -> bytes | None:
    """FileTimeToSystemTime's SYSTEMTIME of the FILETIME t, or None for one it
    refuses (and those past what Python's dates hold)."""
    if t >= 1 << 63:
        return None
    try:
        d = datetime.datetime(1601, 1, 1) + datetime.timedelta(microseconds=t // 10)
    except OverflowError:
        return None
    return systemtime(d.year, d.month, (d.weekday() + 1) % 7, d.day, d.hour, d.minute, d.second,
                      t // 10_000 % 1000)


# FILETIMEs at the ends of what a time_t holds: around 1970-01-01, the
# wrap past 2038-01-19 03:14:07 and the end of 2038.
_SECOND, _TO_1970 = 10_000_000, 11_644_473_600
EDGE_TIMES = [(_TO_1970 + t) * _SECOND + d for t, d in
              ((0, -1), (0, 0), (0x7FFFFFFF, 0), (0x80000000, 0), (2177452799, 9_999_999), (2177452800, 0))]


def filetime(rng: random.Random) -> int:
    """A FILETIME between 1980 and 2037, now and then 0, one of EDGE_TIMES
    or any."""
    r = rng.random()
    if r < 0.05:
        return 0
    if r < 0.1:
        return rng.getrandbits(64)
    if r < 0.15:
        return rng.choice(EDGE_TIMES)
    return rng.randrange(0x01A8E79FE1D58000, 0x01DB3B0A0C3F8000)
