//! The asm half of the file world: the places and records of the overrides suite's file
//! system, an in-memory one in guest memory that the stubs of the Win32 file
//! functions run on, so that both sides run the same stubs over the same files
//! and the files are compared with the rest of memory.

use civ3_gen::harness::DATA;
use civ3_gen::util::OrdMap;

use crate::guest::{cat, l};

// Where the stubs find the file system (the data region's first bytes are the
// stubs' process state, TLS and on).
pub const FS_PTR: i64 = DATA + 0x58;
// The current directory where CWD_MARK holds CWD_MAGIC (the file browser's
// tests, file_browser.rs): where it is, which GetCurrentDirectoryA gives and
// SetCurrentDirectoryA sets, as the tester's platform does, and in which the
// tester's definitions of the platform's file functions take a path by its
// name in it, as the stubs take a relative name. Elsewhere it is the game's
// folder (marks::ini_file::GAME_FOLDER). The mark keeps the other tests, whose data
// region holds random words there, as they were.
pub const CWD_PTR: i64 = DATA + 0xA4;
pub const CWD_MARK: i64 = DATA + 0xA8;
pub const CWD_MAGIC: i64 = 0x21445743;

pub const NFILES: i64 = 8;
pub const FILE_SIZE: i64 = 0x40;
pub const F_NAME: i64 = 0x00;
pub const F_ATTR: i64 = 0x10;
pub const F_SIZE: i64 = 0x14;
pub const F_DATA: i64 = 0x18;
pub const F_CAP: i64 = 0x1C;
pub const F_CTIME: i64 = 0x20;
pub const F_ATIME: i64 = 0x28;
pub const F_MTIME: i64 = 0x30;
pub const F_TYPE: i64 = 0x38;
pub const F_SIZE_HIGH: i64 = 0x3C;
// With the NUL.
pub const NAME_CAPACITY: i64 = 16;
pub const FS_HANDLES: i64 = NFILES * FILE_SIZE;
pub const NHANDLES: i64 = 24;
pub const HANDLE_SIZE: i64 = 0x28;
pub const H_FILE: i64 = 0x00;
pub const H_POS: i64 = 0x04;
pub const H_ACCESS: i64 = 0x08;
pub const H_KIND: i64 = 0x0C;
pub const H_NEXT: i64 = 0x10;
pub const H_PATTERN: i64 = 0x14;
pub const FS_FAIL: i64 = FS_HANDLES + NHANDLES * HANDLE_SIZE;
pub const FS_FAIL_ERROR: i64 = FS_FAIL + 4;
// The time zone: the bias FileTimeToLocalFileTime subtracts (in FILETIME
// units), GetTimeZoneInformation's result and its TIME_ZONE_INFORMATION; then
// FileTimeToSystemTime's table of FILETIMEs and their SYSTEMTIMEs, which the
// states fill with every time the files' times can become.
pub const FS_BIAS: i64 = FS_FAIL + 8;
pub const FS_TZ_ID: i64 = FS_BIAS + 8;
pub const FS_TZI: i64 = FS_TZ_ID + 4;
pub const TZI_SIZE: i64 = 0xAC;
pub const FS_TIMES: i64 = FS_TZI + TZI_SIZE;
pub const NTIMES: i64 = 3 * 2 * NFILES + 8;
pub const TIME_ENTRY: i64 = 0x18;
// The time now, as GetSystemTime and GetLocalTime give it.
pub const FS_NOW: i64 = FS_TIMES + NTIMES * TIME_ENTRY;
pub const FS_NOW_LOCAL: i64 = FS_NOW + 0x10;
// Whether a file mapping, and a view of one, fails (ERROR_NOT_ENOUGH_MEMORY).
pub const FS_MAP_FAIL: i64 = FS_NOW_LOCAL + 0x10;
pub const FS_VIEW_FAIL: i64 = FS_MAP_FAIL + 4;
// The INI file's keys and their values, the profile functions' (whatever the
// file and section): NPROFILE entries of a key (a NUL-terminated string of
// PROFILE_KEY bytes at most, empty for no entry) and its value.
pub const FS_PROFILE: i64 = FS_VIEW_FAIL + 4;
pub const NPROFILE: i64 = 6;
pub const PROFILE_KEY: i64 = 0x20;
pub const PROFILE_VALUE: i64 = 0x40;
pub const PROFILE_ENTRY: i64 = PROFILE_KEY + PROFILE_VALUE;
pub const FS_SIZE: i64 = FS_PROFILE + NPROFILE * PROFILE_ENTRY;
pub const HANDLE_BASE: i64 = 0x100;

// Win32's attributes, access rights, dispositions, file types and errors.
pub const ATTR_READONLY: i64 = 0x01;
pub const ATTR_DIRECTORY: i64 = 0x10;
pub const ATTR_ARCHIVE: i64 = 0x20;
pub const ATTR_NORMAL: i64 = 0x80;
pub const GENERIC_READ: i64 = 0x80000000;
pub const GENERIC_WRITE: i64 = 0x40000000;
pub const CREATE_NEW: i64 = 1;
pub const CREATE_ALWAYS: i64 = 2;
pub const OPEN_EXISTING: i64 = 3;
pub const OPEN_ALWAYS: i64 = 4;
pub const TRUNCATE_EXISTING: i64 = 5;
pub const TYPE_DISK: i64 = 1;
pub const ERROR_FILE_NOT_FOUND: i64 = 2;
pub const ERROR_PATH_NOT_FOUND: i64 = 3;
pub const ERROR_TOO_MANY_OPEN_FILES: i64 = 4;
pub const ERROR_ACCESS_DENIED: i64 = 5;
pub const ERROR_INVALID_HANDLE: i64 = 6;
pub const ERROR_FILE_EXISTS: i64 = 80;
pub const ERROR_INVALID_PARAMETER: i64 = 87;
pub const ERROR_DISK_FULL: i64 = 112;
pub const ERROR_INVALID_NAME: i64 = 123;
pub const ERROR_NEGATIVE_SEEK: i64 = 131;
pub const ERROR_NO_MORE_FILES: i64 = 18;
pub const ERROR_ALREADY_EXISTS: i64 = 183;
pub const ERROR_NOT_ENOUGH_MEMORY: i64 = 8;
pub const ERROR_FILE_INVALID: i64 = 1006;
// The C runtime's _finddata_t.
pub const FIND_T: i64 = 0x118;
// WIN32_FIND_DATAA: the attributes, the three times, the size and the name.
pub const FD_ATTR: i64 = 0x00;
pub const FD_CTIME: i64 = 0x04;
pub const FD_ATIME: i64 = 0x0C;
pub const FD_MTIME: i64 = 0x14;
pub const FD_SIZE_HIGH: i64 = 0x1C;
pub const FD_SIZE: i64 = 0x20;
pub const FD_NAME: i64 = 0x2C;
pub const FD_ALT_NAME: i64 = 0x130;
pub const FIND_DATA: i64 = 0x140;
// The errors the countdown fails with, those the platform's reads and writes
// give: ERROR_ACCESS_DENIED, which the C runtime treats apart (EBADF), a full
// disk, a bad handle and ERROR_INVALID_FUNCTION, the HLE's for the others.
pub const FAIL_ERRORS: [i64; 4] = [ERROR_ACCESS_DENIED, ERROR_DISK_FULL, ERROR_INVALID_HANDLE, 1];
// The stubs of the functions that the platform's file API does the work of
// (platform/file.h): the tester's definitions of it (tests/platform/file.cpp)
// work on the same records without calling them, so their calls are not logged,
// and the records show what they did. The file times' conversions are the C
// runtime's own on the platform (civ3/crt/fileops.cpp). Hand-written code that
// still calls them (the C runtime's startup asks GetFileType of the standard
// handles) has its arguments checked only through what the stubs do with them.
pub const PLATFORM_STUBS: [&str; 24] = [
    "CreateFileA", "ReadFile", "WriteFile", "SetFilePointer", "CloseHandle", "GetFileType",
    "FlushFileBuffers", "SetEndOfFile", "DeleteFileA", "GetFileAttributesA", "SetFileAttributesA",
    "CreateDirectoryA", "MoveFileA", "FindFirstFileA", "FindNextFileA", "FindClose",
    "FileTimeToLocalFileTime", "FileTimeToSystemTime", "CreateFileMappingA", "MapViewOfFile",
    "UnmapViewOfFile", "GetFileSize", "GetPrivateProfileStringA", "WritePrivateProfileStringA",
];

/// tester_files.h: the file system's places and records for the tester's definitions of the
/// platform's file API (tests/platform/file.cpp); `last` is the stubs' last error.
pub fn header(last: i64) -> String {
    let consts: &[(&str, i64)] = &[
        ("FS_PTR", FS_PTR), ("LAST_ERROR", last), ("NFILES", NFILES), ("FILE_SIZE", FILE_SIZE), ("F_NAME", F_NAME),
        ("F_ATTR", F_ATTR), ("F_SIZE", F_SIZE), ("F_DATA", F_DATA), ("F_CAP", F_CAP), ("F_CTIME", F_CTIME),
        ("F_ATIME", F_ATIME), ("F_MTIME", F_MTIME), ("F_TYPE", F_TYPE), ("F_SIZE_HIGH", F_SIZE_HIGH),
        ("NAME_CAPACITY", NAME_CAPACITY), ("FS_HANDLES", FS_HANDLES), ("NHANDLES", NHANDLES), ("HANDLE_SIZE", HANDLE_SIZE),
        ("H_FILE", H_FILE), ("H_POS", H_POS), ("H_ACCESS", H_ACCESS), ("H_KIND", H_KIND), ("H_NEXT", H_NEXT),
        ("H_PATTERN", H_PATTERN), ("FS_FAIL", FS_FAIL), ("FS_FAIL_ERROR", FS_FAIL_ERROR), ("HANDLE_BASE", HANDLE_BASE),
        ("FS_MAP_FAIL", FS_MAP_FAIL), ("FS_VIEW_FAIL", FS_VIEW_FAIL), ("FS_PROFILE", FS_PROFILE),
        ("NPROFILE", NPROFILE), ("PROFILE_KEY", PROFILE_KEY), ("PROFILE_VALUE", PROFILE_VALUE),
        ("PROFILE_ENTRY", PROFILE_ENTRY),
        ("ATTR_READONLY", ATTR_READONLY), ("ATTR_DIRECTORY", ATTR_DIRECTORY), ("ATTR_NORMAL", ATTR_NORMAL),
        ("GENERIC_READ", GENERIC_READ), ("GENERIC_WRITE", GENERIC_WRITE), ("TYPE_DISK", TYPE_DISK),
        ("DIALOG_ANSWER", DATA + 0x88), ("CWD_PTR", CWD_PTR), ("CWD_MARK", CWD_MARK), ("CWD_MAGIC", CWD_MAGIC),
        ("FOLDER_MAX", crate::marks::file_browser::FOLDER_MAX),
        ("error_file_not_found", ERROR_FILE_NOT_FOUND), ("error_path_not_found", ERROR_PATH_NOT_FOUND),
        ("error_too_many_open_files", ERROR_TOO_MANY_OPEN_FILES), ("error_access_denied", ERROR_ACCESS_DENIED),
        ("error_invalid_handle", ERROR_INVALID_HANDLE), ("error_file_exists", ERROR_FILE_EXISTS),
        ("error_invalid_parameter", ERROR_INVALID_PARAMETER), ("error_disk_full", ERROR_DISK_FULL),
        ("error_invalid_name", ERROR_INVALID_NAME), ("error_negative_seek", ERROR_NEGATIVE_SEEK),
        ("error_no_more_files", ERROR_NO_MORE_FILES), ("error_already_exists", ERROR_ALREADY_EXISTS),
        ("error_not_enough_memory", ERROR_NOT_ENOUGH_MEMORY), ("error_file_invalid", ERROR_FILE_INVALID),
    ];
    let mut out = String::from(
        "// Written by the tester.\n#pragma once\n#include <cstdint>\n\nnamespace tester_files {\n",
    );
    for (k, v) in consts {
        out.push_str(&format!("inline constexpr uint32_t {k} = {v:#x};\n"));
    }
    out.push_str("}\n");
    out
}

/// Code that looks up the file named by the string at `name_reg`: eax its record, or 0. It keeps
/// every register but eax, ecx, edx and the flags.
pub fn find_file(name_reg: &str) -> Vec<String> {
    l(&[
        "push ebx", &format!("mov eax, dword ptr [{FS_PTR:#x}]"), &format!("mov ecx, {NFILES}"),
        "40:", &format!("cmp dword ptr [eax+{F_ATTR}], 0"), "je 42f", "xor edx, edx",
        "41:", &format!("mov bl, byte ptr [{name_reg}+edx]"), "cmp bl, byte ptr [eax+edx]", "jne 42f", "test bl, bl",
        "je 43f", "inc edx", &format!("cmp edx, {NAME_CAPACITY}"), "jb 41b",
        "42:", &format!("add eax, {FILE_SIZE}"), "dec ecx", "jnz 40b", "xor eax, eax", "43:", "pop ebx",
    ])
}

/// Code that copies the name at esi into a record's name at edi: its bytes and NULs to NAME_CAPACITY, as
/// Windows keeps a name, so that the bytes past the NUL of the string it is given, which nothing
/// reads, are not the file system's. Keeps all but eax, ecx and the flags.
pub fn copy_name() -> Vec<String> {
    l(&[
        "push esi", "push edi", &format!("mov ecx, {NAME_CAPACITY}"),
        "72:", "mov al, byte ptr [esi]", "mov byte ptr [edi], al", "inc edi", "test al, al", "jz 73f", "inc esi",
        "73:", "dec ecx", "jnz 72b", "pop edi", "pop esi",
    ])
}

/// eax a record that holds no file, or 0; keeps all but eax, ecx, flags.
pub fn free_file() -> Vec<String> {
    l(&[
        &format!("mov eax, dword ptr [{FS_PTR:#x}]"), &format!("mov ecx, {NFILES}"),
        "44:", &format!("cmp dword ptr [eax+{F_ATTR}], 0"), "je 45f", &format!("add eax, {FILE_SIZE}"), "dec ecx",
        "jnz 44b", "xor eax, eax", "45:",
    ])
}

/// The handle record of the handle in eax, in eax: 0 if it is not one, or not of `kind` (0: any kind
/// but free). Keeps all but eax, flags.
pub fn handle_record(kind: i64) -> Vec<String> {
    let check = if kind != 0 {
        l(&[&format!("cmp dword ptr [eax+{H_KIND}], {kind}"), "je 47f"])
    } else {
        l(&[&format!("cmp dword ptr [eax+{H_KIND}], 0"), "jne 47f"])
    };
    // Tests without the file system have none (FS_PTR is 0).
    cat(&[
        &l(&[
            &format!("cmp dword ptr [{FS_PTR:#x}], 0"), "je 46f", &format!("sub eax, {HANDLE_BASE:#x}"),
            &format!("cmp eax, {NHANDLES}"), "jae 46f", &format!("imul eax, eax, {HANDLE_SIZE}"),
            &format!("add eax, dword ptr [{FS_PTR:#x}]"), &format!("add eax, {FS_HANDLES}"),
        ]),
        &check,
        &l(&["46:", "xor eax, eax", "47:"]),
    ])
}

/// Code that goes on if the handle at [esp+4] is a file mapping's (where a file's bytes are), and
/// jumps to `other` if not. Keeps all but eax, ecx, edx and the flags.
pub fn mapping_handle(other: &str) -> Vec<String> {
    l(&[
        "mov eax, dword ptr [esp+4]", &format!("mov edx, dword ptr [{FS_PTR:#x}]"), "test edx, edx",
        &format!("jz {other}"), "test eax, eax", &format!("jz {other}"), &format!("mov ecx, {NFILES}"),
        "53:", &format!("cmp eax, dword ptr [edx+{F_DATA}]"), "je 54f", &format!("add edx, {FILE_SIZE}"), "dec ecx",
        "jnz 53b", &format!("jmp {other}"), "54:",
    ])
}

/// Code that leaves in ecx the length of the string at `reg`; keeps all but ecx, edi, eax and the flags.
pub fn string_length(reg: &str) -> Vec<String> {
    l(&[&format!("mov edi, {reg}"), "or ecx, -1", "xor eax, eax", "repne scasb", "not ecx", "dec ecx"])
}

fn profile_fold(r: &str, done: i64) -> Vec<String> {
    l(&[
        &format!("cmp {r}, 0x41"), &format!("jb {done}f"), &format!("cmp {r}, 0x5a"), &format!("ja {done}f"),
        &format!("add {r}, 0x20"), &format!("{done}:"),
    ])
}

/// Code that leaves in edx the profile table's entry whose key is the string at the dword `key` (an
/// esp-relative operand, read before it pushes nothing), compared without ASCII case, or 0. Keeps all
/// but eax, ecx, edx, ebx, edi and the flags.
pub fn profile_entry(key: &str) -> Vec<String> {
    cat(&[
        &l(&[
            &format!("mov edi, dword ptr {key}"), &format!("mov edx, dword ptr [{FS_PTR:#x}]"),
            &format!("add edx, {FS_PROFILE}"), &format!("mov ebx, {NPROFILE}"),
            "55:", "cmp byte ptr [edx], 0", "je 57f", "xor ecx, ecx",
            "56:", "mov al, byte ptr [edi+ecx]", "mov ah, byte ptr [edx+ecx]",
        ]),
        &profile_fold("al", 58),
        &profile_fold("ah", 59),
        &l(&[
            "cmp al, ah", "jne 57f", "test al, al", "je 54f", "inc ecx", &format!("cmp ecx, {PROFILE_KEY}"), "jb 56b",
            "57:", &format!("add edx, {PROFILE_ENTRY}"), "dec ebx", "jnz 55b", "xor edx, edx", "54:",
        ]),
    ])
}

/// eax a free handle record, or 0, and ecx its index; keeps all but eax, ecx and the flags.
pub fn free_handle() -> Vec<String> {
    l(&[
        &format!("mov eax, dword ptr [{FS_PTR:#x}]"), &format!("add eax, {FS_HANDLES}"), "xor ecx, ecx",
        "48:", &format!("cmp dword ptr [eax+{H_KIND}], 0"), "je 49f", &format!("add eax, {HANDLE_SIZE}"), "inc ecx",
        &format!("cmp ecx, {NHANDLES}"), "jb 48b", "xor eax, eax", "49:",
    ])
}

/// Code that frees the search's handle record at `reg`: its kind, its next match and its pattern
/// cleared, so that a search left behind holds nothing, as the platform's find (tests/platform/file.cpp)
/// leaves it and the hand-written search path's test of a file's attributes, which makes none, leaves
/// its record: the game reads nothing of a closed search. Keeps all but the flags.
pub fn free_search(reg: &str) -> Vec<String> {
    let mut out = l(&[&format!("mov dword ptr [{reg}+{H_KIND}], 0"), &format!("mov dword ptr [{reg}+{H_NEXT}], 0")]);
    for k in (H_PATTERN..HANDLE_SIZE).step_by(4) {
        out.push(format!("mov dword ptr [{reg}+{k}], 0"));
    }
    out
}

/// Code that checks the name at esi for a file record (1 to 15 bytes): else to `fail` with the error in
/// ecx. Keeps all but ecx and the flags.
pub fn name_length(fail: &str) -> Vec<String> {
    l(&[
        "xor ecx, ecx", "50:", "cmp byte ptr [esi+ecx], 0", "je 51f", "inc ecx", &format!("cmp ecx, {NAME_CAPACITY}"),
        "jb 50b", &format!("mov ecx, {ERROR_INVALID_NAME}"), &format!("jmp {fail}"), "51:", "test ecx, ecx", "jnz 52f",
        &format!("mov ecx, {ERROR_PATH_NOT_FOUND}"), &format!("jmp {fail}"), "52:",
    ])
}

/// Code that looks for the next file whose name the pattern of the search handle record at ebx matches,
/// from its next index: if one does, it fills the WIN32_FIND_DATAA at edi, moves the index past it and
/// goes on at 60f with eax 1; if none, at 61f. A '*' matches any bytes, a '?' any one byte (as the C
/// runtime's patterns use them; Windows' quirks with dots are not kept). Keeps ebx, edi and ebp.
pub fn find_match() -> Vec<String> {
    let mut out = l(&[
        "push esi",
        "62:", &format!("mov eax, dword ptr [ebx+{H_NEXT}]"), &format!("cmp eax, {NFILES}"), "jae 69f",
        &format!("inc dword ptr [ebx+{H_NEXT}]"),
        &format!("imul eax, eax, {FILE_SIZE}"), &format!("add eax, dword ptr [{FS_PTR:#x}]"),
        &format!("cmp dword ptr [eax+{F_ATTR}], 0"),
        "je 62b",
        // The match: esi the pattern, ecx the name, with the last star's places in the stack.
        "push eax", "push edi", "push ebx", &format!("lea esi, [ebx+{H_PATTERN}]"), "mov edi, eax", "xor ebx, ebx",
        "63:", "mov al, byte ptr [edi]", "mov dl, byte ptr [esi]", "cmp dl, 0x2a", "je 64f", "test al, al", "jz 66f",
        "cmp dl, 0x3f", "je 65f", "cmp dl, al", "jne 67f",
        "65:", "inc esi", "inc edi", "jmp 63b",
        "64:", "inc esi", "mov ebx, esi", "mov ecx, edi", "jmp 63b",
        "67:", "test ebx, ebx", "jz 68f", "inc ecx", "mov edi, ecx", "mov esi, ebx", "jmp 63b",
        "66:", "test dl, dl", "jnz 68f", "pop ebx", "pop edi", "pop eax", "jmp 70f",
        "68:", "pop ebx", "pop edi", "pop eax", "jmp 62b",
        "69:", "pop esi", "jmp 61f",
        // The find data.
        "70:", &format!("mov ecx, dword ptr [eax+{F_ATTR}]"), &format!("mov dword ptr [edi+{FD_ATTR}], ecx"),
    ]);
    for (src, dst) in [(F_CTIME, FD_CTIME), (F_ATIME, FD_ATIME), (F_MTIME, FD_MTIME)] {
        for half in [0, 4] {
            out.push(format!("mov ecx, dword ptr [eax+{}]", src + half));
            out.push(format!("mov dword ptr [edi+{}], ecx", dst + half));
        }
    }
    out.extend(l(&[
        &format!("mov ecx, dword ptr [eax+{F_SIZE_HIGH}]"), &format!("mov dword ptr [edi+{FD_SIZE_HIGH}], ecx"),
        &format!("mov ecx, dword ptr [eax+{F_SIZE}]"), &format!("mov dword ptr [edi+{FD_SIZE}], ecx"),
        &format!("mov byte ptr [edi+{FD_ALT_NAME}], 0"), "push edi", "mov esi, eax", &format!("add edi, {FD_NAME}"),
        &format!("mov ecx, {NAME_CAPACITY}"), "rep movsb", "pop edi", "pop esi", "mov eax, 1", "jmp 60f",
    ]));
    out
}

/// Code that counts a read or write down and jumps to `fail` with the error in ecx when it runs out. Keeps
/// all but ecx, edx and the flags.
pub fn countdown(fail: &str) -> Vec<String> {
    l(&[
        &format!("mov edx, dword ptr [{FS_PTR:#x}]"), &format!("cmp dword ptr [edx+{FS_FAIL}], 0"), "je 39f",
        &format!("dec dword ptr [edx+{FS_FAIL}]"), "jnz 39f", &format!("mov ecx, dword ptr [edx+{FS_FAIL_ERROR}]"),
        &format!("jmp {fail}"), "39:",
    ])
}

/// The stubs' bodies by import name, with their stack arguments: `last` is the stubs' last error, `result`
/// the code that takes the next result of the queue (RESULT).
pub fn stub_bodies(last: i64, result: &[String]) -> OrdMap<&'static str, (Vec<String>, i64)> {
    let err = |code: &str| format!("mov dword ptr [{last:#x}], {code}");
    let mut out = OrdMap::default();
    // After the three pushes CreateFileA's arguments are at esp+16.
    let (name, access, disposition) = ("[esp+16]", "[esp+20]", "[esp+32]");
    // An existing file.
    // None: created, unless the disposition only opens.
    // Open it.
    out.insert("CreateFileA", (cat(&[&l(&["push ebx", "push esi", "push edi", &format!("mov esi, dword ptr {name}")]),
        &find_file("esi"), &l(&["mov ebx, eax", &format!("mov edx, dword ptr {disposition}"), "test ebx, ebx",
        "jz 20f", &format!("cmp edx, {CREATE_NEW}"), "jne 21f", &format!("mov ecx, {ERROR_FILE_EXISTS}"), "jmp 29f",
        "21:", &format!("test byte ptr [ebx+{F_ATTR}], {ATTR_DIRECTORY}"), "jz 22f",
        &format!("mov ecx, {ERROR_ACCESS_DENIED}"), "jmp 29f", "22:",
        &format!("test dword ptr {access}, {GENERIC_WRITE:#x}"), "jz 23f",
        &format!("test byte ptr [ebx+{F_ATTR}], {ATTR_READONLY}"), "jz 23f",
        &format!("mov ecx, {ERROR_ACCESS_DENIED}"), "jmp 29f", "23:", &format!("cmp edx, {CREATE_ALWAYS}"), "je 24f",
        &format!("cmp edx, {TRUNCATE_EXISTING}"), "jne 26f", "24:", &format!("mov dword ptr [ebx+{F_SIZE}], 0"),
        "jmp 26f", "20:", &format!("cmp edx, {OPEN_EXISTING}"), "je 25f", &format!("cmp edx, {TRUNCATE_EXISTING}"),
        "je 25f", &format!("cmp edx, {CREATE_NEW}"), "jb 27f", &format!("cmp edx, {TRUNCATE_EXISTING}"), "ja 27f",
        "xor ecx, ecx", "30:", "cmp byte ptr [esi+ecx], 0", "je 31f", "inc ecx", &format!("cmp ecx, {NAME_CAPACITY}"),
        "jb 30b", &format!("mov ecx, {ERROR_INVALID_NAME}"), "jmp 29f", "31:", "test ecx, ecx", "jnz 32f",
        &format!("mov ecx, {ERROR_PATH_NOT_FOUND}"), "jmp 29f", "32:"]), &free_file(), &l(&["test eax, eax",
        "jnz 33f", &format!("mov ecx, {ERROR_DISK_FULL}"), "jmp 29f", "33:", "mov ebx, eax", "mov edi, ebx"]),
        &copy_name(), &l(&[&format!("mov dword ptr [ebx+{F_ATTR}], {ATTR_NORMAL}"),
        &format!("mov dword ptr [ebx+{F_SIZE}], 0"), &format!("mov dword ptr [ebx+{F_TYPE}], {TYPE_DISK}"), "26:"]),
        &free_handle(), &l(&["test eax, eax", "jnz 34f", &format!("mov ecx, {ERROR_TOO_MANY_OPEN_FILES}"), "jmp 29f",
        "34:", &format!("mov dword ptr [eax+{H_FILE}], ebx"), &format!("mov dword ptr [eax+{H_POS}], 0"),
        &format!("mov edx, dword ptr {access}"), &format!("and edx, {:#x}", GENERIC_READ | GENERIC_WRITE),
        &format!("mov dword ptr [eax+{H_ACCESS}], edx"), &format!("mov dword ptr [eax+{H_KIND}], 1"),
        &format!("lea eax, [ecx+{HANDLE_BASE:#x}]"), &err("0"), "jmp 28f", "25:",
        &format!("mov ecx, {ERROR_FILE_NOT_FOUND}"), "jmp 29f", "27:", &format!("mov ecx, {ERROR_INVALID_PARAMETER}"),
        "29:", &format!("mov dword ptr [{last:#x}], ecx"), "or eax, -1", "28:", "pop edi", "pop esi", "pop ebx",
        "ret 28"])]), 7));
    // ReadFile(handle, buffer, count, read, overlapped), from esp+16.
    out.insert("ReadFile", (cat(&[&l(&["push ebx", "push esi", "push edi", "mov eax, dword ptr [esp+16]"]),
        &handle_record(1), &l(&["test eax, eax", "jz 20f", "mov ebx, eax"]), &countdown("23f"),
        &l(&[&format!("test dword ptr [ebx+{H_ACCESS}], {GENERIC_READ:#x}"), "jnz 22f",
        &format!("mov ecx, {ERROR_ACCESS_DENIED}"), "jmp 23f", "22:", &format!("mov esi, dword ptr [ebx+{H_FILE}]"),
        &format!("mov ecx, dword ptr [esi+{F_SIZE}]"), &format!("sub ecx, dword ptr [ebx+{H_POS}]"), "jg 24f",
        "xor ecx, ecx", "24:", "cmp ecx, dword ptr [esp+24]", "jbe 25f", "mov ecx, dword ptr [esp+24]", "25:",
        "mov edx, dword ptr [esp+28]", "mov dword ptr [edx], ecx", "mov edi, dword ptr [esp+20]",
        &format!("mov esi, dword ptr [esi+{F_DATA}]"), &format!("add esi, dword ptr [ebx+{H_POS}]"),
        &format!("add dword ptr [ebx+{H_POS}], ecx"), "rep movsb", "mov eax, 1", "jmp 26f", "20:",
        &format!("mov ecx, {ERROR_INVALID_HANDLE}"), "23:", &format!("mov dword ptr [{last:#x}], ecx"),
        "mov edx, dword ptr [esp+28]", "mov dword ptr [edx], 0", "xor eax, eax", "26:", "pop edi", "pop esi",
        "pop ebx", "ret 20"])]), 5));
    // WriteFile(handle, buffer, count, written, overlapped), from esp+16. A
    // write past the end fills the gap with zeros; one past the capacity
    // writes what fits and fails as a full disk.
    // The size grows to the end of what was written, never past the
    // capacity (a write from past it writes nothing).
    out.insert("WriteFile", (cat(&[&l(&["push ebx", "push esi", "push edi", "mov eax, dword ptr [esp+16]"]),
        &handle_record(1), &l(&["test eax, eax", "jz 20f", "mov ebx, eax"]), &countdown("23f"),
        &l(&[&format!("test dword ptr [ebx+{H_ACCESS}], {GENERIC_WRITE:#x}"), "jnz 22f",
        &format!("mov ecx, {ERROR_ACCESS_DENIED}"), "jmp 23f", "22:", &format!("mov esi, dword ptr [ebx+{H_FILE}]"),
        &format!("mov ecx, dword ptr [ebx+{H_POS}]"), &format!("cmp ecx, dword ptr [esi+{F_CAP}]"), "jbe 24f",
        &format!("mov ecx, dword ptr [esi+{F_CAP}]"), "24:", &format!("mov edx, dword ptr [esi+{F_SIZE}]"),
        "cmp ecx, edx", "jbe 25f", "push ecx", &format!("mov edi, dword ptr [esi+{F_DATA}]"), "add edi, edx",
        "sub ecx, edx", "xor eax, eax", "rep stosb", "pop ecx", &format!("mov dword ptr [esi+{F_SIZE}], ecx"), "25:",
        &format!("mov ecx, dword ptr [esi+{F_CAP}]"), &format!("sub ecx, dword ptr [ebx+{H_POS}]"), "ja 26f",
        "xor ecx, ecx", "26:", "cmp ecx, dword ptr [esp+24]", "jbe 27f", "mov ecx, dword ptr [esp+24]", "27:",
        "mov edx, dword ptr [esp+28]", "mov dword ptr [edx], ecx", "push ecx", "push esi",
        &format!("mov edi, dword ptr [esi+{F_DATA}]"), &format!("add edi, dword ptr [ebx+{H_POS}]"),
        "mov esi, dword ptr [esp+28]", "rep movsb", "pop esi", "pop ecx",
        &format!("add dword ptr [ebx+{H_POS}], ecx"), &format!("mov eax, dword ptr [ebx+{H_POS}]"),
        &format!("cmp eax, dword ptr [esi+{F_CAP}]"), "ja 28f", &format!("cmp eax, dword ptr [esi+{F_SIZE}]"),
        "jbe 28f", &format!("mov dword ptr [esi+{F_SIZE}], eax"), "28:", "mov eax, 1", "cmp ecx, dword ptr [esp+24]",
        "je 30f", &format!("mov ecx, {ERROR_DISK_FULL}"), &format!("mov dword ptr [{last:#x}], ecx"), "xor eax, eax",
        "jmp 30f", "20:", &format!("mov ecx, {ERROR_INVALID_HANDLE}"), "23:",
        &format!("mov dword ptr [{last:#x}], ecx"), "mov edx, dword ptr [esp+28]", "mov dword ptr [edx], 0",
        "xor eax, eax", "30:", "pop edi", "pop esi", "pop ebx", "ret 20"])]), 5));
    // SetFilePointer(handle, low, high, method): the C runtime passes no high
    // dword, so positions are those of 31 bits.
    out.insert("SetFilePointer", (cat(&[&l(&["mov eax, dword ptr [esp+4]"]), &handle_record(1), &l(&["test eax, eax",
        "jnz 20f", &err(&ERROR_INVALID_HANDLE.to_string()), "or eax, -1", "ret 16", "20:", "push ebx", "mov ebx, eax",
        "mov ecx, dword ptr [esp+20]", "xor eax, eax", "cmp ecx, 1", "jb 21f",
        &format!("mov eax, dword ptr [ebx+{H_POS}]"), "je 21f", &format!("mov eax, dword ptr [ebx+{H_FILE}]"),
        &format!("mov eax, dword ptr [eax+{F_SIZE}]"), "cmp ecx, 2", "je 21f",
        &format!("mov ecx, {ERROR_INVALID_PARAMETER}"), "jmp 23f", "21:", "add eax, dword ptr [esp+12]", "js 22f",
        &format!("mov dword ptr [ebx+{H_POS}], eax"), &err("0"), "jmp 24f", "22:",
        &format!("mov ecx, {ERROR_NEGATIVE_SEEK}"), "23:", &format!("mov dword ptr [{last:#x}], ecx"), "or eax, -1",
        "24:", "pop ebx", "ret 16"])]), 4));
    // CloseHandle(handle): a file's or a search's, or a mapping's, which
    // CreateFileMappingA makes of its file's bytes (below).
    out.insert("CloseHandle", (cat(&[&mapping_handle("21f"), &l(&["mov eax, 1", "ret 4", "21:",
        "mov eax, dword ptr [esp+4]"]), &handle_record(1), &l(&["test eax, eax", "jnz 20f",
        &err(&ERROR_INVALID_HANDLE.to_string()), "ret 4", "20:", &format!("mov dword ptr [eax+{H_KIND}], 0"),
        "mov eax, 1", "ret 4"])]), 1));
    // CreateFileMappingA(handle, security, protect, high, low, name): where its
    // file's bytes are, which MapViewOfFile gives as the view (as the
    // platform's mapped file keeps its view for the mapping), unless the
    // file is empty or the file system says it fails.
    out.insert("CreateFileMappingA", (cat(&[&l(&["mov eax, dword ptr [esp+4]"]), &handle_record(1),
        &l(&["test eax, eax", "jnz 20f", &err(&ERROR_INVALID_HANDLE.to_string()), "ret 24", "20:",
        &format!("mov edx, dword ptr [{FS_PTR:#x}]"), &format!("cmp dword ptr [edx+{FS_MAP_FAIL}], 0"), "je 21f",
        &err(&ERROR_NOT_ENOUGH_MEMORY.to_string()), "xor eax, eax", "ret 24", "21:",
        &format!("mov eax, dword ptr [eax+{H_FILE}]"), &format!("cmp dword ptr [eax+{F_SIZE}], 0"), "jne 22f",
        &err(&ERROR_FILE_INVALID.to_string()), "xor eax, eax", "ret 24", "22:",
        &format!("mov eax, dword ptr [eax+{F_DATA}]"), "ret 24"])]), 6));
    // MapViewOfFile(mapping, access, high, low, bytes): the file's bytes where
    // the file system keeps them, unless it says the view fails.
    out.insert("MapViewOfFile", (l(&[&format!("mov edx, dword ptr [{FS_PTR:#x}]"), "xor eax, eax",
        &format!("cmp dword ptr [edx+{FS_VIEW_FAIL}], eax"), "jne 20f", "mov eax, dword ptr [esp+4]", "ret 20", "20:",
        &err(&ERROR_NOT_ENOUGH_MEMORY.to_string()), "ret 20"]), 5));
    out.insert("UnmapViewOfFile", (l(&["mov eax, 1", "ret 4"]), 1));
    // GetPrivateProfileStringA(section, key, default, buffer, size, file): the
    // key's value in the table, its key compared without ASCII case, or the
    // default without the spaces at its end, cut to the buffer's size less
    // one with a NUL after; the bytes copied. From esp+16 after the pushes.
    out.insert("GetPrivateProfileStringA", (cat(&[&l(&["push ebx", "push esi", "push edi"]),
        &profile_entry("[esp+20]"), &l(&["test edx, edx", "jz 30f", &format!("lea esi, [edx+{PROFILE_KEY}]")]),
        &string_length("esi"), &l(&["jmp 31f", "30:", "mov esi, dword ptr [esp+24]"]), &string_length("esi"),
        &l(&["32:", "test ecx, ecx", "jz 31f", "cmp byte ptr [esi+ecx-1], 0x20", "jne 31f", "dec ecx", "jmp 32b",
        "31:", "mov edx, dword ptr [esp+32]", "xor eax, eax", "test edx, edx", "jz 34f", "dec edx", "cmp ecx, edx",
        "jbe 33f", "mov ecx, edx", "33:", "mov eax, ecx", "mov edi, dword ptr [esp+28]", "rep movsb",
        "mov byte ptr [edi], 0", "34:", "pop edi", "pop esi", "pop ebx", "ret 24"])]), 6));
    // WritePrivateProfileStringA(section, key, value, file): the key's entry,
    // or a free one, given the value; 0 for a key or a value too long for an
    // entry, or no entry free.
    out.insert("WritePrivateProfileStringA", (cat(&[&l(&["push ebx", "push esi", "push edi",
        "mov esi, dword ptr [esp+20]"]), &string_length("esi"), &l(&[&format!("cmp ecx, {PROFILE_KEY}"), "jae 39f",
        "mov esi, dword ptr [esp+24]"]), &string_length("esi"), &l(&[&format!("cmp ecx, {PROFILE_VALUE}"),
        "jae 39f"]), &profile_entry("[esp+20]"), &l(&["test edx, edx", "jnz 36f",
        &format!("mov edx, dword ptr [{FS_PTR:#x}]"), &format!("add edx, {FS_PROFILE}"),
        &format!("mov ebx, {NPROFILE}"), "35:", "cmp byte ptr [edx], 0", "je 37f",
        &format!("add edx, {PROFILE_ENTRY}"), "dec ebx", "jnz 35b", "jmp 39f", "37:", "mov esi, dword ptr [esp+20]"]),
        &string_length("esi"), &l(&["inc ecx", "mov edi, edx", "rep movsb", "36:", "mov esi, dword ptr [esp+24]"]),
        &string_length("esi"), &l(&["inc ecx", &format!("lea edi, [edx+{PROFILE_KEY}]"), "rep movsb", "mov eax, 1",
        "jmp 38f", "39:", "xor eax, eax", "38:", "pop edi", "pop esi", "pop ebx", "ret 16"])]), 4));
    // GetFileSize(handle, &high): the size's low dword, as the seeks have it.
    out.insert("GetFileSize", (cat(&[&l(&["mov eax, dword ptr [esp+4]"]), &handle_record(1), &l(&["test eax, eax",
        "jnz 20f", &err(&ERROR_INVALID_HANDLE.to_string()), "or eax, -1", "ret 8", "20:",
        "mov ecx, dword ptr [esp+8]", "test ecx, ecx", "jz 21f", "mov dword ptr [ecx], 0", "21:",
        &format!("mov eax, dword ptr [eax+{H_FILE}]"), &format!("mov eax, dword ptr [eax+{F_SIZE}]"), "ret 8"])]),
        2));
    // A file's type; any other handle (the standard ones _ioinit asks about)
    // gets the queue's.
    out.insert("GetFileType", (cat(&[&l(&["mov eax, dword ptr [esp+4]"]), &handle_record(1), &l(&["test eax, eax",
        "jz 20f", &format!("mov eax, dword ptr [eax+{H_FILE}]"), &format!("mov eax, dword ptr [eax+{F_TYPE}]"),
        "ret 4", "20:"]), result, &l(&["ret 4"])]), 1));
    out.insert("FlushFileBuffers", (cat(&[&l(&["mov eax, dword ptr [esp+4]"]), &handle_record(1),
        &l(&["test eax, eax", "jnz 20f", &err(&ERROR_INVALID_HANDLE.to_string()), "ret 4", "20:", "mov eax, 1",
        "ret 4"])]), 1));
    // The end of the file at the position, the gap filled with zeros.
    out.insert("SetEndOfFile", (cat(&[&l(&["push ebx", "push esi", "push edi", "mov eax, dword ptr [esp+16]"]),
        &handle_record(1), &l(&["test eax, eax", "jnz 20f", &format!("mov ecx, {ERROR_INVALID_HANDLE}"), "jmp 23f",
        "20:", "mov ebx, eax", &format!("test dword ptr [ebx+{H_ACCESS}], {GENERIC_WRITE:#x}"), "jnz 21f",
        &format!("mov ecx, {ERROR_ACCESS_DENIED}"), "jmp 23f", "21:", &format!("mov esi, dword ptr [ebx+{H_FILE}]"),
        &format!("mov ecx, dword ptr [ebx+{H_POS}]"), &format!("cmp ecx, dword ptr [esi+{F_CAP}]"), "jbe 22f",
        &format!("mov ecx, {ERROR_DISK_FULL}"), "jmp 23f", "22:", &format!("mov edx, dword ptr [esi+{F_SIZE}]"),
        "cmp ecx, edx", "jbe 24f", &format!("mov edi, dword ptr [esi+{F_DATA}]"), "add edi, edx", "sub ecx, edx",
        "xor eax, eax", "rep stosb", &format!("mov ecx, dword ptr [ebx+{H_POS}]"), "24:",
        &format!("mov dword ptr [esi+{F_SIZE}], ecx"), "mov eax, 1", "jmp 25f", "23:",
        &format!("mov dword ptr [{last:#x}], ecx"), "xor eax, eax", "25:", "pop edi", "pop esi", "pop ebx",
        "ret 4"])]), 1));
    // DeleteFileA(name): not a directory.
    out.insert("DeleteFileA", (cat(&[&l(&["push esi", "mov esi, dword ptr [esp+8]"]), &find_file("esi"),
        &l(&["test eax, eax", "jnz 20f", &format!("mov ecx, {ERROR_FILE_NOT_FOUND}"), "jmp 23f", "20:",
        &format!("test byte ptr [eax+{F_ATTR}], {ATTR_DIRECTORY}"), "jz 21f",
        &format!("mov ecx, {ERROR_ACCESS_DENIED}"), "jmp 23f", "21:", &format!("mov dword ptr [eax+{F_ATTR}], 0"),
        "mov eax, 1", "jmp 25f", "23:", &format!("mov dword ptr [{last:#x}], ecx"), "xor eax, eax", "25:", "pop esi",
        "ret 4"])]), 1));
    out.insert("GetFileAttributesA", (cat(&[&l(&["push esi", "mov esi, dword ptr [esp+8]"]), &find_file("esi"),
        &l(&["test eax, eax", "jz 20f", &format!("mov eax, dword ptr [eax+{F_ATTR}]"), "pop esi", "ret 4", "20:",
        &err(&ERROR_FILE_NOT_FOUND.to_string()), "or eax, -1", "pop esi", "ret 4"])]), 1));
    // The console's standard handles, which only a console program sets.
    out.insert("SetStdHandle", (cat(&[result, &l(&["ret 8"])]), 2));
    // SetFileAttributesA(name, attributes) does nothing, as the HLE's.
    out.insert("SetFileAttributesA", (l(&["mov eax, 1", "ret 8"]), 2));
    // CreateDirectoryA(name, security).
    out.insert("CreateDirectoryA", (cat(&[&l(&["push ebx", "push esi", "push edi", "mov esi, dword ptr [esp+16]"]),
        &find_file("esi"), &l(&["test eax, eax", "jz 20f", &format!("mov ecx, {ERROR_ALREADY_EXISTS}"), "jmp 29f",
        "20:"]), &name_length("29f"), &free_file(), &l(&["test eax, eax", "jnz 21f",
        &format!("mov ecx, {ERROR_DISK_FULL}"), "jmp 29f", "21:", "mov edi, eax", "mov ebx, eax"]), &copy_name(),
        &l(&[&format!("mov dword ptr [ebx+{F_ATTR}], {ATTR_DIRECTORY}"), &format!("mov dword ptr [ebx+{F_SIZE}], 0"),
        "mov eax, 1", "jmp 28f", "29:", &format!("mov dword ptr [{last:#x}], ecx"), "xor eax, eax", "28:", "pop edi",
        "pop esi", "pop ebx", "ret 8"])]), 2));
    // MoveFileA(old, new): not onto a name that is there.
    out.insert("MoveFileA", (cat(&[&l(&["push ebx", "push esi", "push edi", "mov esi, dword ptr [esp+16]"]),
        &find_file("esi"), &l(&["test eax, eax", "jnz 20f", &format!("mov ecx, {ERROR_FILE_NOT_FOUND}"), "jmp 29f",
        "20:", "mov ebx, eax", "mov esi, dword ptr [esp+20]"]), &find_file("esi"), &l(&["test eax, eax", "jz 21f",
        &format!("mov ecx, {ERROR_ALREADY_EXISTS}"), "jmp 29f", "21:"]), &name_length("29f"), &l(&["mov edi, ebx"]),
        &copy_name(), &l(&["mov eax, 1", "jmp 28f", "29:", &format!("mov dword ptr [{last:#x}], ecx"), "xor eax, eax",
        "28:", "pop edi", "pop esi", "pop ebx", "ret 8"])]), 2));
    // FindFirstFileA(pattern, data): the pattern's last component, against
    // the names (the file system has no directories of its own).
    out.insert("FindFirstFileA", (cat(&[&l(&["push ebx", "push esi", "push edi", "mov esi, dword ptr [esp+16]",
        "mov edi, dword ptr [esp+20]", "mov eax, esi", "20:", "mov cl, byte ptr [eax]", "inc eax", "test cl, cl",
        "jz 21f", "cmp cl, 0x5c", "jne 20b", "mov esi, eax", "jmp 20b", "21:"]), &name_length("29f"), &free_handle(),
        &l(&["test eax, eax", "jnz 22f", &format!("mov ecx, {ERROR_TOO_MANY_OPEN_FILES}"), "jmp 29f", "22:",
        "mov ebx, eax", "push ecx", "push edi", &format!("lea edi, [ebx+{H_PATTERN}]")]), &copy_name(),
        &l(&["pop edi", &format!("mov dword ptr [ebx+{H_KIND}], 2"), &format!("mov dword ptr [ebx+{H_NEXT}], 0")]),
        &find_match(), &l(&["61:", "pop ecx"]), &free_search("ebx"), &l(&[
        &format!("mov ecx, {ERROR_FILE_NOT_FOUND}"), "jmp 29f", "60:", "pop ecx",
        &format!("lea eax, [ecx+{HANDLE_BASE:#x}]"), &err("0"), "jmp 28f", "29:",
        &format!("mov dword ptr [{last:#x}], ecx"), "or eax, -1", "28:", "pop edi", "pop esi", "pop ebx", "ret 8"])]),
        2));
    out.insert("FindNextFileA", (cat(&[&l(&["push ebx", "push esi", "push edi", "mov eax, dword ptr [esp+16]"]),
        &handle_record(2), &l(&["test eax, eax", "jnz 20f", &format!("mov ecx, {ERROR_INVALID_HANDLE}"), "jmp 29f",
        "20:", "mov ebx, eax", "mov edi, dword ptr [esp+20]"]), &find_match(), &l(&["61:",
        &format!("mov ecx, {ERROR_NO_MORE_FILES}"), "jmp 29f", "60:", "jmp 28f", "29:",
        &format!("mov dword ptr [{last:#x}], ecx"), "xor eax, eax", "28:", "pop edi", "pop esi", "pop ebx",
        "ret 8"])]), 2));
    out.insert("FindClose", (cat(&[&l(&["mov eax, dword ptr [esp+4]"]), &handle_record(2), &l(&["test eax, eax",
        "jnz 20f", &err(&ERROR_INVALID_HANDLE.to_string()), "ret 4", "20:"]), &free_search("eax"),
        &l(&["mov eax, 1", "ret 4"])]), 1));
    // FileTimeToLocalFileTime(utc, local): less the bias, which is the time
    // zone's now, whatever the date (as Windows').
    out.insert("FileTimeToLocalFileTime", (l(&["push esi", "push edi", "mov esi, dword ptr [esp+12]",
        "mov edi, dword ptr [esp+16]", &format!("mov edx, dword ptr [{FS_PTR:#x}]"), "mov eax, dword ptr [esi]",
        "mov ecx, dword ptr [esi+4]", &format!("sub eax, dword ptr [edx+{FS_BIAS}]"),
        &format!("sbb ecx, dword ptr [edx+{}]", FS_BIAS + 4), "mov dword ptr [edi], eax",
        "mov dword ptr [edi+4], ecx", "mov eax, 1", "pop edi", "pop esi", "ret 8"]), 2));
    // FileTimeToSystemTime(time, system): from the table; a time not in it is
    // one Windows refuses (from 2^63 on, which the states do not leave out
    // of the table otherwise), without a last error, as the platform has
    // none.
    out.insert("FileTimeToSystemTime", (l(&["push esi", "push edi", "mov esi, dword ptr [esp+12]",
        &format!("mov edx, dword ptr [{FS_PTR:#x}]"), &format!("add edx, {FS_TIMES}"), &format!("mov ecx, {NTIMES}"),
        "20:", "mov eax, dword ptr [esi]", "cmp eax, dword ptr [edx]", "jne 21f", "mov eax, dword ptr [esi+4]",
        "cmp eax, dword ptr [edx+4]", "jne 21f", "test eax, eax", "js 21f", "lea esi, [edx+8]",
        "mov edi, dword ptr [esp+16]", "mov ecx, 4", "rep movsd", "mov eax, 1", "jmp 22f", "21:",
        &format!("add edx, {TIME_ENTRY}"), "dec ecx", "jnz 20b", "xor eax, eax", "22:", "pop edi", "pop esi",
        "ret 8"]), 2));
    for (name, at) in [("GetSystemTime", FS_NOW), ("GetLocalTime", FS_NOW_LOCAL)] {
        out.insert(name, (l(&["push esi", "push edi", &format!("mov esi, dword ptr [{FS_PTR:#x}]"), &format!("add esi, {at}"),
            "mov edi, dword ptr [esp+12]", "mov ecx, 4", "rep movsd", "pop edi", "pop esi", "ret 4"]), 1));
    }
    out.insert("GetTimeZoneInformation", (l(&["push esi", "push edi", &format!("mov esi, dword ptr [{FS_PTR:#x}]"),
        &format!("add esi, {FS_TZI}"), "mov edi, dword ptr [esp+12]", &format!("mov ecx, {}", TZI_SIZE / 4),
        "rep movsd", &format!("mov eax, dword ptr [{FS_PTR:#x}]"), &format!("mov eax, dword ptr [eax+{FS_TZ_ID}]"),
        "pop edi", "pop esi", "ret 4"]), 1));
    out
}

// The names the world's files take, and others that no file has. Some differ only in case, which the
// stubs tell apart.
pub const FILE_NAMES: [&[u8]; 12] = [
    b"a", b"b.txt", b"B.TXT", b"save.sav", b"Rules.bic", b"x y.biq", b"long name 12.ab", b"dir", b"Saves",
    b"t.tmp", b"conquests.biq", b"c",
];
pub const OTHER_NAMES: [&[u8]; 5] = [b"none", b"z.zz", b"", b"a name too long for it", b"A"];

// The C runtime's ioinfo entries and their osfile bits.
pub const IOINFO_SIZE: i64 = 0x24;
pub const IOINFO_BLOCK: i64 = 32;
pub const IOINFO_OSFILE: i64 = 4;
pub const IOINFO_PIPECH: i64 = 5;
pub const IOINFO_LOCKINIT: i64 = 8;
pub const FOPEN: i64 = 0x01;
pub const FEOFLAG: i64 = 0x02;
pub const FCRLF: i64 = 0x04;
pub const FPIPE: i64 = 0x08;
pub const FNOINHERIT: i64 = 0x10;
pub const FAPPEND: i64 = 0x20;
pub const FDEV: i64 = 0x40;
pub const FTEXT: i64 = 0x80;
pub const PIOINFO_ENTRIES: i64 = 64;
// The streams: FILE's fields, the size of a stream beyond _iob (with its lock) and the flags.
pub const FILE_STRUCT: i64 = 0x20;
pub const FILEX: i64 = 0x38;
pub const S_PTR: i64 = 0;
pub const S_CNT: i64 = 4;
pub const S_BASE: i64 = 8;
pub const S_FLAG: i64 = 0xC;
pub const S_FILE: i64 = 0x10;
pub const S_CHARBUF: i64 = 0x14;
pub const S_BUFSIZ: i64 = 0x18;
pub const S_TMPFNAME: i64 = 0x1C;
pub const IOREAD: i64 = 0x1;
pub const IOWRT: i64 = 0x2;
pub const IONBF: i64 = 0x4;
pub const IOMYBUF: i64 = 0x8;
pub const IOEOF: i64 = 0x10;
pub const IOERR: i64 = 0x20;
pub const IOSTRG: i64 = 0x40;
pub const IORW: i64 = 0x80;
pub const IOYOURBUF: i64 = 0x100;
pub const IOSETVBUF: i64 = 0x400;
pub const IOFLRTN: i64 = 0x1000;
pub const IOCTRLZ: i64 = 0x2000;
pub const IOCOMMIT: i64 = 0x4000;
pub const IOB_ENTRIES: i64 = 20;
// The C runtime's lock table: its entries, those with a critical section in its data (_mtinitlocks'), and a
// critical section's size.
pub const LOCKS: i64 = 0x30;
pub const STATIC_LOCKS: [i64; 4] = [1, 9, 13, 0x11];
pub const CRITICAL_SECTION: i64 = 0x18;
pub const BUFSIZ: i64 = 0x1000;
// The large files' capacity, beyond the C runtime's buffer.
pub const BIG_FILE: i64 = 0x1400;
// Every file's capacity in a roomy world (make_world), as a disk has room for a whole scenario's sections
// (scenario_file.rs's writer).
pub const ROOMY_CAP: i64 = 0x4000;

// The profile table's keys, and values that the preferences' atoi reads otherwise than a plain parse would
// (white space, signs, letters after the digits, numbers past 32 bits) or not at all, and that the text
// reader's field reads otherwise than atoi (a comma, its prefixes, bits past 32). The autosave reads Max
// Autosaves, the new-game setup's reader and writer the keys from Difficulty on (an array's first and last
// among them), the start-up Language.
pub const PROFILE_KEYS: [&[u8]; 15] = [
    b"KeepRes", b"Prefs Format", b"Video Mode", b"Speed", b"Last Name", b"Bits",
    b"Max Autosaves", b"Difficulty", b"Top Menu", b"Faction0", b"Preferences", b"CustomLeaderName",
    b"WorldSeedName", b"ActualCiv30", b"Language",
];

/// PROFILE_VALUES, of which two are built of repeats.
pub fn profile_values() -> Vec<Vec<u8>> {
    let long = vec![b'x'; PROFILE_VALUE as usize - 1];
    let digits = vec![b'1'; 33];
    let items: [&[u8]; 20] = [
        b"1", b"2", b"0", b"12abc", b"  -7", b"\t+5", b"4294967296", b"2147483648", b"-2147483649", b"abc",
        b"", b"-", &long, b"0x1F", b"0b1011", b"0d42", b"12,34", &digits, b" 5 ", b"0101,1",
    ];
    items.iter().map(|v| v.to_vec()).collect()
}

// The new-game setup (civ3/include/civ3/game/game.h): its size, and its texts' offsets and sizes, the custom
// names' and the seed's name's.
pub const NEW_GAME_SIZE: i64 = 0x264;
pub const NEW_GAME_TEXTS: [(i64, i64); 6] =
    [(0xe4, 0x20), (0x104, 0x18), (0x11c, 0x28), (0x144, 0x28), (0x16c, 0x28), (0x1bc, 10)];
// A world setting as the set-up's screen chooses it (0 to 3, the last random), or now and then as a preferences
// file edited by hand has it, which the new game's start clamps (main_menu_new_game).
pub const WORLD_SETTING: &[i64] = &[1, 0, 2, 3, 1, 0, 2, 3, 1, 0, 2, 3, -1, 6];
// The set-up's numbers that the preferences keep, by their places, each the default (civ3/game/prefs.cpp's keys)
// or others its screens choose; the factions' and the final civilizations' (0x10, 0x1e4) apart.
pub const NEW_GAME_NUMBERS: &[(i64, &[i64])] = &[
    (0x000, &[1, 0, 2, 3]), (0x004, &[0x0198A7FE, 0x0198A7FC, 0x01000000]), (0x008, &[0, 1, 3, 5, 7]),
    (0x00C, &[0x000481DF, 0x000481DE, 0x00048000]), (0x08C, &[540, 200, 0]), (0x090, &[50000, 10000]),
    (0x094, &[1, 3]), (0x098, &[20000, 10000]), (0x09C, &[100000, 50000]), (0x0A0, &[66, 50]), (0x0A4, &[66, 50]),
    (0x0A8, &[10, 5]), (0x0AC, &[10, 5]), (0x0B0, &[5, 2]), (0x0B4, &[100, 50]), (0x0B8, &[25, 10]),
    (0x0BC, &[1000, 500]), (0x0C4, &[2, 0, 4]), (0x0C8, &[127, 0, 64]), (0x0CC, &[127, 0, 64]), (0x0D0, &[127, 0, 64]),
    (0x0D4, &[0x0001AE80, 0]), (0x0D8, &[0, 0x41]), (0x0DC, &[0x18, 0]), (0x0E0, &[0, 0x6]), (0x194, &[0, 1]),
    (0x19C, WORLD_SETTING), (0x1A0, &[1, 0, 2, 3, 4, 1, 0, 2, 3, 4, -1, 7]), (0x1A4, WORLD_SETTING),
    (0x1A8, WORLD_SETTING), (0x1AC, WORLD_SETTING), (0x1B0, WORLD_SETTING), (0x1B4, &[2, 0, 4, 5]),
    (0x1B8, &[0, 12345, 0x7FFFFFFF]),
    (0x1C8, &[1, 0, 2]), (0x1CC, &[1, 0, 4]), (0x1D0, &[1, 0, 2]), (0x1D4, &[1, 0, 2]), (0x1D8, &[1, 0, 2]),
    (0x1DC, &[1, 0, 2]), (0x1E0, &[2, 0, 5]), (0x260, &[0, 1, 0x80000002]),
];
