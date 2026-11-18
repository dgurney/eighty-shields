//! jgl.dll's stubs that the other tables have none of: its C runtime's _expand and exit (its
//! operator new, operator delete, malloc and free are late.rs's crt_* stubs, as
//! jgl/overrides.toml names them), and the Win32 functions of its surfaces that neither the
//! exe's tests nor gen-jgl's win32.rs stub (which has its graphsy's and fonts' GDI:
//! CreateCompatibleDC, SelectObject, DeleteObject, DeleteDC, GetStockObject, SetBkMode and
//! IntersectRect; StretchBlt is import_stubs.rs's).

use crate::answers;
use crate::consts::{EXIT, LAST_ERROR};
use crate::guest::*;
use crate::tables::Tables;
use crate::why::Why::*;

pub(crate) fn jgl_stubs(t: &mut Tables) {
    // _expand (0x1004eb20), which only the makes' trim calls (0x1000a143 in 0x10009f50, and
    // in 0x1000aa60), behind the test of 0x10070d94 that no sprite passes
    // (jgl::sprite_flag::trimmed): no state calls it, and one that did would stop at ud2.
    t.stub(0x1004eb20, "crt_expand", Unreached);
    t.game("crt_expand", g(2, l(&["ud2", "ret"])).game()
        .returns(answers::one_of(&[0], "nothing: only a trimmed sprite's make calls it, and none is trimmed")));
    jgl_imports(t);
    // exit (0x1004df00, crt_exit on the platform), which only a surface's failed create
    // reaches: it never returns, so the code after its calls never runs.
    t.stub(0x1004df00, "crt_exit", Exit);
    t.game("crt_exit", g(1, l(&[&format!("mov eax, dword ptr [{EXIT:#x}]"), "ret"]))
        .returns(answers::one_of(&[0], "nothing: exit does not return")));
}

/// A GDI object's handle of the queue's result: the HLE's GDI objects count from 0x04010000 by
/// 4 (hle/src/gdi32.cpp, new_object), so one is never 0.
fn handle() -> Vec<String> {
    let mut out = RESULT.clone();
    out.extend(l(&["and eax, 0xfffc", "or eax, 0x04010000"]));
    out
}

/// The Win32 functions of jgl's surfaces that no other table stubs, as the HLE answers them
/// (hle/src/gdi32.cpp, user32.cpp).
fn jgl_imports(t: &mut Tables) {
    // EqualRect(a, b): whether their four sides are the same.
    t.import("EqualRect", g(2, l(&[
        "push esi", "push edi", "mov esi, dword ptr [esp+12]", "mov edi, dword ptr [esp+16]", "xor eax, eax",
        "mov ecx, dword ptr [esi]", "cmp ecx, dword ptr [edi]", "jne 1f", "mov ecx, dword ptr [esi+4]",
        "cmp ecx, dword ptr [edi+4]", "jne 1f", "mov ecx, dword ptr [esi+8]", "cmp ecx, dword ptr [edi+8]", "jne 1f",
        "mov ecx, dword ptr [esi+12]", "cmp ecx, dword ptr [edi+12]", "jne 1f", "inc eax", "1:", "pop edi", "pop esi",
        "ret 8",
    ])));
    // A new region: a handle, which the HLE's never fails to make.
    t.import("CreateRectRgnIndirect", g(1, cat(&[&handle(), &l(&["ret 4"])])));
    // SelectClipRgn(dc, region): NULLREGION for none, SIMPLEREGION for the surface's clip,
    // which IntersectRect found not empty before (jgl's set_clip, 0x10001a40).
    t.import("SelectClipRgn", g(2, l(&["xor eax, eax", "cmp dword ptr [esp+8], eax", "setne al", "inc eax", "ret 8"])));
    // The text colour and alignment that were the DC's: what the queue gives.
    t.import("SetTextColor", g(2, rl(&["ret 8"])));
    t.import("SetTextAlign", g(2, rl(&["ret 8"])));
    // TextOutA, whose result jgl ignores (slot 0xb8): the HLE's draw into the DIB section is
    // the host's, which the tests compare by the call's arguments.
    t.import("TextOutA", g(5, l(&["mov eax, 1", "ret 20"])));
    // CreateDIBSection(dc, info, usage, bits, section, offset), surface create's (0x100018da):
    // none, the last error ERROR_INVALID_PARAMETER, for a width of 0 or less or a height of 0;
    // else a new section, its pixels a block of the HLE's that create only keeps (hle/src/
    // gdi32.cpp: the queue's address here, which nothing under test reads).
    let mut dib = l(&["mov ecx, dword ptr [esp+8]", "cmp dword ptr [ecx+4], 0", "jle 1f", "cmp dword ptr [ecx+8], 0", "je 1f",
        "push edi", "mov edi, dword ptr [esp+20]"]);
    dib.extend(RESULT.iter().cloned());
    dib.extend(l(&["and eax, 0x7ffffff0", "or eax, 0x10", "test edi, edi", "jz 2f", "mov dword ptr [edi], eax", "2:", "pop edi"]));
    dib.extend(handle());
    dib.extend(l(&["ret 24", "1:", &format!("mov dword ptr [{LAST_ERROR:#x}], 87"), "xor eax, eax", "ret 24"]));
    t.import("CreateDIBSection", g(6, dib));
    // FormatMessageA, as the HLE's: none, the last error ERROR_CALL_NOT_IMPLEMENTED.
    t.import("FormatMessageA", g(7, l(&[&format!("mov dword ptr [{LAST_ERROR:#x}], 120"), "xor eax, eax", "ret 28"])));
    // SetDIBColorTable(dc, start, count, colours): the colours set, those of the 256 from start.
    t.import("SetDIBColorTable", g(4, l(&["mov eax, 0x100", "sub eax, dword ptr [esp+8]", "jge 1f", "xor eax, eax", "1:",
        "cmp eax, dword ptr [esp+12]", "jbe 2f", "mov eax, dword ptr [esp+12]", "2:", "ret 16"])));
}
