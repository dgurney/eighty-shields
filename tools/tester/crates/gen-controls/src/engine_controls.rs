//! The kinds of reachable engine geometry and hit-region tables. Their makers of
//! region maps, rectangles and scroll bars are in gen-engine's engine_regions, whose windows use
//! them.

use civ3_gen::args::{Kind, Val};
use civ3_gen::pack::pack_into;
use civ3_gen::state::M32;
use civ3_gen_core::registry::{KindDecl, Module, ReachedArg};
use civ3_gen_engine::common::*;
use civ3_gen_engine::engine_regions::{engine_rect, regions, scrollbar, RectQuery, RegionQuery, Regions, ScrollBounds};
use civ3_gen_world::cx::Cx;

use crate::ui_parts::begin;

struct DeleteFlags(i64);

/// `engine-output` and the like: a local of the callers, `size` bytes of it, of random bytes.
fn output(cx: &mut Cx, size: usize) -> R<i64> {
    let a = place(cx, size as i64)?;
    let bytes = cx.rng.randbytes(size);
    cx.st.write(a, &bytes);
    Ok(a)
}

pub fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    match base {
        "engine-region-id" => {
            let e = edge_or_randrange(cx, edge, 6);
            int([-1, 0, 1, 7, 15, 38][e] & M32)
        }
        "engine-region-detail" => int(edge_or_randrange(cx, edge, 2) as i64),
        "engine-output-required" => int(output(cx, 4)?),
        "engine-rect-output-required" => int(output(cx, 16)?),
        "engine-region-delete-flags" => int(cx.ctx.get::<DeleteFlags>().unwrap().0),
        "engine-region-entry" => {
            let flags = 3;
            let count = 3;
            let block = place(cx, 4 + count * 32)?;
            let obj = block + 4;
            cx.st.write(block, &d(count));
            for i in 0..count {
                let text = b"engine tooltip\0";
                let tooltip = if cx.rng.randrange_to(2) != 0 { place(cx, text.len() as i64)? } else { 0 };
                if tooltip != 0 {
                    cx.st.write(tooltip, text);
                }
                let mut one = [0u8; 32];
                pack_into("<I", &mut one, 0, &[cx.places["region_entry_vtable"]]);
                pack_into("<4iIII", &mut one, 4, &[10, 20, 30, 40, 0, 1, tooltip]);
                cx.st.write(obj + i * 32, &one);
            }
            cx.ctx.set(DeleteFlags(flags));
            int(obj)
        }
        "engine-scrollbar" => int(scrollbar(cx, edge)?),
        "engine-scroll-position" => {
            let ScrollBounds(low, high) = *cx.ctx.get::<ScrollBounds>().unwrap();
            let positions = [low - 1, low, (low + high).div_euclid(2), high, high + 1, 0];
            int(edge_or_choice(cx, edge, &positions) & M32)
        }
        "engine-regions" => int(regions(cx, edge, Regions::Plain)?),
        "engine-regions-cleared" => int(regions(cx, edge, Regions::Cleared)?),
        "engine-regions-adding" => int(regions(cx, edge, Regions::Adding)?),
        "engine-regions-growing" => int(regions(cx, edge, Regions::Growing)?),
        "engine-region-x" => int(cx.ctx.get::<RegionQuery>().unwrap().0 & M32),
        "engine-region-y" => int(cx.ctx.get::<RegionQuery>().unwrap().1 & M32),
        "engine-rect" => int(engine_rect(cx, edge)?),
        "engine-rect-x" => int(cx.ctx.get::<RectQuery>().unwrap().0 & M32),
        "engine-rect-y" => int(cx.ctx.get::<RectQuery>().unwrap().1 & M32),
        "engine-output" => {
            if edge == Some(0) || edge.is_none() && cx.rng.randrange_to(4) == 0 {
                return int(0);
            }
            int(output(cx, 4)?)
        }
        _ => panic!("engine_controls: no kind {base}"),
    }
}

fn signed32(v: i64) -> i64 {
    v as u32 as i32 as i64
}

pub const MOUSE_WHY: &str = "captured pointer dispatch at0x605890..0x605e40 forwards translated client coordinates; window_to_client subtracts the window origin without clipping, including positions outside its rectangle";

pub fn mouse_x(v: i64) -> bool {
    (-257..=1280).contains(&signed32(v))
}

pub fn mouse_y(v: i64) -> bool {
    (-257..=1024).contains(&signed32(v))
}

const WHEEL_WHY: &str = "the slot 0x64 of the window under the pointer (engine_sink_wheel, civ3/engine/event_sink.cpp) gets a WM_MOUSEWHEEL's delta and position: on_wheel (hle/src/user32.cpp) sends only whole notches, 120 each, and the mouse's place on the screen";

fn reached_args() -> Vec<ReachedArg> {
    let mut out = Vec::new();
    out.extend([
        // A button's slot 0x80, the right button's press.
        ReachedArg { function: "button_show_tip_now", input: "s0", test: mouse_x, why: MOUSE_WHY },
        ReachedArg { function: "button_show_tip_now", input: "s1", test: mouse_y, why: MOUSE_WHY },
        ReachedArg {
            function: "button_show_tip_now",
            input: "g:scroll_bar_width",
            test: |v| v == 20,
            why: "scroll_bar_defaults_large (0x0054caf0) gives it the large thumb's sprite's width (0x00b3ef20), the art's 20, as ui_styles_init (0x0054cc30) and the screens that make large bars leave it; scroll_bar_defaults_small (0x0054cb90) the small one's",
        },
        ReachedArg {
            function: "window_focus_next",
            input: "g:focus_lost",
            test: |v| v == 0,
            why: "the image's 0 until a focus moves, and window_focus (civ3/ui/window.cpp) writes it the control that had the focus, none (0) where none had; window_focus_next itself writes it before it reads it",
        },
        ReachedArg {
            function: "list_box_wheel",
            input: "s0",
            test: |v| {
                let s = signed32(v);
                s != 0 && s % 120 == 0 && i16::try_from(s).is_ok()
            },
            why: WHEEL_WHY,
        },
        ReachedArg { function: "list_box_wheel", input: "s1", test: mouse_x, why: WHEEL_WHY },
        ReachedArg { function: "list_box_wheel", input: "s2", test: mouse_y, why: WHEEL_WHY },
    ]);
    for function in ["rect_contains", "region_map_at", "region_map_at_rect"] {
        out.push(ReachedArg { function, input: "s0", test: mouse_x, why: MOUSE_WHY });
        out.push(ReachedArg { function, input: "s1", test: mouse_y, why: MOUSE_WHY });
    }
    out.extend([
        ReachedArg {
            function: "region_map_add",
            input: "s0",
            test: |v| v == M32 || (0..=38).contains(&v),
            why: "surface_render_text_run passes hypertext_count-1 at0x5fed8d/0x5feed9; LINK increments the counter and adds only below40, while a first DROPLINK may leave count0",
        },
        ReachedArg {
            function: "region_map_add",
            input: "s2",
            test: |v| (-256..=1024).contains(&signed32(v)),
            why: "surface_render_text_run0x5fed8d/0x5feed9 passes the current text pen x without a clamp; centered and right-aligned text can start left of its rectangle",
        },
        ReachedArg {
            function: "region_map_add",
            input: "s3",
            test: |v| (-256..=768).contains(&signed32(v)),
            why: "the text renderer passes its computed pen y at0x5fed8d/0x5feed9; vertical alignment subtracts text height without clipping the resulting coordinate",
        },
        ReachedArg {
            function: "region_map_add",
            input: "s4",
            test: |v| (0..=1024).contains(&v),
            why: "0x5fed8d/0x5feed9 pass the measured text advance, including empty labels, and city-form0x418ce9 passes right-left from its layout rectangle without a size clamp",
        },
        ReachedArg {
            function: "region_map_add",
            input: "s5",
            test: |v| (0..=768).contains(&v),
            why: "0x418ce9 passes bottom-top of the layout rectangle without rejecting an empty rectangle; the markup calls pass the selected font's computed line height",
        },
        ReachedArg {
            function: "region_map_reset",
            input: "s0",
            test: |v| [1, 4, 10, 16, 80].contains(&v),
            why: "0x614ade passes the popup choice count, with no further cap; popup_show skips the choice control only when its count is zero",
        },
        ReachedArg {
            function: "scroll_bar_set_position",
            input: "s0",
            test: |v| (-2..=128).contains(&signed32(v)),
            why: "preferences forwards saved music/effects volume to the sliders at0x5882e0; sound_set_up obtains those signed values from INI without clamping",
        },
        ReachedArg {
            function: "scroll_bar_set_range",
            input: "s1",
            test: |v| [-1, 0, M32].contains(&v),
            why: "list_box_attach/list_box_refresh's scroll_ranges passes rows.count()-1, including an empty list with its vertical scrollbar;0x62407e also directly passes0/0 (civ3/ui/list_box.cpp)",
        },
    ]);
    out
}

fn kinds() -> Vec<KindDecl> {
    const PLAIN: [(&str, i64); 17] = [
        ("engine-regions", 8), ("engine-region-x", 1), ("engine-region-y", 1), ("engine-rect", 8), ("engine-rect-x", 1), ("engine-rect-y", 1), ("engine-output", 2),
        ("engine-output-required", 1), ("engine-rect-output-required", 1), ("engine-region-id", 6), ("engine-region-detail", 2),
        ("engine-scroll-position", 6), ("engine-regions-cleared", 8), ("engine-regions-adding", 8), ("engine-regions-growing", 8), ("engine-region-entry", 4),
        ("engine-region-delete-flags", 1),
    ];
    let mut out: Vec<KindDecl> = PLAIN.iter().map(|(b, e)| KindDecl::new(b, *e)).collect();
    out.push(kind("engine-scrollbar", 6, &["thiscall0"]));
    out
}

pub fn module() -> Module {
    let mut m = civ3_gen_engine::common::module("engine_controls", kinds(), |cx, k: &Kind, edge| {
        begin(cx, k);
        value(cx, k.base, edge)
    });
    m.reached_args = reached_args();
    m
}
