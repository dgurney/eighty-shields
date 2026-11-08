//! engine_window_create.py: a form made (issue #296): window_create and window_create_base, on
//! a form as its constructor or an earlier making leaves it, with the arguments that the callers
//! pass and the window manager's roots.

use civ3_gen::args::{Kind, Val};
use civ3_gen::pack::pack_into;
use civ3_gen::state::M32;
use civ3_gen_core::registry::Module;
use civ3_gen_stubs::answers;
use civ3_gen_stubs::guest::{g, l};
use civ3_gen_stubs::tables::Contribution;
use civ3_gen_world::cx::Cx;

use crate::common::*;
use crate::{drawing, engine_window_drawing, engine_windows};

/// `ctx["create-parent"]`.
struct CreateParent(i64);

/// `pick`: the edge's option, or a random one where the edge is past them or none.
fn pick<T: Copy>(cx: &mut Cx, edge: Option<usize>, options: &[T]) -> T {
    match edge {
        Some(e) if e < options.len() => options[e],
        _ => options[cx.rng.randrange_to(options.len() as i64) as usize],
    }
}

/// A form as form_construct leaves it, or as an earlier making does (made, maybe open, with its
/// frame surfaces, caption buttons and scroll bars, which the making releases first).
fn form(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    engine_window_drawing::jgl(cx)?;
    let a = place(cx, 0x574)?;
    let mut data = vec![0u8; 0x574];
    let t = table(cx, &[(0, "thiscall1"), (8, "thiscall0"), (0x10, "thiscall0"), (0x1C, "window_detach_bar"), (0x120, "window_is_form"), (0x134, "thiscall0"), (0x18, "window_is_form")])?;
    pack_into("<I", &mut data, 0, &[t]);
    pack_into("<I", &mut data, 0x134, &[cx.places["control_list_vtable"]]);
    pack_into("<I", &mut data, 0xB0, &[a]);
    let made = match edge {
        Some(e) => e != 0,
        None => cx.rng.randrange_to(2) != 0,
    };
    let style = if made { 4 | cx.rng.randrange_to(2) } else { 0 };
    pack_into("<I", &mut data, 0xA0, &[style]);
    pack_into("<I", &mut data, 0x220, &[if made { 2 } else { 0 }]);
    data[0xBC..0xBC + 0x60].copy_from_slice(&engine_windows::empty_regions(cx));
    pack_into("<I", &mut data, 0x274, &[cx.places["form_surface_vtable"]]);
    if made {
        let owned_vt = table(cx, &[(0, "thiscall1"), (0xC, "thiscall1")])?;
        for i in 0..4 {
            let o = place(cx, 0x2B8)?;
            cx.st.write(o, &[0; 0x2B8]);
            cx.st.write(o, &d(owned_vt));
            pack_into("<I", &mut data, 0x11C + 4 * i, &[o]);
        }
    }
    cx.st.write(a, &data);
    let keys = engine_windows::keys(cx);
    keys.lifetime_hover = (0, 0);
    keys.lifetime_input = (0, 0);
    keys.lifetime_references = vec![0, a];
    // In some states the heap runs out at one of the making's allocations (its four frame
    // surfaces and a form's background surface), which it answers with 4.
    cx.ctx.allocation_limit = Some(cx.rng.choice(&[0, 1, 2, 3, 4, 5, M32, M32, M32, M32, M32, M32, M32, M32, M32, M32]));
    Ok(a)
}

/// A made window with its array of children and its ring of controls (engine_windows' focus
/// ring), which the new window joins (window_add_child, flag 0x100000's
/// window_register_control).
fn parent(cx: &mut Cx) -> R<i64> {
    engine_windows::value(cx, "window-focus-ring", None)?;
    let a = engine_windows::keys(cx).control_parent;
    write_table(cx, a, &[(8, "thiscall0"), (0x0C, "thiscall4")])?;
    cx.st.write(a + 0x9C, &d(0));
    let framed = if cx.rng.randrange_to(2) != 0 { 2 } else { 0 };
    cx.st.write(a + 0xA0, &d(5 | framed));
    cx.st.write(a + 0xB0, &d(a));
    cx.st.write(a + 0x1AC, &words(&[8, 24, 632, 472]));
    cx.st.write(a + 0x1BC, &words(&[0, 0, 640, 480]));
    if word(cx, a + 0x224) == 0 {
        let array = place(cx, 40)?;
        cx.st.write(array, &[0; 40]);
        cx.st.write(a + 0x224, &words(&[array, 10, 0]));
    }
    Ok(a)
}

fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    match base {
        "create-refreshed" => {
            // The window refreshed with the new one (+0x15c), whose height (slot 0x174) the
            // client area leaves room for and which is told of the making (slot 0x170), or none.
            // Every caller of window_create passes none: a 0 or a register it cleared
            // (0x0047b858, 0x0047e6c9, 0x00486734, 0x004971c8, 0x004fd0f8, 0x005230b4, 0x0053ac0d,
            // 0x005574d1, 0x0058c91f, 0x005cf66d), and window_set_rect (0x0060221e) forwards its
            // sixth, which its callers all pass 0; window_create_base has only window_create's.
            if matches!(cx.ctx.function.as_str(), "window_create" | "window_create_base") || pick(cx, edge, &[0, 0, 1]) == 0 {
                return int(0);
            }
            let hook = place(cx, 20)?;
            cx.st.write(hook, &[0; 20]);
            write_table(cx, hook, &[(0x170, "create_refreshed_told"), (0x174, "drawing_height")])?;
            let inset = cx.rng.choice(&[0, 8, 20]);
            cx.st.write(hook + 16, &d(inset));
            int(hook)
        }
        // The roots' count, the manager's. At the most there can be (MAX_PARENTS) the making
        // ends the program, which the tester's exit stub cannot: the original would go on past it.
        "create-root-count" => engine_windows::value(cx, "window-manager-count", None),
        "create-host" => {
            // The window the host window takes its frame from (window_set_host): none before
            // the main screen sets it, then the main screen's.
            if pick(cx, edge, &[0, 1]) == 0 {
                return int(0);
            }
            int(parent(cx)?)
        }
        "form-creating" => int(form(cx, edge)?),
        "create-x" | "create-y" => {
            // A place on the screen or in the parent, or from its far side.
            let at: i64 = pick(cx, edge, &[0, 40, 300, -1, -200]);
            if at < 0 {
                reached(cx, if base == "create-y" { "s1" } else { "s0" }, "the controls' makings forward their callers' place (0x00614ac4, 0x00616862, 0x0061c9a1, 0x0061e04d, 0x0061f6b7), and window_set_rect its rectangle's (0x0060221e), with no check; window_create_base counts a negative one from the far side");
            }
            int(at & M32)
        }
        "create-size" => int(pick(cx, edge, &[1, 120, 640])),
        "create-title" => {
            let choice = pick(cx, edge, &[0, 1, 2]);
            if choice == 0 {
                return int(0);
            }
            let text: &[u8] = [&b""[..], &b"Title"[..]][choice - 1];
            int(string(cx, text)?)
        }
        "create-flags" => {
            // Creation flags that the callers pass: framed (0x11, 0x411, a title's 0x10), drawn
            // in their parent (0x20, 0x8020), unframed (0x80), a client size (0x800), scroll bars
            // (4, 8, their own 0x40), a control (0x100000), sprites' frames (0x30000000), a
            // background surface (0x40000000), 16 bits (0x80000000), at the back (0x2000000),
            // through the parent (0x80000).
            let base_flags: i64 = pick(cx, edge, &[0x11, 0x411, 0x10, 0x20, 0x80, 0x8020, 0x80000, 0]);
            // Scroll bars are the window's own (0x40): the tester cannot follow a bar that
            // scroll_bar_construct makes into its vtable's methods.
            let extra = cx.rng.choice(&[0, 0, 0x44, 0x48, 0x4C, 0x800, 0x84C, 0x100000, 0x30000000, 0x40000000, 0x80000000, 0x2000000]);
            let mut flags = base_flags | extra;
            if extra & 0xF2000000 != 0 {
                reached(cx, "s5", "the controls' makings forward their callers' flags with 0x100000 (0x00614a88, 0x00616821, 0x0061c965, 0x0061e011, 0x0061f67a) and the popups' runs theirs with 0x10000000 and 0x800 (0x00611684, 0x00611738), unchecked");
            }
            // The parent, which the next argument gives: controls have one.
            let of = if cx.rng.randrange_to(3) == 0 { 0 } else { parent(cx)? };
            cx.ctx.set(CreateParent(of));
            if flags & 0x100000 != 0 && of == 0 {
                flags &= !0x100000;
            }
            int(flags & M32)
        }
        "create-parent" => int(cx.ctx.get::<CreateParent>().unwrap().0),
        "create-frame" => {
            // The frame's sizes a caller passes (title, border, bottom), or none.
            if pick(cx, edge, &[0, 1]) == 0 {
                return int(0);
            }
            let a = place(cx, 12)?;
            let sizes = cx.rng.choice(&[[24, 8, -1], [35, 3, 3], [35, 0, 0], [35, 1, 3]]);
            cx.st.write(a, &words(&sizes));
            int(a)
        }
        "create-frame-defaults" => {
            // The frame sprites that start-up loads (0x0054d3e0), or none yet.
            let loaded = pick(cx, edge, &[0, 1]) == 1;
            let mut list = [0; 11];
            for s in &mut list {
                *s = if loaded { drawing::value_int(cx, "drawing-sprite", Some(2))? } else { 0 };
            }
            Ok(Val::Bytes(whole(&words(&list))))
        }
        _ => panic!("engine_window_create: no kind {base}"),
    }
}

pub fn module() -> Module {
    let mut names = engine_window_drawing::guests();
    names.extend_from_slice(&["window_detach_bar", "create_refreshed_told"]);
    const KINDS: [(&str, i64); 12] = [
        ("create-refreshed", 2), ("create-root-count", 2), ("create-host", 2), ("form-creating", 4), ("create-x", 5), ("create-y", 5), ("create-size", 3),
        ("create-title", 3), ("create-flags", 8), ("create-parent", 1), ("create-frame", 2), ("create-frame-defaults", 2),
    ];
    let kinds = KINDS.iter().map(|(b, e)| kind(b, *e, &names)).collect();
    let mut m = crate::common::module("engine_window_create", kinds, |cx, k: &Kind, edge| {
        hold_allocations(cx);
        value(cx, k.base, edge)
    });
    m.stubs = Some(|| Contribution {
        module: "ui.engine_window_create",
        callbacks: vec![(
            "create_refreshed_told".to_owned(),
            // refreshed_with's slot 0x170 (the new window): 0, as the made windows the fixture
            // passes answer; an error would be returned.
            g(1, l(&["xor eax, eax", "ret 4"])).this().returns(answers::one_of(&[0], "the fixture's refreshed window accepts the new one")),
        )],
        ..Contribution::default()
    });
    m
}
