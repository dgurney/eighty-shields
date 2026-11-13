//! Reachable engine drawing objects for the overrides suite.
//!
//! jgl's methods have the same interface as the real objects; their callbacks log every
//! argument and return the success code or geometry of that object. The word after an engine
//! palette's allocation is fixture bookkeeping for its make callback, as ui's main-screen
//! fixture keeps a stub's unit.

use civ3_gen::args::{Kind, Val};
use civ3_gen::pack::{pack, pack_into, unpack1};
use civ3_gen::state::Sparse;
use civ3_gen_core::registry::{KindDecl, Module};
use civ3_gen_stubs::answers;
use civ3_gen_stubs::consts::LOG_HASH;
use civ3_gen_stubs::guest::{g, l, rl, Guest};
use civ3_gen_stubs::marks::ui::drawing::observe_rectangles;
use civ3_gen_stubs::tables::Contribution;
use civ3_gen_world::cx::Cx;
use civ3_gen_world::objects::{ARENA_BUFFER, ARENA_BYTES, ARENA_FLAGS, ARENA_FREE, ARENA_NEXT, ARENA_SIZE};

use crate::common::*;

/// GUEST_NAMES.
pub const GUEST_NAMES: &[&str] = &[
    "drawing_ok0", "drawing_ok1", "drawing_ok2", "drawing_ok3", "drawing_ok4", "drawing_ok5", "drawing_ok6",
    "drawing_ok7", "drawing_ok8", "drawing_ok9", "drawing_width", "drawing_height", "drawing_pitch", "drawing_ascent",
    "drawing_font_height", "drawing_descent", "drawing_new_palette", "drawing_format", "drawing_clip", "drawing_pixels",
    "drawing_palette_make", "drawing_palette_make_marked", "drawing_get_clip", "drawing_lut555", "drawing_lut565", "drawing_pixel8", "drawing_pixel16",
    "drawing_new_sprite", "drawing_destroy_sprite", "drawing_sprite_create", "drawing_get_scale", "drawing_set_rgb",
    "drawing_clip_rect", "drawing_stretch_rects", "drawing_fill_rect", "drawing_tint_rect", "drawing_shade_rect",
    "drawing_free_palette_item", "drawing_text_out", "drawing_rgb565", "drawing_font_measure",
];

/// jgl's world.
#[derive(Clone, Copy)]
pub struct World {
    pub jgl: i64,
    pub palette: i64,
    pub new_sprite: i64,
    pub format: i64,
    /// Whether engine_fonts' world is made on it.
    pub font_pool: bool,
}

/// What this module's kinds tell the kinds after them.
#[derive(Default)]
struct Keys {
    frame_surface: i64,
    upload_count: i64,
}

fn keys<'a>(cx: &'a mut Cx) -> &'a mut Keys {
    cx.ctx.get_or_insert_with(Keys::default)
}

/// A sprite's slots.
pub const SPRITE_SLOTS: Slots = &[
    (4, "drawing_sprite_create"), (0xC, "drawing_ok1"), (0x10, "drawing_ok1"), (0x18, "drawing_ok1"), (0x44, "drawing_ok4"),
    (0x50, "drawing_ok6"), (0x58, "drawing_ok5"), (0x5C, "drawing_ok4"), (0x74, "drawing_ok5"), (0x7C, "drawing_ok5"),
    (0x84, "drawing_ok5"), (0x88, "drawing_ok9"), (0x8C, "drawing_ok6"), (0x94, "drawing_ok6"),
];

/// A surface's slots.
pub const SURFACE_SLOTS: Slots = &[
    (0x24, "drawing_ok1"), (0x34, "drawing_clip_rect"), (0x38, "drawing_ok8"), (0x40, "drawing_stretch_rects"),
    (0x44, "drawing_fill_rect"), (0x48, "drawing_tint_rect"), (0x54, "drawing_shade_rect"), (0x58, "drawing_tint_rect"),
    (0x5C, "drawing_fill_rect"), (0x64, "drawing_ok6"), (0x84, "drawing_ok3"), (0x88, "drawing_ok4"), (0x90, "drawing_ok4"),
    (0xA0, "drawing_ok4"), (0xA4, "drawing_ok4"), (0xC8, "drawing_get_clip"), (0xCC, "drawing_clip"), (0xD4, "drawing_clip"),
    (0xD8, "drawing_width"), (0xDC, "drawing_height"), (0xE0, "drawing_pitch"), (0xE4, "drawing_format"), (0xEC, "drawing_ok1"),
    // The text's: its font, the system font back, its colour by index and by RGB, and TextOutA.
    (0xA8, "drawing_ok1"), (0xAC, "drawing_ok0"), (0xB0, "drawing_ok1"), (0xB4, "drawing_ok3"), (0xB8, "drawing_text_out"),
    (0x10, "drawing_pixels"), (0x14, "drawing_pixel8"), (0x1C, "drawing_pixel16"),
    // Its colour key, which a map message's drawing fills with (0x004d7d52).
    (0xC0, "surface_color_key"),
];

/// A surface's slots and `more`, which a slot in both takes.
pub fn surface_slots_with<'a>(more: Slots<'a>) -> Vec<(i64, &'a str)> {
    let mut out: Vec<(i64, &'a str)> = SURFACE_SLOTS.to_vec();
    out.extend_from_slice(more);
    out
}

fn zero() -> answers::Returns {
    answers::one_of(&[0], "jgl succeeds on the live fixture's objects")
}

fn callbacks() -> Vec<(String, Guest)> {
    let ptr = || answers::pointer("the live jgl object or the geometry stored in the fixture", false);
    let mut out: Vec<(String, Guest)> = Vec::new();
    let mut add = |name: &str, guest: Guest| out.push((name.to_owned(), guest));
    for n in 0..10 {
        let ret = if n != 0 { format!("ret {}", n * 4) } else { "ret".to_owned() };
        add(&format!("drawing_ok{n}"), g(n, l(&["xor eax, eax", &ret])).this().returns(zero()));
    }
    let rects: [(&str, i64, &[i64]); 5] = [
        ("clip_rect", 1, &[0]), ("stretch_rects", 3, &[1, 2]), ("fill_rect", 2, &[0]), ("tint_rect", 3, &[0]), ("shade_rect", 4, &[0]),
    ];
    for (name, n, args) in rects {
        let mut body = observe_rectangles(args);
        body.extend(l(&["xor eax, eax", &format!("ret {}", 4 * n)]));
        add(&format!("drawing_{name}"), g(n, body).this().returns(zero()));
    }
    for (name, offset) in [("width", 0xC), ("height", 0x10), ("pitch", 0x14), ("ascent", 8), ("font_height", 0xC), ("descent", 0x10)] {
        add(
            &format!("drawing_{name}"),
            g(0, l(&[&format!("mov eax, dword ptr [ecx+{offset}]"), "ret"])).this().returns(answers::span(
                -(1 << 31),
                (1 << 31) - 1,
                "jgl geometry getters return their signed object field without clamping",
            )),
        );
    }
    for (name, offset) in [("new_palette", 4), ("format", 0x18), ("clip", 8), ("pixels", 0x20), ("lut555", 4), ("lut565", 8)] {
        let palette = name == "new_palette";
        add(
            &format!("drawing_{name}"),
            g(palette as i64, l(&[&format!("mov eax, dword ptr [ecx+{offset}]"), if palette { "ret 4" } else { "ret" }])).this().returns(ptr()),
        );
    }
    add(
        "drawing_palette_make",
        g(0, l(&["mov eax, dword ptr [ecx+0x58]", "mov dword ptr [ecx+4], eax", "xor eax, eax", "ret"])).this().returns(zero()),
    );
    add(
        "drawing_palette_make_marked",
        g(0, l(&[&format!("mov eax, dword ptr [{:#x}]", civ3_gen_stubs::marks::ui::MADE_PALETTE), "mov dword ptr [ecx+4], eax",
            "xor eax, eax", "ret"])).this().returns(zero()),
    );
    add(
        "drawing_get_clip",
        g(1, l(&[
            "push esi", "push edi", "mov esi, dword ptr [ecx+8]", "mov edi, dword ptr [esp+12]", "mov eax, dword ptr [esi]",
            "mov dword ptr [edi], eax", "mov eax, dword ptr [esi+4]", "mov dword ptr [edi+4], eax", "mov eax, dword ptr [esi+8]",
            "mov dword ptr [edi+8], eax", "mov eax, dword ptr [esi+12]", "mov dword ptr [edi+12], eax", "pop edi", "pop esi",
            "xor eax, eax", "ret 4",
        ])).this().returns(zero()),
    );
    for (name, shift) in [("pixel8", 0), ("pixel16", 1)] {
        add(
            &format!("drawing_{name}"),
            g(2, l(&[
                "mov eax, dword ptr [esp+8]", "imul eax, dword ptr [ecx+0x14]", "add eax, dword ptr [esp+4]", &format!("shl eax, {shift}"),
                "add eax, dword ptr [ecx+0x20]", "ret 8",
            ])).this().returns(ptr()),
        );
    }
    add(
        "drawing_new_sprite",
        g(2, l(&[
            "mov eax, dword ptr [ecx+8]", "add dword ptr [ecx+8], 0x24", "push edx", "mov edx, dword ptr [esp+8]",
            "mov dword ptr [eax+4], edx", "mov dword ptr [edx], eax", "pop edx", "ret 8",
        ])).this().returns(ptr()),
    );
    add(
        "drawing_destroy_sprite",
        g(1, l(&[
            "push edx", "mov eax, dword ptr [esp+8]", "mov edx, dword ptr [eax+4]", "mov dword ptr [edx], 0", "pop edx", "xor eax, eax", "ret 4",
        ])).this().returns(zero()),
    );
    add(
        "drawing_sprite_create",
        g(6, l(&["mov eax, dword ptr [ecx+8]", "ret 24"])).this().returns(answers::one_of(&[0, 3, 7], "jgl sprite creation succeeds or fails allocation/arguments")),
    );
    add(
        "drawing_get_scale",
        g(3, l(&[
            "push edx", "mov eax, dword ptr [esp+8]", "mov dword ptr [eax], 1", "mov eax, dword ptr [esp+12]", "mov dword ptr [eax], 1",
            "mov eax, dword ptr [esp+16]", "mov dword ptr [eax], 1", "pop edx", "xor eax, eax", "ret 12",
        ])).this().returns(zero()),
    );
    // The transferred RGB bytes stay observable: the argument is a temporary stack buffer,
    // whose address alone cannot check the BGR-to-RGB conversion.
    add(
        "drawing_set_rgb",
        g(3, l(&[
            "push esi", "push edi", "mov edi, dword ptr [ecx+12]", "mov eax, dword ptr [esp+16]", "lea eax, [eax+eax*2]", "add edi, eax",
            "mov esi, dword ptr [esp+12]", "mov ecx, dword ptr [esp+20]", "lea ecx, [ecx+ecx*2]", "rep movsb", "pop edi", "pop esi",
            "xor eax, eax", "ret 12",
        ])).this().returns(zero()),
    );
    add("drawing_free_palette_item", g(1, l(&["mov eax, dword ptr [esp+4]", "mov dword ptr [eax+4], 0", "ret 4"])).this());
    // TextOutA (a jgl surface's slot 0xb8: x, y, text, length): the text's bytes go into the
    // log too, as a piece's address alone cannot check what was drawn.
    add(
        "drawing_text_out",
        g(4, l(&[
            "push eax", "push ecx", "push edx", "push esi", &format!("mov edx, dword ptr [{LOG_HASH:#x}]"),
            "mov esi, dword ptr [esp+28]", "mov ecx, dword ptr [esp+32]", "test ecx, ecx", "jle 2f", "1:", "movzx eax, byte ptr [esi]",
            "xor edx, eax", "imul edx, edx, 0x1000193", "inc esi", "dec ecx", "jnz 1b", "2:",
            &format!("mov dword ptr [{LOG_HASH:#x}], edx"), "pop esi", "pop edx", "pop ecx", "pop eax", "xor eax, eax", "ret 16",
        ])).this().returns(zero()),
    );
    // A jgl font's width of text (its slot 0x10: text, count), as engine_fonts' font_measure.
    add(
        "drawing_font_measure",
        g(2, l(&["mov eax, dword ptr [esp+8]", "test eax, eax", "jg 1f", "xor eax, eax", "jmp 2f", "1:", "shl eax, 3", "2:", "ret 8"]))
            .this()
            .returns(answers::span(-(1 << 31), (1 << 31) - 1, "jgl returns the signed accumulated glyph advances")),
    );
    // jgl's IsRGB565 (its object's slot 0xb4): the screen format's flag.
    add(
        "drawing_rgb565",
        g(0, l(&["mov eax, dword ptr [ecx+12]", "mov eax, dword ptr [eax+4]", "ret"])).this().returns(answers::one_of(&[0, 1], "jgl's screen is RGB565 (1) or RGB555 (0)")),
    );
    out
}

/// Contracts of engine helpers below the surface and sprite adapter roots. `sprite_construct`
/// is marks::drawing's.
fn stubs() -> Vec<(String, Guest)> {
    let status = || answers::one_of(&[0, 3, 7, 9], "capture0x0062ee60/0x0062e950 succeeds, rejects arguments3 or dimensions9, or has no source pixels7");
    let capture = rl(&[
        "and eax, 3", "test eax, eax", "jz 1f", "cmp eax, 1", "je 2f", "cmp eax, 2", "je 3f", "mov eax, 9", "jmp 1f", "2:", "mov eax, 3", "jmp 1f", "3:", "mov eax, 7", "1:",
    ]);
    let with = |ret: &str| {
        let mut b = capture.clone();
        b.push(ret.to_owned());
        b
    };
    let decoded = || answers::one_of(&[0, 1], "FLC frame decode success as a full-width boolean");
    let create = l(&[
        "push edx", "mov eax, dword ptr [{jgl}]", "mov edx, dword ptr [eax+8]", "add dword ptr [eax+8], 0x24", "mov eax, edx",
        "mov dword ptr [ecx+4], eax", "lea edx, [ecx+4]", "mov dword ptr [eax+4], edx", "cmp dword ptr [eax+8], 0", "jne 1f",
        "mov edx, dword ptr [esp+8]", "mov dword ptr [ecx+0x10], edx", "mov dword ptr [ecx+0x18], edx", "mov edx, dword ptr [esp+12]",
        "mov dword ptr [ecx+0x14], edx", "mov dword ptr [ecx+0x1c], edx", "mov dword ptr [ecx+0x20], 0", "mov dword ptr [ecx+0x24], 0",
        "1:", "mov eax, dword ptr [eax+8]", "pop edx", "ret 8",
    ]);
    let mut release = l(&["cmp dword ptr [{jgl}], 0", "je 1f"]);
    release.extend((4..0x28).step_by(4).map(|off| format!("mov dword ptr [ecx+{off}], 0")));
    release.extend(l(&["1:", "ret"]));
    vec![
        ("sprite_capture8".to_owned(), g(7, with("ret 28")).this().game().returns(status())),
        ("sprite_capture_scaled8".to_owned(), g(10, with("ret 40")).this().game().returns(status())),
        (
            "screen_pixel_format".to_owned(),
            g(0, l(&["mov eax, dword ptr [{jgl}]", "mov eax, dword ptr [eax+12]", "ret"])).game().returns(answers::pointer("jgl's selected screen format", false)),
        ),
        (
            "flc_player_release".to_owned(),
            g(0, l(&[
                "mov dword ptr [ecx+4], 0", "mov dword ptr [ecx+0x38], 0", "mov dword ptr [ecx+0x3c], 0", "mov dword ptr [ecx+0x40], -1",
                "mov dword ptr [ecx+0x34], 0", "mov dword ptr [ecx+0xc], 0", "mov dword ptr [ecx+0x10], 0", "mov dword ptr [ecx+0x14], 0",
                "mov dword ptr [ecx+0x18], 0", "mov dword ptr [ecx+0x1c], 0", "mov dword ptr [ecx+0x20], 0", "mov dword ptr [ecx+0x24], 0",
                "mov dword ptr [ecx+0x28], 0", "mov dword ptr [ecx+0x2c], 0", "ret",
            ])).this().game(),
        ),
        ("flc_player_decode".to_owned(), g(3, rl(&["and eax, 1", "ret 12"])).this().game().returns(decoded())),
        ("flc_decode_frame".to_owned(), g(4, rl(&["and eax, 1", "ret 16"])).this().game().returns(decoded())),
        ("sprite_create8".to_owned(), g(2, create).this().game().returns(answers::one_of(&[0, 3, 7], "jgl sprite creation's result"))),
        ("sprite_release".to_owned(), g(0, release).this().game()),
        (
            "palette_list_free_item".to_owned(),
            g(1, l(&["push edx", "mov edx, dword ptr [esp+8]", "mov dword ptr [edx+4], 0", "pop edx", "ret 4"])).this().game(),
        ),
    ]
}

fn imports() -> Vec<(String, Guest)> {
    let mut body = l(&[
        "push esi", "push edi", "push ebx", "mov edi, dword ptr [esp+16]", "mov edx, dword ptr [esp+20]", "mov ebx, dword ptr [esp+24]",
    ]);
    for (offset, condition) in [(0, "l"), (4, "l"), (8, "g"), (12, "g")] {
        body.extend(l(&[
            &format!("mov eax, dword ptr [edx+{offset}]"), &format!("mov ecx, dword ptr [ebx+{offset}]"), "cmp eax, ecx",
            &format!("cmov{condition} eax, ecx"), &format!("mov dword ptr [edi+{offset}], eax"),
        ]));
    }
    body.extend(l(&[
        "mov eax, dword ptr [edi]", "cmp eax, dword ptr [edi+8]", "jge 1f", "mov eax, dword ptr [edi+4]", "cmp eax, dword ptr [edi+12]", "jge 1f",
        "mov eax, 1", "jmp 2f", "1:", "xor eax, eax", "mov dword ptr [edi], eax", "mov dword ptr [edi+4], eax", "mov dword ptr [edi+8], eax",
        "mov dword ptr [edi+12], eax", "2:", "pop ebx", "pop edi", "pop esi", "ret 12",
    ]));
    vec![("IntersectRect".to_owned(), g(3, body).unrecorded().returns(answers::one_of(&[0, 1], "Win32 reports a nonempty intersection")))]
}

/// A surface's font, with its jgl font, whose slot 0x10 measures text
/// (font_text_width_n).
pub fn font(cx: &mut Cx) -> R<i64> {
    let jgl = place(cx, 0x24)?;
    let t = table(cx, &[(0x10, "drawing_font_measure")])?;
    let mut object = d(t).to_vec();
    object.extend_from_slice(&[0; 0x20]);
    cx.st.write(jgl, &object);
    let mut data = [0u8; 0x20];
    let live = cx.rng.random() < 0.8;
    let v = |x: i64| if live { x } else { 0 };
    pack_into("<Iiiiiii", &mut data, 4, &[v(jgl), -1, v(16), v(12), 0, v(12), v(4)]);
    let at = place(cx, 0x20)?;
    cx.st.write(at, &data);
    Ok(at)
}

// CRT static constructors precede the engine's backend creation.
const STARTUP: [&str; 18] = [
    "font_global_initialize", "font_global_construct", "font_global_register", "font_table_construct", "opengl_construct",
    "palette_list_construct", "palette_list_global_initialize", "palette_list_global_construct", "palette_list_global_register",
    "palette_primary_initialize", "palette_primary_construct", "palette_primary_register", "palette_secondary_initialize",
    "palette_secondary_construct", "palette_secondary_register", "sprite_global_initialize", "sprite_global_construct",
    "sprite_global_register",
];

/// The atexit table's entries, and what only they call, whose code tests jgl before it uses it
/// (palette_release, sprite_release; opengl_destruct does not read it): the exit finds jgl released,
/// by engine_shutdown's engine_release_jgl (0x006204fb) at WinMain's end, but now and then
/// loaded (exit_inputs::JGL_WHY).
const AT_EXIT: [&str; 6] = [
    "palette_primary_destruct", "palette_secondary_destruct", "palette_list_global_destruct", "palette_list_destruct",
    "sprite_global_destruct", "opengl_destruct",
];

pub fn world(cx: &mut Cx) -> R<World> {
    if cx.ctx.unit_kinds.contains("engine-font-table") || cx.ctx.unit_kinds.contains("engine-font-delete") {
        cx.lay.compact = true;
    }
    if cx.ctx.drawing {
        return Ok(*cx.ctx.get::<World>().unwrap());
    }
    let palette = place(cx, 0x24)?;
    let rgb = place(cx, 0x300)?;
    let bytes = cx.rng.randbytes(0x300);
    cx.st.write(rgb, &bytes);
    let mut luts = [0; 2];
    for lut in &mut luts {
        let a = place(cx, 0x200)?;
        let mut data = Vec::with_capacity(0x200);
        for _ in 0..256 {
            data.extend_from_slice(&(cx.rng.randrange_to(0x10000) as u16).to_le_bytes());
        }
        cx.st.write(a, &data);
        *lut = a;
    }
    let t = table(cx, &[
        (4, "drawing_ok0"), (0xC, "drawing_ok0"), (0x10, "drawing_ok3"), (0x14, "drawing_set_rgb"), (0x18, "drawing_lut555"), (0x1C, "drawing_lut565"),
    ])?;
    let mut object = words(&[t, luts[0], luts[1], rgb]);
    object.extend_from_slice(&[0; 0x14]);
    cx.st.write(palette, &object);
    let sprite = place(cx, 0x24 * 18)?;
    let sprite_vtable = table(cx, SPRITE_SLOTS)?;
    for i in 0..18 {
        let status = cx.rng.choice(&[0, 0, 0, 3, 7]);
        let mut data = words(&[sprite_vtable, 0, status]);
        data.extend_from_slice(&[0; 0x18]);
        cx.st.write(sprite + i * 0x24, &data);
    }
    let fmt = place(cx, 8)?;
    cx.st.write(fmt, &words(&[16, 1]));
    let jgl = place(cx, 24)?;
    let t = table(cx, &[
        (0x78, "drawing_new_palette"), (0x80, "drawing_new_sprite"), (0x88, "drawing_ok1"), (0x90, "drawing_ok1"), (0x94, "drawing_destroy_sprite"), (0x9C, "drawing_ok3"),
        (0xA0, "drawing_get_scale"), (0xB4, "drawing_rgb565"), (0xB8, "drawing_ok0"), (0xBC, "drawing_ok0"), (0xC0, "drawing_ok2"), (0xC4, "drawing_ok0"),
    ])?;
    cx.st.write(jgl, &words(&[t, palette, sprite, fmt]));
    for name in ["palette_list_vtable", "palette_list_base_vtable"] {
        let free = entry(cx, "drawing_free_palette_item");
        cx.st.write(cx.places[name] + 4, &d(free));
    }
    let at_start = STARTUP.contains(&cx.ctx.function.as_str());
    let released = AT_EXIT.contains(&cx.ctx.function.as_str()) && cx.rng.random() < 0.75;
    cx.st.write(cx.places["jgl"], &d(if at_start || released { 0 } else { jgl }));
    let w = World { jgl, palette, new_sprite: sprite, format: fmt, font_pool: false };
    cx.ctx.set(w);
    cx.ctx.drawing = true;
    Ok(w)
}

/// `value`, for int kinds.
pub fn value_int(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<i64> {
    value(cx, base, edge).map(|v| v.int())
}

pub fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    let w = world(cx)?;
    let random_null = |cx: &mut Cx| edge == Some(0) || edge.is_none() && cx.rng.random() < 0.125;
    match base {
        "drawing-frame-area" => {
            if edge == Some(0) {
                let surface = keys(cx).frame_surface;
                cx.st.write(surface + 4, &d(0));
                reached(cx, "s0", "list Draw60dc05 supplies NULL instead of GetBounds when its owned Surface has no inner;60dc14 forwards that rectangle");
                return int(0);
            }
            value(cx, "drawing-frame-rect", Some(2))
        }
        "drawing-decode-target" => int(0),
        "drawing-rect" => value(cx, "drawing-rect-or-null", Some(2)),
        "drawing-lut-handle" => {
            // The adapter forwards this backend-owned table without inspecting entries; its
            // stub observes its identity, not a pixel conversion.
            let a = place(cx, 4)?;
            cx.st.write(a, &d(0));
            int(a)
        }
        "drawing-palette-first" => {
            let (first, count) = cx.rng.choice(&[(0, 255), (0, 256)]);
            keys(cx).upload_count = count;
            int(first)
        }
        "drawing-palette-count" => int(keys(cx).upload_count),
        "drawing-surface-pixels-live" => value(cx, "drawing-surface-pixels", Some(2)),
        "drawing-alloc-list" => {
            cx.ctx.allocation_limit = Some(if edge == Some(0) { 0 } else { 0xFFFFFFFF });
            value(cx, "drawing-list", edge)
        }
        "drawing-flc-or-null" => {
            // Edge 0 is no FLC; edge 1 the FLC without frame data that drawing-flc's edge 0
            // makes, which the null leaves no edge for.
            if random_null(cx) {
                reached(cx, "s0", "the unit art's callers of flc_player_attach (0x0040265a, 0x00402677, 0x00403023, 0x005cca26) push an entry of the art's FLC table (+0x13c) with no null check, and the attach itself refuses a null FLC (0x005f7b7d)");
                return int(0);
            }
            value(cx, "drawing-flc", if edge == Some(1) { Some(0) } else { edge })
        }
        "drawing-font-or-null" | "drawing-palette-or-null" => {
            if random_null(cx) {
                return int(0);
            }
            value(cx, base.strip_suffix("-or-null").unwrap(), edge)
        }
        "drawing-palette-state" => {
            let mut data = Sparse::new(0x58);
            data.put(0, &[0; 0x58]);
            let t = table(cx, &[(0, "drawing_ok0")])?;
            data.put(0, &d(t));
            let palette = if cx.rng.randrange_to(2) != 0 { w.palette } else { 0 };
            data.put(4, &d(palette));
            for k in 0..5 {
                data.put(8 + k * 16, &d(-1));
            }
            Ok(Val::Bytes(data))
        }
        "drawing-sprite-state" => {
            let at = value_int(cx, "drawing-sprite", edge)?;
            Ok(Val::Bytes(whole(&read(cx, at, 0x2C))))
        }
        "drawing-list-memory" | "drawing-node-memory" | "drawing-item-memory" => {
            let (size, offset, vb) = match base {
                "drawing-list-memory" => (0x28, 4, "palette_list_vbtable"),
                "drawing-node-memory" => (0x1C, 0, "palette_node_vbtable"),
                _ => (0x10, 0, "palette_item_vbtable"),
            };
            let at = place(cx, size)?;
            let mut data = cx.rng.randbytes(size as usize);
            pack_into("<I", &mut data, offset, &[cx.places[vb]]);
            cx.st.write(at, &data);
            int(at)
        }
        "drawing-item" => {
            let at = place(cx, 0x10)?;
            let palette = if cx.rng.randrange_to(2) != 0 { value_int(cx, "drawing-palette", edge)? } else { 0 };
            let t = table(cx, &[(0, "drawing_ok1")])?;
            cx.st.write(at, &words(&[cx.places["palette_item_vbtable"], palette, t, 0]));
            int(at)
        }
        "drawing-list" | "drawing-list-base" | "drawing-list-state" => {
            let mut data = vec![0u8; 0x28];
            // The add's test also has the fill of an item (slot 0), which the list's adds call.
            let t = if cx.ctx.function == "palette_list_add" {
                table(cx, &[(0, "drawing_ok1"), (4, "drawing_ok1")])?
            } else {
                table(cx, &[(4, "drawing_ok1")])?
            };
            pack_into("<II", &mut data, 0, &[t, cx.places["palette_list_vbtable"]]);
            let t = table(cx, &[(0, "drawing_ok1")])?;
            pack_into("<I", &mut data, 0x20, &[t]);
            let n = cx.rng.randrange_to(4) as usize;
            let mut nodes = Vec::with_capacity(n);
            for _ in 0..n {
                nodes.push(place(cx, 0x1C)?);
            }
            for (i, node) in nodes.iter().enumerate() {
                let item = value_int(cx, "drawing-item", edge)?;
                let t = table(cx, &[(0, "drawing_ok1")])?;
                cx.st.write(*node, &words(&[cx.places["palette_node_vbtable"], 0, item, nodes[(i + 1) % n], nodes[(i + n - 1) % n], t, 0]));
            }
            let first = nodes.first().copied().unwrap_or(0);
            pack_into("<IIiii", &mut data, 8, &[first, first, n as i64, 0, 0]);
            if cx.ctx.function == "palette_list_add" {
                list_add_arenas(cx, &mut data, 0x18, 0x24)?;
            }
            if base == "drawing-list-state" {
                return Ok(Val::Bytes(whole(&data)));
            }
            let at = place(cx, 0x28)?;
            cx.st.write(at, &data);
            int(if base == "drawing-list-base" { at + 0x20 } else { at })
        }
        "drawing-sprite-memory" | "drawing-player-memory" => {
            let size = if base == "drawing-sprite-memory" { 0x2C } else { 0x44 };
            let a = place(cx, size)?;
            let bytes = cx.rng.randbytes(size as usize);
            cx.st.write(a, &bytes);
            int(a)
        }
        "drawing-sprite" => {
            let a = place(cx, 0x2C)?;
            let obj = place(cx, 0x24)?;
            let t = table(cx, SPRITE_SLOTS)?;
            let mut object = words(&[t, a + 4, 0]);
            object.extend_from_slice(&[0; 0x18]);
            cx.st.write(obj, &object);
            let name = place(cx, 24)?;
            let mut text = b"Art\\Fixture.pcx\0".to_vec();
            text.extend_from_slice(&[0; 8]);
            cx.st.write(name, &text);
            let path = if cx.rng.randrange_to(4) == 0 && edge != Some(2) { name } else { 0 };
            let live = !matches!(edge, Some(0 | 1)) && path == 0;
            let size = if live || path != 0 { 8 } else { 0 };
            let own_palette = if live && cx.rng.randrange_to(3) == 0 { value_int(cx, "drawing-palette", edge)? } else { 0 };
            let t = table(cx, &[(0, "drawing_ok1")])?;
            let origin_x = if size != 0 { cx.rng.randrange_to(2) } else { 0 };
            let origin_y = if size != 0 { cx.rng.randrange_to(2) } else { 0 };
            let live_obj = if live { obj } else { 0 };
            let data = pack("<IIIIiiiiiiI", &[t, live_obj, path, own_palette, size, size, size, size, origin_x, origin_y, 1]);
            cx.st.write(a, &data);
            int(a)
        }
        "drawing-player" => {
            let sprite = value_int(cx, "drawing-sprite", edge)?;
            let a = place(cx, 0x44)?;
            let flc = value_int(cx, "drawing-flc", edge)?;
            let mut sprite_data = read(cx, sprite, 0x2C);
            pack_into("<II", &mut sprite_data, 8, &[0, 0]);
            let live = unpack1("<I", &sprite_data, 4) != 0;
            if !live {
                pack_into("<iiiiii", &mut sprite_data, 0x10, &[0, 0, 0, 0, 0, 0]);
            } else {
                pack_into("<ii", &mut sprite_data, 0x20, &[0, 0]);
            }
            let mut data = words(&[0, if live { flc } else { 0 }]);
            data.extend_from_slice(&sprite_data);
            data.extend_from_slice(&words(&[0, 0, 0, -1]));
            cx.st.write(a, &data);
            let obj = word(cx, sprite + 4);
            if obj != 0 {
                cx.st.write(obj + 4, &d(a + 12));
            }
            int(a)
        }
        "drawing-flc" => {
            let h = place(cx, 0x80)?;
            let mut header = vec![0u8; 0x80];
            pack_into("<IHH", &mut header, 0, &[0x80, 0xAF12, 1]);
            pack_into("<HH", &mut header, 8, &[8, 8]);
            pack_into("<H", &mut header, 0xC, &[8]);
            pack_into("<I", &mut header, 0x1A, &[0xF1F1F2F2]);
            let delay = cx.rng.choice(&[1, 8]);
            pack_into("<HHHHHH", &mut header, 0x60, &[delay, 1, 0, 0, 8, 8]);
            cx.st.write(h, &header);
            let a = place(cx, 0x84)?;
            let mut data = vec![0u8; 0x84];
            pack_into("<I", &mut data, 0x44, &[if edge != Some(0) { h } else { 0 }]);
            pack_into("<I", &mut data, 0x58, &[h]);
            cx.st.write(a, &data);
            int(a)
        }
        "drawing-frame-rect" => {
            if edge == Some(0) {
                return int(0);
            }
            int(rect(cx, [0, 0, 8, 8])?)
        }
        "drawing-line-start" => int(0),
        "drawing-line-end" => int(7),
        "drawing-line-across" => int(cx.rng.randrange_to(8)),
        "drawing-rect-or-null" => {
            if random_null(cx) {
                return int(0);
            }
            let at = place(cx, 16)?;
            let r = [cx.rng.randrange(-16, 8), cx.rng.randrange(-16, 8), cx.rng.randrange(8, 32), cx.rng.randrange(8, 32)];
            cx.st.write(at, &words(&r));
            int(at)
        }
        "drawing-quads" => {
            let at = place(cx, 0x428)?;
            let mut data = cx.rng.randbytes(0x428);
            pack_into("<IiiHH", &mut data, 0, &[0x28, 8, 8, 1, 8]);
            cx.st.write(at, &data);
            int(at)
        }
        "drawing-jgl" => int(w.jgl),
        "drawing-font" => int(font(cx)?),
        "drawing-palette-memory" => {
            let at = place(cx, 0x58)?;
            let bytes = cx.rng.randbytes(0x58);
            cx.st.write(at, &bytes);
            int(at)
        }
        "drawing-palette" => {
            let mut data = vec![0u8; 0x5C];
            let t = table(cx, &[(0, "drawing_palette_make")])?;
            let palette = if cx.rng.random() < 0.75 { w.palette } else { 0 };
            pack_into("<II", &mut data, 0, &[t, palette]);
            for k in 0..5 {
                pack_into("<i", &mut data, 8 + k * 16, &[-1]);
            }
            pack_into("<I", &mut data, 0x58, &[w.palette]);
            let at = place(cx, 0x5C)?;
            cx.st.write(at, &data);
            int(at)
        }
        "drawing-surface" | "drawing-surface-live" | "drawing-surface-pixels" => {
            let clip = rect(cx, [0, 0, 8, 8])?;
            let fmt = place(cx, 8)?;
            let bits = if base == "drawing-surface-pixels" { cx.rng.choice(&[8, 16, 24, 32]) } else { cx.rng.choice(&[8, 16]) };
            let flag = cx.rng.randrange_to(2);
            cx.st.write(fmt, &words(&[bits, flag]));
            let pixels = place(cx, 0x100)?;
            let bytes = cx.rng.randbytes(0x100);
            cx.st.write(pixels, &bytes);
            let jgl = place(cx, 0x24)?;
            let t = table(cx, SURFACE_SLOTS)?;
            cx.st.write(jgl, &words(&[t, 0, clip, 8, 8, 8, fmt, w.palette, pixels]));
            let mut data = vec![0u8; 0x2B8];
            let live = base == "drawing-surface-live" || !matches!(edge, Some(0 | 1));
            pack_into("<I", &mut data, 4, &[if live { jgl } else { 0 }]);
            data[0x28] = cx.rng.randrange_to(2) as u8;
            for k in 0..4 {
                let f = if k == 0 { font(cx)? } else { 0 };
                pack_into("<I", &mut data, 0x5C + k * 4, &[f]);
                pack_into("<i", &mut data, 0x6C + k * 4, &[if k == 0 { 0 } else { -1 }]);
                pack_into("<i", &mut data, 0x7C + k * 4, &[-1]);
                pack_into("<i", &mut data, 0x8C + k * 4, &[2]);
                pack_into("<i", &mut data, 0x9C + k * 4, &[2]);
            }
            let at = place(cx, 0x2B8)?;
            cx.st.write(at, &data);
            if cx.ctx.function == "surface_draw_frame_rect" {
                keys(cx).frame_surface = at;
            }
            int(at)
        }
        // A sprite, or an array of them as new[] makes it (its count in the dword before it), which
        // the vector deleting destructor is called with; its flags then of the array's (bit 1).
        "drawing-sprite-deleted" => {
            let n = match edge {
                Some(0) => None,
                Some(e) => Some([0, 1, 3][e - 1]),
                None if cx.rng.random() < 0.6 => None,
                None => Some(cx.rng.randrange_to(4)),
            };
            cx.ctx.set(SpriteArray(n.is_some()));
            let Some(n) = n else { return Ok(Val::Int(value_int(cx, "drawing-sprite", None)?)) };
            let a = place(cx, 4 + 0x2C * n.max(1))?;
            cx.st.write(a, &d(n));
            for k in 0..n {
                let one = value_int(cx, "drawing-sprite", None)?;
                let bytes = read(cx, one, 0x2C);
                cx.st.write(a + 4 + 0x2C * k, &bytes);
            }
            int(a + 4)
        }
        "drawing-sprite-delete-flags" => {
            let array = cx.ctx.get::<SpriteArray>().expect("the flags after drawing-sprite-deleted").0;
            let free = edge_or_randrange(cx, edge, 2);
            int(if array { 2 } else { 0 } | free as i64)
        }
        _ => panic!("drawing: no kind {base}"),
    }
}

/// Whether drawing-sprite-deleted made an array.
struct SpriteArray(bool);

fn kinds() -> Vec<KindDecl> {
    const FOURS: [&str; 34] = [
        "drawing-surface", "drawing-surface-live", "drawing-font", "drawing-palette", "drawing-palette-memory", "drawing-jgl",
        "drawing-font-or-null", "drawing-palette-or-null", "drawing-quads", "drawing-line-start", "drawing-line-end",
        "drawing-line-across", "drawing-surface-pixels", "drawing-frame-rect", "drawing-sprite",
        "drawing-sprite-memory", "drawing-player", "drawing-player-memory", "drawing-flc-or-null", "drawing-list-memory",
        "drawing-node-memory", "drawing-item-memory", "drawing-list", "drawing-list-base", "drawing-item", "drawing-list-state",
        "drawing-palette-state", "drawing-sprite-state", "drawing-rect", "drawing-frame-area", "drawing-alloc-list", "drawing-surface-pixels-live",
        "drawing-palette-first", "drawing-palette-count",
    ];
    let mut out: Vec<KindDecl> = FOURS.iter().map(|b| kind(b, 4, GUEST_NAMES)).collect();
    out.push(kind("drawing-decode-target", 1, GUEST_NAMES));
    out.push(kind("drawing-sprite-deleted", 4, GUEST_NAMES));
    out.push(KindDecl::new("drawing-sprite-delete-flags", 2));
    out.push(kind("drawing-lut-handle", 1, GUEST_NAMES));
    out
}

pub fn module() -> Module {
    let mut m = crate::common::module("drawing", kinds(), |cx, k: &Kind, edge| {
        hold_allocations(cx);
        value(cx, k.base, edge)
    });
    m.reached_args = crate::exit_inputs::reached_args();
    m.stubs = Some(|| Contribution {
        module: "ui.drawing",
        game_stubs: stubs(),
        callbacks: callbacks(),
        import_stubs: imports(),
        ..Contribution::default()
    });
    m
}

/// The list template's add (civ3/include/civ3/engine/list_template.h) makes its node and item in
/// the list's arena (at `own`), else its virtual base's (at `base`), the object arena
/// it was made in (name_list_construct), else with malloc: for its tests, either arena or none,
/// a fixed arena sometimes too full for the node or the item (which ends the game, out of heap),
/// and malloc failing at the node or the item.
pub fn list_add_arenas(cx: &mut Cx, list: &mut [u8], own_at: usize, base_at: usize) -> R<()> {
    let arena = match cx.rng.randrange_to(4) {
        0 => 0,
        _ => {
            let size = 0x400;
            let fixed = cx.rng.randrange_to(3) == 0;
            // A growable arena has room for the node and the item: one that grows moves its buffer
            // and not its next block (arena_alloc, civ3/engine/memory.cpp), whose tests have it.
            let free = if fixed { cx.rng.choice(&[0, 0x10, 0x20, 0x40, 0x400]) } else { cx.rng.choice(&[0x40, 0x100, 0x400]) };
            let buffer = place(cx, size)?;
            let mut obj = vec![0u8; ARENA_SIZE as usize];
            obj[ARENA_FLAGS as usize] = fixed as u8;
            for (off, v) in [(ARENA_BUFFER, buffer), (ARENA_NEXT, buffer + size - free), (ARENA_BYTES, size), (ARENA_FREE, free)] {
                obj[off as usize..off as usize + 4].copy_from_slice(&d(v));
            }
            let a = place(cx, ARENA_SIZE)?;
            cx.st.write(a, &obj);
            a
        }
    };
    let (own, base) = match cx.rng.randrange_to(3) {
        0 => (arena, 0),
        1 => (0, arena),
        _ => (arena, cx.rng.choice(&[0, arena])),
    };
    list[own_at..own_at + 4].copy_from_slice(&d(own));
    list[base_at..base_at + 4].copy_from_slice(&d(base));
    if own == 0 && base == 0 && cx.rng.randrange_to(3) == 0 {
        cx.ctx.allocation_limit = Some(cx.rng.randrange_to(2));
    }
    Ok(())
}
