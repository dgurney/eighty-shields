//! files.py's asm half: the places and records of the overrides suite's file
//! system, an in-memory one in guest memory that the stubs of the Win32 file
//! functions run on, so that both sides run the same stubs over the same files
//! and the files are compared with the rest of memory.

use civ3_gen::harness::DATA;

// Where the stubs find the file system (the data region's first bytes are the
// stubs' process state, gen_overrides.TLS and on).
pub const FS_PTR: i64 = DATA + 0x58;
// The current directory where CWD_MARK holds CWD_MAGIC (the file browser's
// tests, file_browser.py): where it is, the browser's folder, which
// GetCurrentDirectoryA gives and SetCurrentDirectoryA sets, and in which the
// tester's definitions of the platform's file functions take a path by its
// name in it, as the stubs take a relative name. Elsewhere it is the game's
// folder (ini_file.GAME_FOLDER). The mark keeps the other tests, whose data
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
pub const NAME_MAX: i64 = 16;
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
