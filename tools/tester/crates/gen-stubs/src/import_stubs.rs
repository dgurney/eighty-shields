//! Win32 functions, by name. TlsGetValue clears the last error, as Windows'
//! does (the C runtime saves and restores it around the call).

use crate::consts::*;
use crate::files_stubs;
use crate::guest::*;
use crate::helpers::*;
use crate::marks::*;
use crate::tables::Tables;

fn import_stubs_0(t: &mut Tables) {
    // does (the C runtime saves and restores it around the call).
    // Not logged: the originals ask it after the file functions fail, and the
    // platform's file API, which hand-written code calls instead, has no last
    // error (files_stubs::PLATFORM_STUBS). The calls that read the last error show
    // what they make of it.
    t.import("GetLastError", g(0, l(&[&format!("mov eax, dword ptr [{LAST_ERROR:#x}]"), "ret"])).unrecorded());
    t.import("SetLastError", g(1, l(&["mov eax, dword ptr [esp+4]", &format!("mov dword ptr [{LAST_ERROR:#x}], eax"),
        "ret 4"])));
    t.import("TlsGetValue", g(1, l(&[&format!("mov dword ptr [{LAST_ERROR:#x}], 0"),
        &format!("mov eax, dword ptr [{TLS:#x}]"), "ret 4"])));
    t.import("TlsSetValue", g(2, l(&["xor eax, eax", &format!("cmp dword ptr [{TLS_FAILS:#x}], eax"), "jne 3f",
        "mov eax, dword ptr [esp+8]", &format!("mov dword ptr [{TLS:#x}], eax"), "mov eax, 1", "3:", "ret 8"])));
    t.import("GetCurrentThreadId", g(0, l(&[&format!("mov eax, dword ptr [{THREAD_ID:#x}]"), "ret"])));
    // These return nothing: eax is whatever the HLE leaves, which a caller
    // may pass on as its own result.
    t.import("InitializeCriticalSection", g(1, rl(&["ret 4"])));
    t.import("EnterCriticalSection", g(1, rl(&["ret 4"])));
    t.import("LeaveCriticalSection", g(1, rl(&["ret 4"])));
    t.import("GetModuleHandleA", g(1, rl(&["ret 4"])));
    t.import("LoadLibraryA", g(1, rl(&["ret 4"])));
    t.import("FreeLibrary", g(1, rl(&["test eax, eax", "setne al", "movzx eax, al", "ret 4"])));
    // The program's path, as much of it as fits, and its length.
    t.import("GetModuleFileNameA", g(3, cat(&[&copy_out(b"C:\\Civ 3\\civ3.exe\x00", 8, 0xc), &l(&["ret 12"])])));
    t.import("GetVersion", g(0, rl(&["ret"])));
    // The size or length the queue gives, without converting.
    t.import("WideCharToMultiByte", g(8, rl(&["ret 32"])));
    // OK, or what the queue gives.
    t.import("MessageBoxA", g(4, rl(&["ret 16"])));
    t.import("OutputDebugStringA", g(1, rl(&["ret 4"])));
    // A raise ends the process: guest exceptions are fatal, as the HLE's RaiseException traps
    // (docs/ARCHITECTURE.md, "Exceptions"); the C runtime's maths functions raise only where an
    // exception they signal is unmasked (floor's _except1, 0x00652560), which the game's control
    // word never has.
    t.import("RaiseException", g(4, l(&[&format!("mov eax, dword ptr [{EXIT:#x}]"), "ret 16"])));
    // Four bytes, ASCII uppercased for MMIO_TOUPPER and padded with spaces after NUL.
    t.import("mmioStringToFOURCCA", g(2, l(&[
        "push esi", "push ebx", "mov esi, dword ptr [esp+12]", "xor eax,eax", "xor ecx,ecx",
        "1:", "movzx ebx,byte ptr [esi]", "test ebx,ebx", "jnz 2f", "mov bl,32", "jmp 3f",
        "2:", "inc esi", "test byte ptr [esp+16],16", "jz 3f", "cmp bl,97", "jb 3f", "cmp bl,122", "ja 3f", "sub bl,32",
        "3:", "shl ebx,cl", "or eax,ebx", "add cl,8", "cmp cl,32", "jb 1b", "pop ebx", "pop esi", "ret 8",
    ])).unrecorded());
    // The time in milliseconds that the queue gives.
    t.import("timeGetTime", g(0, rl(&["ret"])));
    t.import("Sleep", g(1, rl(&["ret 4"])));
    // A key's state that the queue gives.
    t.import("GetKeyState", g(1, rl(&["ret 4"])));
    t.import("GetAsyncKeyState", g(1, rl(&["and eax, 0x8001", "movsx eax, ax", "ret 4"])));
    // AnimatePalette(palette, start, count, entries) of jgl.dll's palette (slot 0xc): a
    // BOOL, which the HLE's is (1, hle/src/gdi32.cpp), and Windows' 0 where it fails.
    t.import("AnimatePalette", g(4, rl(&["test eax, eax", "setne al", "movzx eax, al", "ret 16"])));
    t.import("DeleteCriticalSection", g(1, rl(&["ret 4"])));
    // The count after the change: the C runtime's locale read lock, which
    // only its own code takes (toupper, tolower, wctomb, mbtowc and the others
    // that the report lists as these imports' callers), raising and lowering
    // __unguarded_readlc_active (0x00cd0ac8) back to what it was. Not logged:
    // the hand-written code that takes their place (civ3/crt/output.cpp's wide
    // characters, civ3/include/civ3/crt/strings.h) takes no lock.
    t.import("InterlockedIncrement", g(1, l(&["mov ecx, dword ptr [esp+4]", "mov eax, 1",
        "lock xadd dword ptr [ecx], eax", "inc eax", "ret 4"])).unrecorded());
    t.import("InterlockedDecrement", g(1, l(&["mov ecx, dword ptr [esp+4]", "mov eax, -1",
        "lock xadd dword ptr [ecx], eax", "dec eax", "ret 4"])).unrecorded());
    // The code pages and the national language support (cp_info(), nls_copy(), string_type(), compare_string()).
    t.import("GetCPInfo", g(2, cp_info()));
    // MultiByteToWideChar(cp, flags, src, cb, dst, cch).
    t.import("MultiByteToWideChar", g(6, nls_copy(false, true, 0x10, 6, None)));
    // LCMapStringA and LCMapStringW(lcid, flags, src, cch, dst, cchDst).
    t.import("LCMapStringA", g(6, nls_copy(false, false, 0x10, 6, None)));
    t.import("LCMapStringW", g(6, nls_copy(true, true, 0x10, 6, Some(9))));
    t.import("GetStringTypeW", g(4, string_type(true, 8, 4)));
    t.import("GetStringTypeA", g(5, string_type(false, 0xc, 5)));
    t.import("CompareStringA", g(6, compare_string(false)));
    t.import("CompareStringW", g(6, compare_string(true)));
    t.import("SetEnvironmentVariableA", g(2, rl(&["ret 8"])));
    // The cursor a save and a load show, the clock their play time counts,
    // and a GUID of four results.
    t.import("GetCursor", g(0, rl(&["ret"])));
    t.import("LoadCursorA", g(2, rl(&["ret 8"])));
    t.import("SetCursor", g(1, rl(&["ret 4"])));
    t.import("ReleaseCapture", g(0, rl(&["ret"])));
    // A message posted to a window: a key the advisors were left with.
    t.import("PostMessageA", g(4, rl(&["ret 16"])));
    // Engine timers use the timer object's address as the nonzero window
    // id. SetTimer returns that id, or zero when the timer cannot be made.
    t.import("SetTimer", g(4, rl(&["test eax, eax", "jz 1f", "mov eax, dword ptr [esp+8]", "1:", "ret 16"])));
    t.import("KillTimer", g(2, rl(&["test eax, eax", "setne al", "movzx eax, al", "ret 8"])));
}

fn import_stubs_1(t: &mut Tables) {
    // The single-instance lock (WinMain's, through platform/process.h): a handle,
    // or none where it cannot be made, which the queue gives, and the last error
    // ERROR_ALREADY_EXISTS (0xb7) or none, by the next result's low bit; its
    // release, done or not; and the command line that the state placed
    // (marks::win_main::COMMAND_LINE).
    t.import("CreateMutexA", g(3, cat(&[&RESULT, &l(&["push eax"]), &RESULT, &l(&["and eax, 1", "imul eax, eax, 0xb7",
        &format!("mov dword ptr [{LAST_ERROR:#x}], eax"), "pop eax", "ret 12"])])));
    t.import("ReleaseMutex", g(1, rl(&["and eax, 1", "ret 4"])));
    t.import("GetCommandLineA", g(0, l(&[&format!("mov eax, dword ptr [{:#x}]", win_main::COMMAND_LINE), "ret"])));
    // Multimedia timer identifiers are opaque UINTs. Cancelling one gives
    // TIMERR_NOERROR (0) or TIMERR_NOCANDO (97).
    t.import("timeSetEvent", g(5, rl(&["ret 20"])));
    t.import("timeKillEvent", g(1, rl(&["test eax, eax", "setne al", "movzx eax, al", "imul eax, eax, 97",
        "ret 4"])));
    // The screen's shake drawn on itself (screen_shake), the animator's
    // changed rectangles joined, as far as memory shows the same on both
    // sides, and its clock, two results as the LARGE_INTEGER.
    t.import("StretchBlt", g(0xb, rl(&["ret 44"])));
    t.import("UnionRect", g(3, rl(&["ret 12"])));
    // SetRectEmpty(rect) as Windows does it: all four sides 0, done (the map renderer's area, its
    // constructor's).
    t.import("SetRectEmpty", g(1, l(&["mov eax, dword ptr [esp+4]", "mov dword ptr [eax], 0", "mov dword ptr [eax+4], 0",
        "mov dword ptr [eax+8], 0", "mov dword ptr [eax+12], 0", "mov eax, 1", "ret 4"])));
    // IsRectEmpty(rect) as Windows does it: whether the right side is not past the left or the bottom
    // not below the top (the setup screen's local row, mp_session_draw_frame's).
    t.import("IsRectEmpty", g(1, l(&["mov ecx, dword ptr [esp+4]", "mov eax, dword ptr [ecx+8]",
        "cmp eax, dword ptr [ecx]", "jle 1f", "mov eax, dword ptr [ecx+12]", "cmp eax, dword ptr [ecx+4]", "jle 1f",
        "xor eax, eax", "ret 4", "1:", "mov eax, 1", "ret 4"])));
    // DestroyWindow(hwnd): done, logged with the window.
    t.import("DestroyWindow", g(1, l(&["mov eax, 1", "ret 4"])));
    // CreateWindowExA (the file browser's LISTBOX): a handle, or none where
    // it fails, logged with its arguments.
    t.import("CreateWindowExA", g(0xc, rl(&["and eax, 0x10010", "ret 48"])));
    // InflateRect(rect, dx, dy) as Windows does it: each side moved out.
    t.import("InflateRect", g(3, l(&["mov ecx, dword ptr [esp+4]", "mov eax, dword ptr [esp+8]",
        "sub dword ptr [ecx], eax", "add dword ptr [ecx+8], eax", "mov eax, dword ptr [esp+12]",
        "sub dword ptr [ecx+4], eax", "add dword ptr [ecx+12], eax", "mov eax, 1", "ret 12"])));
    // PtInRect(rect, x, y) as Windows does it: inside the left and top edges, outside the right and
    // bottom ones.
    t.import("PtInRect", g(3, l(&["push ecx", "push edx", "mov ecx, dword ptr [esp+12]", "mov eax, dword ptr [esp+16]",
        "mov edx, dword ptr [esp+20]", "cmp eax, dword ptr [ecx]", "jl 1f", "cmp eax, dword ptr [ecx+8]", "jge 1f",
        "cmp edx, dword ptr [ecx+4]", "jl 1f", "cmp edx, dword ptr [ecx+12]", "jge 1f", "mov eax, 1", "jmp 2f", "1:",
        "xor eax, eax", "2:", "pop edx", "pop ecx", "ret 12"])));
    // OffsetRect(rect, dx, dy) as Windows does it: each side moved by its axis's.
    t.import("OffsetRect", g(3, l(&["mov ecx, dword ptr [esp+4]", "mov eax, dword ptr [esp+8]",
        "add dword ptr [ecx], eax", "add dword ptr [ecx+8], eax", "mov eax, dword ptr [esp+12]",
        "add dword ptr [ecx+4], eax", "add dword ptr [ecx+12], eax", "mov eax, 1", "ret 12"])));
    t.import("QueryPerformanceCounter", g(1, cat(&[&l(&["push edx", "mov edx, dword ptr [esp+8]"]), &RESULT,
        &l(&["mov dword ptr [edx], eax"]), &RESULT, &l(&["mov dword ptr [edx+4], eax", "pop edx", "ret 4"])])));
    // QueryPerformanceFrequency(frequency): the counter's frequency, two of the
    // queue's results, which the animator's start-up keeps (0x004ee9f0), never
    // 0 (Windows' counter, from XP on, always runs), as the battle's slide
    // divides by it (0x005badb5).
    t.import("QueryPerformanceFrequency", g(1, cat(&[&l(&["push edx", "mov edx, dword ptr [esp+8]"]), &RESULT,
        &l(&["or eax, 1", "mov dword ptr [edx], eax"]), &RESULT, &l(&["mov dword ptr [edx+4], eax", "pop edx", "ret 4"])])));
    t.import("GetTickCount", g(0, rl(&["ret"])));
    t.import("CoCreateGuid", g(1, cat(&[&l(&["push edi", "mov edi, dword ptr [esp+8]"]), &four_results(),
        &l(&["xor eax, eax", "pop edi", "ret 4"])])));
    // lstrcpynA(dst, src, n): at most n - 1 bytes and a NUL, as the HLE's;
    // dst. Not logged: hand-written code copies the string itself, which
    // memory shows.
    // CharUpperA(s): s's ASCII letters in upper case, in place; s. Both sides
    // call it, so its case mapping need not be the HLE's code page 1252.
    // GetCurrentDirectoryA(size, buffer): the current directory where the
    // stubs keep one (files_stubs::CWD_PTR, the file browser's tests), else the
    // game's folder, as the platform names it (marks::ini_file::GAME_FOLDER), where
    // it fits, and its length, else the size it needs. Not logged:
    // hand-written code takes the platform's name for it, or the browser's.
    t.import("GetCurrentDirectoryA", g(2, cat(&[&l(&[&format!("cmp dword ptr [{:#x}], {:#x}", files_stubs::CWD_MARK,
        files_stubs::CWD_MAGIC), "jne 5f", &format!("mov ecx, dword ptr [{:#x}]", files_stubs::CWD_PTR),
        "mov eax, ecx", "3:", "cmp byte ptr [eax], 0", "je 4f", "inc eax", "jmp 3b", "4:", "sub eax, ecx", "inc eax",
        "cmp dword ptr [esp+4], eax", "jb 9f", "push esi", "push edi", "mov esi, ecx", "mov edi, dword ptr [esp+16]",
        "mov ecx, eax", "rep movsb", "pop edi", "pop esi", "dec eax", "jmp 9f", "5:", &format!("mov eax, {}",
        ini_file::GAME_FOLDER.len() + 1), "cmp dword ptr [esp+4], eax", "jb 9f", "push edi",
        "mov edi, dword ptr [esp+12]"]), &game_folder_copy(), &l(&[&format!("mov eax, {}",
        ini_file::GAME_FOLDER.len()), "pop edi", "9:", "ret 8"])])).unrecorded());
    // SetCurrentDirectoryA(path): where the stubs keep a current directory,
    // the path resolved from it as Windows resolves one (platform::path,
    // without the dots and spaces that end a component, which the file
    // browser's tests do not give it), in its own frame, and
    // set where it is at most marks::file_browser::FOLDER_MAX bytes (every folder is
    // there: the file system has none of its own); 1, or 0 for one too long.
    // Not logged: the hand-written browser moves it through the platform.
    t.import("SetCurrentDirectoryA", g(1, set_current_directory()).unrecorded());
    t.import("GetSaveFileNameA", g(1, file_dialog::stub()).unrecorded());
    t.import("GetOpenFileNameA", g(1, file_dialog::stub()).unrecorded());
    t.import("CharUpperA", g(1, l(&["mov eax, dword ptr [esp+4]", "push eax", "3:", "mov cl, byte ptr [eax]",
        "test cl, cl", "jz 4f", "cmp cl, 0x61", "jb 5f", "cmp cl, 0x7a", "ja 5f", "sub cl, 0x20",
        "mov byte ptr [eax], cl", "5:", "inc eax", "jmp 3b", "4:", "pop eax", "ret 4"])));
    t.import("lstrcpynA", g(3, l(&["push esi", "push edi", "mov edi, dword ptr [esp+12]",
        "mov esi, dword ptr [esp+16]", "mov ecx, dword ptr [esp+20]", "mov eax, edi", "test ecx, ecx", "jz 5f", "3:",
        "dec ecx", "jz 4f", "mov dl, byte ptr [esi]", "test dl, dl", "jz 4f", "mov byte ptr [edi], dl", "inc esi",
        "inc edi", "jmp 3b", "4:", "mov byte ptr [edi], 0", "5:", "pop edi", "pop esi", "ret 12"])).unrecorded());
    for (name, (body, nargs)) in files_stubs::stub_bodies(LAST_ERROR, &RESULT).items {
        t.import(name, g(nargs, body).recorded_if(!files_stubs::PLATFORM_STUBS.contains(&name)));
    }
}

pub(crate) fn import_stubs(t: &mut Tables) {
    import_stubs_0(t);
    import_stubs_1(t);
}
