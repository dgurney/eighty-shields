//! Font objects and tables made by the engine, with jgl method contracts.

use civ3_gen::args::{Kind, Val};
use civ3_gen::pack::{pack, unpack1};
use civ3_gen::state::M32;
use civ3_gen_core::registry::{KindDecl, Module};
use civ3_gen_stubs::answers;
use civ3_gen_stubs::guest::{g, l, Guest};
use civ3_gen_stubs::tables::Contribution;
use civ3_gen_world::cx::Cx;

use crate::common::*;
use crate::drawing;

pub const NAMES: &[&str] = &["font_new", "font_destroy", "font_measure", "font_make", "font_make_file"];

/// drawing's guests and `NAMES`.
pub fn guests() -> Vec<&'static str> {
    let mut names = drawing::GUEST_NAMES.to_vec();
    names.extend_from_slice(NAMES);
    names
}

const FONT_SLOTS: Slots = &[(4, "font_make_file"), (8, "font_make"), (0x10, "font_measure")];
const OWNER_SLOTS: Slots = &[(0, "drawing_ok1")];

/// What the kinds of a state tell each other.
#[derive(Default)]
struct Keys {
    text_length: i64,
    delete_flag: i64,
}

fn keys<'a>(cx: &'a mut Cx) -> &'a mut Keys {
    cx.ctx.get_or_insert_with(Keys::default)
}

fn make_body(n: i64) -> Vec<String> {
    let mut out = l(&["mov eax, dword ptr [ecx+8]"]);
    if n == 3 {
        out.extend(l(&["test eax, eax", "jz 3f", "mov eax, 13", "3:"]));
    }
    out.extend(l(&[
        "test eax, eax", "jnz 1f", "push edx", "mov edx, dword ptr [ecx+4]", "mov dword ptr [edx+4], -1", "mov dword ptr [edx+8], 16",
        "mov dword ptr [edx+12], 12", "mov dword ptr [edx+16], 0", "mov dword ptr [edx+20], 12", "mov dword ptr [edx+24], 4", "pop edx", "1:",
        &format!("ret {}", n * 4),
    ]));
    out
}

fn callbacks() -> Vec<(String, Guest)> {
    vec![
        (
            "font_new".to_owned(),
            g(1, l(&[
                "mov eax, dword ptr [ecx+16]", "add dword ptr [ecx+16], 0x24", "push edx", "mov edx, dword ptr [esp+8]", "mov dword ptr [eax+4], edx",
                "mov dword ptr [edx], eax", "pop edx", "ret 4",
            ])).this().returns(answers::pointer("the allocated jgl font", false)),
        ),
        (
            "font_destroy".to_owned(),
            g(1, l(&["push edx", "mov eax, dword ptr [esp+8]", "mov edx, dword ptr [eax+4]", "mov dword ptr [edx], 0", "pop edx", "xor eax, eax", "ret 4"]))
                .this()
                .returns(answers::one_of(&[0], "font destruction has completed")),
        ),
        (
            "font_measure".to_owned(),
            g(2, l(&["mov eax, dword ptr [esp+8]", "test eax, eax", "jg 1f", "xor eax, eax", "jmp 2f", "1:", "shl eax, 3", "2:", "ret 8"]))
                .this()
                .returns(answers::span(-(1 << 31), (1 << 31) - 1, "jgl returns the signed accumulated glyph advances")),
        ),
        (
            "font_make".to_owned(),
            g(3, make_body(3)).this().returns(answers::one_of(&[0, 3, 13], "jgl font creation returns0, null-name3, orCreateFontIndirectfailure13")),
        ),
        (
            "font_make_file".to_owned(),
            g(4, make_body(4)).this().returns(answers::one_of(&[0, 13, 16, 28], "jgl file font creation returns0, argument16, GDI13, orAddFontResourcefailure28")),
        ),
    ]
}

/// A font of its tables and whether it has its jgl font; `None` for those drawn.
fn font_with(cx: &mut Cx, tables: Option<(i64, i64)>, force_live: Option<bool>) -> R<i64> {
    let address = place(cx, 0x20)?;
    let live = match force_live {
        Some(live) => live,
        None => cx.rng.randrange_to(4) != 0,
    };
    let obj = place(cx, 0x24)?;
    let (font_vtable, owner_vtable) = match tables {
        Some(t) => t,
        None => (table(cx, FONT_SLOTS)?, table(cx, OWNER_SLOTS)?),
    };
    let result = cx.rng.choice(&[0, 0, 0, 13, 28]);
    let mut object = words(&[font_vtable, address + 4, result]);
    object.extend_from_slice(&[0; 0x18]);
    cx.st.write(obj, &object);
    let v = |x: i64| if live { x } else { 0 };
    cx.st.write(address, &pack("<IIiiiiii", &[owner_vtable, v(obj), -1, v(16), v(12), 0, v(12), v(4)]));
    Ok(address)
}

pub fn font(cx: &mut Cx) -> R<i64> {
    font_with(cx, None, None)
}

/// A font with its jgl font.
pub fn font_live(cx: &mut Cx) -> R<i64> {
    font_with(cx, None, Some(true))
}

pub fn world(cx: &mut Cx, pool_count: i64) -> R<drawing::World> {
    let w = drawing::world(cx)?;
    if w.font_pool {
        return Ok(w);
    }
    let pool = place(cx, 0x24 * pool_count)?;
    let vt = table(cx, FONT_SLOTS)?;
    let result = cx.rng.choice(&[0, 0, 0, 13, 28]);
    for i in 0..pool_count {
        let mut object = words(&[vt, 0, result]);
        object.extend_from_slice(&[0; 0x18]);
        cx.st.write(pool + i * 0x24, &object);
    }
    write_table(cx, w.jgl, &[
        (0x74, "font_new"), (0x78, "drawing_new_palette"), (0x80, "drawing_new_sprite"), (0x88, "font_destroy"), (0x90, "drawing_ok1"),
        (0x94, "drawing_destroy_sprite"), (0x9C, "drawing_ok3"), (0xA0, "drawing_get_scale"), (0xB4, "drawing_rgb565"), (0xB8, "drawing_ok0"), (0xBC, "drawing_ok0"),
    ])?;
    cx.st.write(w.jgl + 16, &d(pool));
    let made = drawing::World { font_pool: true, ..w };
    cx.ctx.set(made);
    Ok(made)
}

/// The array of `count` live or dead fonts at `at`, whose jgl fonts point back to it; `live`
/// says which.
fn font_array(cx: &mut Cx, at: i64, count: i64, live: impl Fn(i64) -> bool) -> R<()> {
    let font_vtable = table(cx, FONT_SLOTS)?;
    let owner_vtable = table(cx, OWNER_SLOTS)?;
    for i in 0..count {
        let a = font_with(cx, Some((font_vtable, owner_vtable)), Some(live(i)))?;
        let data = read(cx, a, 0x20);
        cx.st.write(at + i * 0x20, &data);
        let obj = unpack1("<I", &data, 4);
        if obj != 0 {
            cx.st.write(obj + 4, &d(at + i * 0x20 + 4));
        }
    }
    Ok(())
}

fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    if base == "engine-font-query-size" {
        reached(cx, "s0", "tech chooser56c82b/56c9f0 reads its font size through read_ini_int585b00 and forwards EDI unchanged at56c837/847/857 and56c9fc/ca0c/ca1c; no clamp bounds the INI integer");
        return int(wrapped_or_choice(cx, edge, &[-2147483648, -1, 6, 8, 16, 24, 43, 2147483647]) & M32);
    }
    if matches!(base, "engine-font-table" | "engine-font-table-state" | "engine-font-delete") {
        cx.lay.compact = true;
    }
    world(cx, if matches!(base, "engine-font-table" | "engine-font-table-state") { 320 } else { 4 })?;
    match base {
        "engine-font-text" => {
            let text = *cx.rng.choice_ref(&[&b""[..], &b"one"[..], &b"one two"[..], &b"two  spaces"[..], &b"longword followed by small words"[..]]);
            let a = string(cx, text)?;
            // The sessions' text pointers fell in a citizen's bytes, a sample: font_text_width measures any string.
            reached_bytes(cx, a, "a text of any of font_text_width's callers, not a citizen's bytes", text.len() as i64 + 1);
            keys(cx).text_length = text.len() as i64;
            int(a)
        }
        "engine-font-text-count" => {
            let length = keys(cx).text_length;
            int(if edge.is_some() { length } else { cx.rng.randrange_to(length + 1) })
        }
        "engine-font-file" | "engine-font-face" | "engine-font-default-face" => {
            let text: &[u8] = match base {
                "engine-font-file" => b"LSANS.TTF\0",
                "engine-font-face" => b"Lucida Sans\0",
                _ => b"Times New Roman\0",
            };
            let a = place(cx, text.len() as i64)?;
            cx.st.write(a, text);
            int(a)
        }
        "engine-font-or-null" => {
            if edge == Some(0) || edge.is_none() && cx.rng.randrange_to(8) == 0 {
                // The text adapters' font (their first argument): their callers pass a form's
                // font (+0x574, +0x578) or their own argument unchecked, and 0x0049f39a passes
                // none.
                reached(cx, "s0", "callers pass forms' fonts (+0x574, +0x578) and their own arguments unchecked; 0x0049f39a passes none");
                return int(0);
            }
            int(font(cx)?)
        }
        "engine-font-state" => {
            let a = font(cx)?;
            let data = read(cx, a, 0x20);
            let obj = unpack1("<I", &data, 4);
            if obj != 0 {
                cx.st.write(obj + 4, &d(cx.places["font_global"] + 4));
            }
            Ok(Val::Bytes(whole(&data)))
        }
        "engine-font-memory" | "engine-font-table-memory" => {
            let n = if base == "engine-font-memory" { 0x20 } else { 0x18 };
            let a = place(cx, n)?;
            let bytes = cx.rng.randbytes(n as usize);
            cx.st.write(a, &bytes);
            int(a)
        }
        "engine-font" => int(font(cx)?),
        "engine-font-width" => {
            let a = place(cx, 4)?;
            let width = cx.rng.choice(&[0, 1, 7, 8, 15, 16, 24, 100, 320]);
            cx.st.write(a, &d(width));
            int(a)
        }
        "engine-font-table" => {
            let (minimum, maximum, step) = (6, 42, 1);
            let count = (maximum - minimum) / step + 1;
            let fonts = place(cx, count * 8 * 0x20 + 4)?;
            cx.st.write(fonts, &d(count * 8));
            font_array(cx, fonts + 4, count * 8, |_| true)?;
            let a = place(cx, 0x18)?;
            cx.st.write(a, &pack("<IiiiiI", &[0, count, step, maximum, minimum, if edge != Some(0) { fonts + 4 } else { 0 }]));
            int(a)
        }
        "engine-font-table-state" => {
            // The interface's fonts' table (font_table, a global object) as fonts_init's make leaves it
            // (font_table_create's 6 to 42 by 1, of 8 styles), or as its static constructor leaves it where
            // the start ends before fonts_init (startup_init returns first where labels_load fails,
            // 0x004c8da3): no fonts.
            let (minimum, maximum, step) = (6, 42, 1);
            let count = (maximum - minimum) / step + 1;
            let vtable = cx.places["font_table_vtable"];
            let bytes = if edge_or_randrange(cx, edge, 2) == 0 {
                pack("<IiiiiI", &[vtable, 0, step, maximum, minimum, 0])
            } else {
                let fonts = place(cx, count * 8 * 0x20 + 4)?;
                cx.st.write(fonts, &d(count * 8));
                font_array(cx, fonts + 4, count * 8, |_| true)?;
                pack("<IiiiiI", &[vtable, count, step, maximum, minimum, fonts + 4])
            };
            Ok(Val::Bytes(whole(&bytes)))
        }
        "engine-font-delete" => {
            // Its one call, font_table_release's delete[] (0x0062bd4c pushes 3), of the table's
            // fonts, an array of new[]: no font is made by operator new alone, the others being
            // the static font and members, constructed in place (0x0051f683, 0x0051f693,
            // font_global_construct, debug_window_construct) and destroyed by font_destruct.
            keys(cx).delete_flag = 3;
            let count = 296;
            cx.lay.compact = true;
            let a = place(cx, count * 0x20 + 4)?;
            cx.st.write(a, &d(count));
            let some = cx.rng.randrange(1, count + 1);
            let created = cx.rng.choice(&[1, count, some]);
            font_array(cx, a + 4, count, |i| i < created)?;
            int(a + 4)
        }
        "engine-font-delete-flags" => int(keys(cx).delete_flag),
        _ => panic!("engine_fonts: no kind {base}"),
    }
}

fn kinds() -> Vec<KindDecl> {
    let names = guests();
    const FOURS: [&str; 15] = [
        "engine-font", "engine-font-memory", "engine-font-table", "engine-font-table-memory", "engine-font-width", "engine-font-delete", "engine-font-delete-flags",
        "engine-font-or-null", "engine-font-state", "engine-font-file", "engine-font-face", "engine-font-default-face", "engine-font-text", "engine-font-text-count",
        "engine-font-table-state",
    ];
    let mut out: Vec<KindDecl> = FOURS.iter().map(|b| kind(b, 4, &names)).collect();
    out.push(kind("engine-font-query-size", 8, &names));
    for wide in ["engine-font-table", "engine-font-table-state", "engine-font-delete"] {
        let d = out.iter_mut().find(|d| d.base == wide).unwrap();
        *d = d.wide();
    }
    out
}

pub fn module() -> Module {
    let mut m = crate::common::module("engine_fonts", kinds(), |cx, k: &Kind, edge| {
        hold_allocations(cx);
        value(cx, k.base, edge)
    });
    m.stubs = Some(|| Contribution { module: "ui.engine_fonts", callbacks: callbacks(), ..Contribution::default() });
    m
}
