//! engine_lines.py: line-renderer objects and the selected software graphics format.

use civ3_gen::args::{Kind, Val};
use civ3_gen::pack::{pack_into, unpack1};
use civ3_gen_core::registry::Module;
use civ3_gen_stubs::answers;
use civ3_gen_stubs::guest::{g, l, ret_n, Guest};
use civ3_gen_stubs::tables::Contribution;
use civ3_gen_world::cx::Cx;

use crate::common::*;
use crate::drawing;

fn callbacks() -> Vec<(String, Guest)> {
    vec![
        ("line_rgb565".to_owned(), g(0, l(&["mov eax, dword ptr [ecx+20]", "ret"])).this().returns(answers::one_of(&[0, 1], "jgl's selected RGB555 or RGB565 format"))),
        ("line_dc".to_owned(), g(0, l(&["mov eax, dword ptr [ecx+0x24]", "ret"])).this().returns(answers::span(-(1 << 31), (1 << 31) - 1, "an opaque DC handle, or zero when absent"))),
    ]
}

fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    let w = drawing::world(cx)?;
    write_table(cx, w.jgl, &[
        (0x78, "drawing_new_palette"), (0x80, "drawing_new_sprite"), (0x90, "drawing_ok1"), (0x94, "drawing_destroy_sprite"), (0x9C, "drawing_ok3"),
        (0xA0, "drawing_get_scale"), (0xB4, "line_rgb565"),
    ])?;
    let format = cx.rng.randrange_to(2);
    cx.st.write(w.jgl + 20, &d(format));
    match base {
        "engine-line-memory" => {
            let a = place(cx, 0x20)?;
            let bytes = cx.rng.randbytes(0x20);
            cx.st.write(a, &bytes);
            int(a)
        }
        "engine-line" => {
            if cx.ctx.function == "opengl_set_color" {
                reached(cx, "s0", "the color caller531417 selects packed8000f800 for RGB565 or80007c00 for RGB555; the platform supports both formats");
            }
            let a = place(cx, 0x20)?;
            let handle = cx.rng.choice(&[0, 0x10000]);
            // "<IBB2xIIffff".
            let mut data = vec![0u8; 0x20];
            pack_into("<IBB2xII", &mut data, 0, &[0, 1, (handle != 0) as i64, handle, 3]);
            for k in 0..4 {
                let v = cx.rng.random() as f32;
                data[0x10 + 4 * k..0x14 + 4 * k].copy_from_slice(&v.to_le_bytes());
            }
            cx.st.write(a, &data);
            int(a)
        }
        "engine-line-surface" => {
            let a = drawing::value_int(cx, "drawing-surface-live", edge)?;
            let old = word(cx, a + 4);
            let obj = place(cx, 0x28)?;
            let mut data = read(cx, old, 0x24);
            let t = table(cx, &drawing::surface_slots_with(&[(0x28, "line_dc")]))?;
            pack_into("<I", &mut data, 0, &[t]);
            let fmt = unpack1("<I", &data, 0x18);
            cx.st.write(fmt, &words(&[16, 0]));
            let dc = place(cx, 4)?;
            let pixel_format_set = read(cx, a + 0x28, 1)[0] != 0;
            let chosen = if pixel_format_set { cx.rng.randrange_to(2) } else { 0 };
            cx.st.write(dc, &d(chosen));
            data.extend_from_slice(&d(if edge == Some(0) { 0 } else { dc }));
            cx.st.write(obj, &data);
            cx.st.write(a + 4, &d(obj));
            int(a)
        }
        _ => panic!("engine_lines: no kind {base}"),
    }
}

fn imports() -> Vec<(String, Guest)> {
    let zero = || answers::one_of(&[0], "the graphics state call has no result");
    let boolean = || answers::one_of(&[0, 1], "the platform operation succeeds or fails");
    let mut out: Vec<(String, Guest)> = Vec::new();
    for (name, n) in [
        ("glHint", 2), ("glEnable", 1), ("glDisable", 1), ("glBlendFunc", 2), ("glLineWidth", 1), ("glLineStipple", 2), ("glColor4f", 4), ("glMatrixMode", 1),
        ("glLoadIdentity", 0), ("glOrtho", 12), ("glBegin", 1), ("glVertex2i", 2), ("glEnd", 0), ("glFlush", 0),
    ] {
        out.push((name.to_owned(), g(n, l(&["xor eax, eax", &ret_n(n * 4)])).returns(zero())));
    }
    // The existing backend supports every valid 16-bit DIB and always binds a newly created
    // context. A resize can replace a DC while the engine's pixel-format flag stays set: create
    // then returns zero for that DC.
    out.push(("ChoosePixelFormat".to_owned(), g(2, l(&["mov eax, 1", "ret 8"])).returns(boolean())));
    out.push(("SetPixelFormat".to_owned(), g(3, l(&["mov ecx, dword ptr [esp+4]", "mov dword ptr [ecx], 1", "mov eax, 1", "ret 12"])).returns(boolean())));
    for (name, n) in [("wglMakeCurrent", 2), ("wglDeleteContext", 1)] {
        out.push((name.to_owned(), g(n, l(&["mov eax, 1", &format!("ret {}", n * 4)])).returns(boolean())));
    }
    out.push((
        "wglCreateContext".to_owned(),
        g(1, l(&["mov ecx, dword ptr [esp+4]", "xor eax, eax", "cmp dword ptr [ecx], 0", "je 1f", "mov eax, 0x10000", "1:", "ret 4"]))
            .returns(answers::one_of(&[0, 0x10000], "a DC without a pixel format fails; another gets a context")),
    ));
    out.push((
        "GetVersionExA".to_owned(),
        g(1, l(&["mov eax, dword ptr [esp+4]", "mov dword ptr [eax+4], 5", "mov eax, 1", "ret 4"])).unrecorded().returns(answers::one_of(&[1], "the platform uses NT's DIB convention")),
    ));
    out
}

pub fn module() -> Module {
    let mut names = drawing::GUEST_NAMES.to_vec();
    names.extend_from_slice(&["line_rgb565", "line_dc"]);
    let kinds = ["engine-line-memory", "engine-line", "engine-line-surface"].iter().map(|b| kind(b, 4, &names)).collect();
    let mut m = crate::common::module("engine_lines", kinds, |cx, k: &Kind, edge| {
        hold_allocations(cx);
        value(cx, k.base, edge)
    });
    m.stubs = Some(|| Contribution { module: "ui.engine_lines", callbacks: callbacks(), import_stubs: imports(), ..Contribution::default() });
    m
}
