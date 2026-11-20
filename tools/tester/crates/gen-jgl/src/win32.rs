//! The Win32 functions that jgl.dll's window, its procedure, its pumps, its display modes,
//! Present and its fonts call (jgl/graphsy*.cpp, jgl/font.cpp), and the methods of the exe's
//! objects they call through vtables: what the overrides suite's stubs answer, which is what the
//! HLE's functions (hle/src/user32.cpp, gdi32.cpp, gdi_text.cpp) and Windows' can. The originals
//! call them through jgl's import table, and the hand-written functions through the platform,
//! whose tester's definitions (tools/tester/platform/jgl_*.cpp) call the same stubs where the
//! originals do, so that both leave one call log.
//!
//! The handles are the HLE's: GDI's objects from 0x04010000 by 4 (hle/src/gdi32.cpp,
//! new_object), and the game's window 0x00010010, its first (user32.cpp, g_next_hwnd).

use civ3_gen_stubs::answers;
use civ3_gen_stubs::consts::LAST_ERROR;
use civ3_gen_stubs::guest::{cat, g, l, rl, Guest, RESULT};
use civ3_gen_stubs::helpers::four_results;
use civ3_gen_stubs::tables::{Contribution, ImportStub};

/// The game's window (the HLE's first, user32.cpp's g_next_hwnd).
pub const WINDOW: i64 = 0x00010010;
/// GDI's handles: the HLE's objects, 0x04010000 and up by 4.
pub const GDI_BASE: i64 = 0x04010000;

/// eax, a result of the queue, made a GDI handle, or left 0.
fn handle_or_null(pops: i64) -> Vec<String> {
    rl(&["test eax, eax", "jz 1f", "and eax, 0xfffc", &format!("or eax, {GDI_BASE:#x}"), "1:", &format!("ret {pops}")])
}

/// A result of the queue made 0 or 1: a BOOL that Windows and the HLE give.
fn boolean(pops: i64) -> Vec<String> {
    rl(&["and eax, 1", &format!("ret {pops}")])
}

/// The message numbers that a PeekMessageA of every message gives: those jgl's window and pumps
/// handle apart (paint, keys, a character, a timer's, the mouse's, the engine's timers' and the
/// old network layer's).
const MESSAGES: [i64; 8] = [0x000f, 0x0100, 0x0102, 0x0113, 0x0200, 0x0201, 0x0401, 0x0402];

/// The display's sizes that EnumDisplaySettingsA describes: the HLE's modes
/// (platform/src/display.cpp, init: the classic ones and the desktop's) and two desktops.
const SIZES: [(i64, i64); 8] =
    [(640, 480), (800, 600), (1024, 768), (1152, 864), (1280, 1024), (1600, 1200), (1920, 1080), (2560, 1440)];

/// The refresh rates it gives: the HLE's 60, and those Windows' displays offer, above and below
/// the 75 that graphsy slot 0x58 takes at most.
const FREQUENCIES: [i64; 4] = [60, 72, 75, 85];

/// eax, a result of the queue, chooses one of `values` by its low bits (`values.len()` a power of
/// two), which goes to the dword at [edi+`at`].
fn choose(values: &[i64], at: i64) -> Vec<String> {
    let mut out = RESULT.clone();
    out.push(format!("and eax, {}", values.len() - 1));
    for (k, v) in values.iter().enumerate() {
        out.extend(l(&[&format!("mov ecx, {v:#x}"), &format!("cmp eax, {k}"), "je 6f"]));
    }
    out.extend(l(&["6:", &format!("mov dword ptr [edi+{at}], ecx")]));
    out
}

/// The display's name that the HLE writes at a DEVMODEA's start (its dmDeviceName), by dwords at
/// [edi], over the zeros it wrote.
fn device_name() -> Vec<String> {
    let mut name = b"Civ3 Remaster Display".to_vec();
    name.resize(24, 0);
    name.chunks(4)
        .enumerate()
        .map(|(k, w)| format!("mov dword ptr [edi+{}], {:#x}", 4 * k, u32::from_le_bytes([w[0], w[1], w[2], w[3]])))
        .collect()
}

fn imports() -> Vec<(String, Guest)> {
    let mut out: Vec<(String, Guest)> = Vec::new();
    let mut add = |name: &str, g: Guest| out.push((name.to_owned(), g));
    // RegisterClassA(class): an atom, or 0 where the class is not registered (Init tests ax).
    add("RegisterClassA", g(1, rl(&["test eax, eax", "jz 1f", "mov eax, 0xc001", "1:", "ret 4"]))
        .returns(answers::one_of(&[0, 0xc001], "the class's atom, or 0 where it is not registered")));
    add("UnregisterClassA", g(2, boolean(8)).returns(answers::boolean("the class forgotten")));
    // LoadIconA(module, id): the HLE's icon of the id (0x00cd0000 and the id), never null.
    add("LoadIconA", g(2, l(&["movzx eax, word ptr [esp+8]", "add eax, 0xcd0000", "ret 8"])));
    // GetDC(window): the window's own DC, or none for no window.
    add("GetDC", g(1, handle_or_null(4)));
    add("ReleaseDC", g(2, l(&["mov eax, 1", "ret 8"])));
    // ShowWindow(window, command): whether it was visible.
    add("ShowWindow", g(2, boolean(8)).returns(answers::boolean("whether the window was visible")));
    add("SetWindowPos", g(7, boolean(28)).returns(answers::boolean("the window moved, or none")));
    // GetWindowRect(window, rect): the window's rectangle, four results, where there is a window.
    add("GetWindowRect", g(2, cat(&[&RESULT, &l(&["and eax, 1", "jz 1f", "push edi", "mov edi, dword ptr [esp+12]"]),
        &four_results(), &l(&["pop edi", "mov eax, 1", "1:", "ret 8"])]))
        .returns(answers::boolean("the rectangle written, or no window")));
    // InvalidateRect(window, rect, erase): done, as the HLE's always is.
    add("InvalidateRect", g(3, l(&["mov eax, 1", "ret 12"])));
    // GetCursorPos(point): the pointer's place, two results.
    add("GetCursorPos", g(1, cat(&[&l(&["push edi", "mov edi, dword ptr [esp+8]"]), &RESULT,
        &l(&["mov dword ptr [edi], eax"]), &RESULT, &l(&["mov dword ptr [edi+4], eax", "pop edi", "mov eax, 1", "ret 4"])])));
    // ScreenToClient(window, point): the window at the screen's top left, which leaves the point,
    // or no window.
    add("ScreenToClient", g(2, boolean(8)).returns(answers::boolean("the point converted, or no window")));
    // DefWindowProcA(window, message, wparam, lparam): what Windows makes of the message.
    add("DefWindowProcA", g(4, rl(&["ret 16"])));
    // PeekMessageA(msg, window, first, last, remove): a message, or none. Its window is the one
    // asked for, else the game's; its number in the range asked for (one of MESSAGES for every
    // message); its wparam, lparam, time and point four results.
    let mut peek = cat(&[&RESULT, &l(&["and eax, 1", "jz 9f", "push edi", "push ecx", "push edx",
        "mov edi, dword ptr [esp+16]", "mov eax, dword ptr [esp+20]", "test eax, eax", "jnz 3f",
        &format!("mov eax, {WINDOW:#x}"), "3:", "mov dword ptr [edi], eax", "mov ecx, dword ptr [esp+28]",
        "or ecx, dword ptr [esp+24]", "jnz 4f"])]);
    peek.extend(choose(&MESSAGES, 4));
    peek.extend(l(&["jmp 5f", "4:", "mov ecx, dword ptr [esp+28]", "sub ecx, dword ptr [esp+24]", "inc ecx"]));
    peek.extend(RESULT.clone());
    peek.extend(l(&["xor edx, edx", "test ecx, ecx", "jz 7f", "div ecx", "7:", "add edx, dword ptr [esp+24]",
        "mov dword ptr [edi+4], edx", "5:", "add edi, 8"]));
    peek.extend(four_results());
    peek.extend(RESULT.clone());
    peek.extend(l(&["mov dword ptr [edi+16], eax", "pop edx", "pop ecx", "pop edi", "mov eax, 1", "9:", "ret 20"]));
    add("PeekMessageA", g(5, peek).returns(answers::boolean("a message, or none")));
    add("WaitMessage", g(0, l(&["mov eax, 1", "ret"])));
    add("TranslateMessage", g(1, boolean(4)).returns(answers::boolean("a key's message translated")));
    // DispatchMessageA(msg): what its window procedure returned.
    add("DispatchMessageA", g(1, rl(&["ret 4"])));
    // BeginPaint(window, paint): the window's DC with whether it is still to be erased and the
    // area to paint, four results, or none for no window.
    add("BeginPaint", g(2, cat(&[&RESULT, &l(&["test eax, eax", "jz 9f", "and eax, 0xfffc", &format!("or eax, {GDI_BASE:#x}"),
        "push edi", "push eax", "mov edi, dword ptr [esp+16]", "mov dword ptr [edi], eax"]), &RESULT,
        &l(&["and eax, 1", "mov dword ptr [edi+4], eax", "add edi, 8"]), &four_results(),
        &l(&["pop eax", "pop edi", "9:", "ret 8"])])));
    add("EndPaint", g(2, l(&["mov eax, 1", "ret 8"])));
    // EnumDisplaySettingsA(device, index, record): a mode, or none past the last, written as the
    // HLE writes it (user32.cpp, write_devmode): zeros to the size the record declares where that
    // is a DEVMODEA's (124, 148 or 156 bytes), else to its display frequency (124), which it
    // declares; the display's name; DM_BITSPERPEL, DM_PELSWIDTH, DM_PELSHEIGHT and DM_DISPLAYFREQUENCY; 16 or 32
    // bits, a size of SIZES and a rate of FREQUENCIES.
    let mut describe = cat(&[&RESULT, &l(&["and eax, 1", "jz 9f", "push edi", "push ecx", "mov edi, dword ptr [esp+20]",
        "movzx ecx, word ptr [edi+36]", "cmp ecx, 124", "je 3f", "cmp ecx, 148", "je 3f", "cmp ecx, 156", "je 3f",
        "mov ecx, 124", "3:", "push ecx", "push edi", "xor eax, eax", "cld", "rep stosb", "pop edi", "pop ecx",
        "mov word ptr [edi+32], 0x401", "mov word ptr [edi+36], cx", "mov dword ptr [edi+40], 0x5c0000"]), &device_name(),
        &RESULT,
        &l(&["and eax, 16", "add eax, 16", "mov dword ptr [edi+104], eax"])]);
    describe.extend(choose(&SIZES.map(|s| s.0), 108));
    // The height of the same size: the previous result's choice again.
    describe.extend(l(&["mov eax, dword ptr [edi+108]"]));
    for (w, h) in SIZES {
        describe.extend(l(&[&format!("mov ecx, {h:#x}"), &format!("cmp eax, {w:#x}"), "je 8f"]));
    }
    describe.extend(l(&["8:", "mov dword ptr [edi+112], ecx"]));
    describe.extend(choose(&FREQUENCIES, 120));
    describe.extend(l(&["pop ecx", "pop edi", "mov eax, 1", "9:", "ret 12"]));
    add("EnumDisplaySettingsA", g(3, describe).returns(answers::boolean("a mode, or none past the last")));
    // ChangeDisplaySettingsA(record, flags): changed, or DISP_CHANGE_BADMODE (-2).
    add("ChangeDisplaySettingsA", g(2, rl(&["and eax, 1", "neg eax", "add eax, eax", "ret 8"]))
        .returns(answers::one_of(&[0, -2], "the mode changed, or DISP_CHANGE_BADMODE")));
    // GetStockObject(index): the HLE's stock object of the index, never null.
    add("GetStockObject", g(1, l(&["mov eax, dword ptr [esp+4]", "shl eax, 2", &format!("or eax, {GDI_BASE:#x}"), "ret 4"])));
    // SetBkMode(dc, mode): the mode before, OPAQUE or TRANSPARENT.
    add("SetBkMode", g(2, rl(&["and eax, 1", "inc eax", "ret 8"])));
    add("BitBlt", g(9, boolean(36)).returns(answers::boolean("the copy made")));
    add("CreatePalette", g(1, handle_or_null(4)));
    add("DeleteObject", g(1, boolean(4)).returns(answers::boolean("the object deleted")));
    // SelectPalette(dc, palette, background): the palette before.
    add("SelectPalette", g(3, rl(&["and eax, 0xfffc", &format!("or eax, {GDI_BASE:#x}"), "ret 12"])));
    // RealizePalette(dc): the entries mapped, none on the game's 16-bit display (the HLE's).
    add("RealizePalette", g(1, l(&["xor eax, eax", "ret 4"])));
    add("CreateCompatibleDC", g(1, handle_or_null(4)));
    add("DeleteDC", g(1, boolean(4)).returns(answers::boolean("the DC deleted")));
    add("CreateFontIndirectA", g(1, handle_or_null(4)));
    // SelectObject(dc, object): the object before.
    add("SelectObject", g(2, rl(&["and eax, 0xfffc", &format!("or eax, {GDI_BASE:#x}"), "ret 8"])));
    // GetTextMetricsA(dc, metrics): the TEXTMETRICA of a font of the game's sizes (6 to 42
    // pixels, gdi_text.cpp), which a font the HLE can load always gives: an ascent of 1 to 64, a
    // descent of 0 to 15, the height their sum, an internal leading of 0 to 7, an external one of
    // 0 to 3, the widths' of the queue's low byte; the rest 0.
    add("GetTextMetricsA", g(2, cat(&[&l(&["push edi", "push ecx", "mov edi, dword ptr [esp+16]", "mov ecx, 56",
        "xor eax, eax", "cld", "push edi", "rep stosb", "pop edi"]), &RESULT,
        &l(&["and eax, 63", "inc eax", "mov dword ptr [edi+4], eax", "mov ecx, eax"]), &RESULT,
        &l(&["and eax, 15", "mov dword ptr [edi+8], eax", "add ecx, eax", "mov dword ptr [edi], ecx"]), &RESULT,
        &l(&["and eax, 7", "mov dword ptr [edi+12], eax"]), &RESULT, &l(&["and eax, 3", "mov dword ptr [edi+16], eax"]),
        &RESULT, &l(&["and eax, 0xff", "mov dword ptr [edi+20], eax", "mov dword ptr [edi+24], eax",
        "mov dword ptr [edi+28], 400", "pop ecx", "pop edi", "mov eax, 1", "ret 8"])])));
    // GetTextExtentPoint32A(dc, text, length, size): the text's width, of the queue's low 12
    // bits, and the font's height, as a font the HLE can load always gives them.
    add("GetTextExtentPoint32A", g(4, cat(&[&l(&["push edi", "mov edi, dword ptr [esp+20]"]), &RESULT,
        &l(&["and eax, 0xfff", "mov dword ptr [edi], eax"]), &RESULT, &l(&["and eax, 63", "inc eax",
        "mov dword ptr [edi+4], eax", "pop edi", "mov eax, 1", "ret 16"])])));
    // CreateScalableFontResourceA(hidden, resource, file, path): written, or not with the last
    // error ERROR_FILE_EXISTS (0x50: the resource is there already) or ERROR_ACCESS_DENIED (5),
    // as the HLE's.
    add("CreateScalableFontResourceA", g(4, cat(&[&RESULT, &l(&["and eax, 1", "jnz 9f"]), &RESULT,
        &l(&["and eax, 1", "neg eax", "and eax, 0x4b", "add eax, 5", &format!("mov dword ptr [{LAST_ERROR:#x}], eax"),
        "xor eax, eax", "9:", "ret 16"])])).returns(answers::boolean("the resource written")));
    // AddFontResourceA(resource): the fonts added, one, or none where the file is not a font.
    add("AddFontResourceA", g(1, boolean(4)).returns(answers::boolean("the font added, or none")));
    add("RemoveFontResourceA", g(1, boolean(4)).returns(answers::boolean("the resource removed")));
    // IntersectRect(out, a, b) as Windows does it: the rectangles' common part, or an empty one,
    // and whether it is not empty. Not logged: Present (0x1003baa0) asks it of rectangles it
    // reads, whose part the hand-written Present takes itself, which its copy's arguments show.
    let mut intersect = l(&["push esi", "push edi", "push ebx", "mov edi, dword ptr [esp+16]", "mov edx, dword ptr [esp+20]",
        "mov ebx, dword ptr [esp+24]"]);
    for (offset, condition) in [(0, "l"), (4, "l"), (8, "g"), (12, "g")] {
        intersect.extend(l(&[&format!("mov eax, dword ptr [edx+{offset}]"), &format!("mov ecx, dword ptr [ebx+{offset}]"),
            "cmp eax, ecx", &format!("cmov{condition} eax, ecx"), &format!("mov dword ptr [edi+{offset}], eax")]));
    }
    intersect.extend(l(&["mov eax, dword ptr [edi]", "cmp eax, dword ptr [edi+8]", "jge 1f", "mov eax, dword ptr [edi+4]",
        "cmp eax, dword ptr [edi+12]", "jge 1f", "mov eax, 1", "jmp 2f", "1:", "xor eax, eax", "mov dword ptr [edi], eax",
        "mov dword ptr [edi+4], eax", "mov dword ptr [edi+8], eax", "mov dword ptr [edi+12], eax", "2:", "pop ebx", "pop edi",
        "pop esi", "ret 12"]));
    add("IntersectRect", g(3, intersect).unrecorded().returns(answers::one_of(&[0, 1], "Win32 reports a nonempty intersection")));
    out
}

/// GetSystemMetrics(index) of Init's (0x1003b400), the screen's width (SM_CXSCREEN) and height
/// (SM_CYSCREEN): the HLE's display's mode, at least 1024 by 768 (display.cpp, init), and at
/// most its largest, 0x2000 (the exe's WinMain bounds what it takes so).
fn screen_metrics() -> Guest {
    g(1, cat(&[&RESULT, &l(&["and eax, 0x1fff", "cmp dword ptr [esp+4], 0", "jne 1f", "cmp eax, 1024", "jae 9f",
        "add eax, 1024", "jmp 9f", "1:", "cmp eax, 768", "jae 9f", "add eax, 768", "9:", "ret 4"])]))
}

fn test_imports() -> Vec<(String, Vec<(String, ImportStub)>)> {
    vec![(
        "graphsy_init".to_owned(),
        vec![
            ("GetSystemMetrics".to_owned(), ImportStub::Fixed(screen_metrics())),
            // GetModuleHandleA(NULL): the exe's module, its image base.
            ("GetModuleHandleA".to_owned(), ImportStub::Fixed(g(1, l(&["mov eax, 0x400000", "ret 4"])))),
        ],
    )]
}

/// The event sink's slots but the hit test (jgl::sink_slot), each a callback of its own, so that
/// a call of one slot for another shows in the call log, and their arguments.
pub const SINK_SLOTS: [(i64, &str, i64); 13] = [
    (0x00, "jgl_sink_size", 2),
    (0x04, "jgl_sink_paint", 1),
    (0x0c, "jgl_sink_key", 2),
    (0x10, "jgl_sink_character", 1),
    (0x14, "jgl_sink_mouse_move", 2),
    (0x18, "jgl_sink_wheel", 3),
    (0x1c, "jgl_sink_left_down", 3),
    (0x20, "jgl_sink_left_up", 2),
    (0x24, "jgl_sink_right_down", 3),
    (0x28, "jgl_sink_right_up", 2),
    (0x2c, "jgl_sink_activate", 2),
    (0x30, "jgl_sink_timer", 1),
    (0x34, "jgl_sink_network", 0),
];

/// A method of the exe's or of a jgl object's of `args` arguments, thiscall, that answers a
/// bool as the generic thiscall callbacks do.
fn method(args: i64, why: &'static str) -> Guest {
    let ret = if args == 0 { "ret".to_owned() } else { format!("ret {}", 4 * args) };
    g(args, rl(&["and eax, 1", &ret])).this().returns(answers::boolean(why))
}

/// The methods of the exe's objects that jgl's code calls through their vtables.
fn callbacks() -> Vec<(String, Guest)> {
    let mut out: Vec<(String, Guest)> = SINK_SLOTS
        .iter()
        .map(|(_, name, args)| ((*name).to_owned(), method(*args, "the event sink's handler's result, which the window procedure drops")))
        .collect();
    out.extend(vec![
        // The exe's screen surface's slot 8, its jgl surface released; the jgl surface's slots
        // 0x2c, the DC's holds undone, and 0xec, its palette set.
        ("jgl_screen_release".to_owned(), method(0, "the release's result, which Shutdown drops")),
        ("jgl_surface_release_dc".to_owned(), method(1, "the DC's release's result, which Present drops")),
        ("jgl_surface_set_palette".to_owned(), method(1, "the palette's set's result, which Present drops")),
        // The event sink's hit test (civ3/engine/event_sink.cpp, engine_sink_hit_test), whose
        // code the window procedure returns: HTNOWHERE to HTBOTTOMRIGHT.
        ("jgl_sink_hit_test".to_owned(), g(2, rl(&["and eax, 0x1f", "cmp eax, 17", "jbe 1f", "sub eax, 17", "1:", "ret 8"]))
            .this().returns(answers::span(0, 17, "WM_NCHITTEST's codes that the sink gives"))),
        // The exe's screen surface's slot 0 (surface_slot_init, civ3/engine/surface.cpp): its jgl
        // surface made, or the jgl surface's create's failure (jgl/surface.cpp: 1, 3, 0x17).
        ("jgl_screen_make".to_owned(), g(4, rl(&["and eax, 3", "cmp eax, 2", "jne 1f", "mov eax, 0x17", "1:", "ret 16"]))
            .this().returns(answers::one_of(&[0, 1, 3, 0x17], "the screen's jgl surface made, or its create's failure"))),
        // The screen's jgl surface's slots that Present calls (jgl/surface.cpp): its DC held, a
        // GDI handle; and its bounds' RECT, at its +0x54.
        ("jgl_surface_hold_dc".to_owned(), g(0, rl(&["and eax, 0xfffc", &format!("or eax, {GDI_BASE:#x}"), "ret"]))
            .this().returns(answers::span(0x04010000, 0x0401fffc, "a GDI handle of the HLE's, the surface's DC"))),
        ("jgl_surface_bounds".to_owned(), g(0, l(&["lea eax, [ecx+0x54]", "ret"])).this()),
        // An exe palette's slot 0 (palette_make, civ3/engine/drawing.cpp): its jgl palette made, 0.
        ("jgl_palette_make".to_owned(), g(0, l(&["xor eax, eax", "ret"])).this()),
        // A jgl object's slot 0, its deleting destructor, which graphsy slots 0x88 to 0x94 jump
        // to: the object.
        ("jgl_object_delete".to_owned(), g(1, l(&["mov eax, ecx", "ret 4"])).this()),
    ]);
    out
}

pub fn contribution() -> Contribution {
    Contribution {
        module: "jgl.win32",
        import_stubs: imports(),
        test_import_stubs: test_imports(),
        callbacks: callbacks(),
        ..Contribution::default()
    }
}
