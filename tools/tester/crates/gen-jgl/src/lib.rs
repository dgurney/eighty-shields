//! The overrides suite's worlds of jgl.dll's objects, for the tests of its hand-written
//! functions (jgl/overrides.toml), which run in jgl's image in the tester (harness::JGL,
//! image_place): a kind of each object the functions take, made as jgl's own code leaves it,
//! each file's comment saying how the game makes it.
//!
//! - objects.rs: the objects' base and the list of every one of them;
//! - palette.rs: the palette object and its arguments;
//! - sprite.rs: the sprite object and its makes' arguments;
//! - surface.rs: the surface, and the rectangles, coordinates, colours and tables of its draws;
//! - graphsy.rs: the library object (`jgl-graphsy`), its window, its procedure's messages, the
//!   display's modes, Present's screen, the exe's event sink and palette holders, the measuring
//!   context; win32.rs: the Win32 functions they call and the exe's methods they call through
//!   vtables, which the tester's platform (tools/tester/platform/jgl_*.cpp) calls as the
//!   originals do;
//! - font.rs: the font object (`jgl-font`) and what its slots are given.
//!
//! An object's vtable is the image's (common::vtable), whose slots the kinds give the copies
//! of the methods its class's tests reach (`copies` below: registry::CopyRule, by their names
//! in jgl/overrides.toml). A global of jgl's data is named in its [globals] and set by an
//! override's `globals`, as the exe's are. The modules share one order of their kinds (`ORDER`,
//! this module's, the first of the slot's), in which the list of objects is made last, of the
//! objects the other kinds made; graphsy's and the font's kinds follow their arguments' links
//! in their hooks, after every kind is made.

pub mod common;
pub mod draw;
pub mod font;
pub mod graphsy;
pub mod objects;
pub mod palette;
pub mod sprite;
pub mod surface;
pub mod win32;

use civ3_gen::args::{Kind, Val};
use civ3_gen::harness::GenError;
use civ3_gen_core::registry::{CopyRule, Hook, KindDecl, Loop, Module};
use civ3_gen_world::cx::Cx;

/// The kinds in the order a state makes them: an object's arguments (sizes, ranges) before
/// what is made of them, the objects before the list that holds them.
const ORDER: &[&str] = &[
    "jgl-index", "jgl-count", "jgl-size", "jgl-bits", "jgl-pixels-or-null", "jgl-make-flag", "jgl-seed",
    "jgl-random-limit", "jgl-gdi-palette", "jgl-palette", "jgl-palette-or-null", "jgl-palette-memory", "jgl-holder",
    "jgl-rgb-out", "jgl-rgb-in", "jgl-quads", "jgl-sprite", "jgl-sprite-new", "jgl-sprite-memory", "jgl-surface",
    "jgl-surface-or-null", "jgl-surface-memory", "jgl-surface-drawn", "jgl-global-palette", "jgl-level", "jgl-scale",
    "jgl-scale-unit", "jgl-rect", "jgl-rect-or-null", "jgl-rect-out", "jgl-x", "jgl-y", "jgl-masked-x", "jgl-masked-y", "jgl-extent", "jgl-count-locks",
    "jgl-colour", "jgl-percent", "jgl-key", "jgl-create-size", "jgl-byte-table-or-null", "jgl-shade-table",
    "jgl-pixel-table", "jgl-shades", "jgl-row-count", "jgl-pixels", "jgl-graphsy", "jgl-graphsy-memory",
    "jgl-graphsy-member", "jgl-screen", "jgl-event-sink", "jgl-window", "jgl-changer", "jgl-activated",
    "jgl-virtual-key", "jgl-message", "jgl-wparam", "jgl-lparam", "jgl-palette-holder", "jgl-palette-holder-made",
    "jgl-display-modes", "jgl-display-records", "jgl-display-records-listed", "jgl-mode-index", "jgl-mode-width",
    "jgl-mode-height", "jgl-classic-width", "jgl-classic-height", "jgl-refresh", "jgl-dc", "jgl-deletable",
    "jgl-present-rect", "jgl-mouse-x", "jgl-mouse-y", "jgl-wheel", "jgl-mouse-keys", "jgl-hpalette", "jgl-font",
    "jgl-font-path", "jgl-font-face", "jgl-font-text", "jgl-font-length", "jgl-measuring-dc", "jgl-font-memory",
    "jgl-font-base", "jgl-font-holder", "jgl-object", "jgl-object-node", "jgl-node-flag", "jgl-delete-flags",
    "jgl-objects", "jgl-object-list",
];

/// The kinds that make palettes, sprites and the list, whose tests copy their classes' methods.
const PALETTES: &[&str] = &[
    "jgl-palette", "jgl-palette-or-null", "jgl-object", "jgl-objects", "jgl-object-list", "jgl-sprite", "jgl-surface",
    "jgl-surface-or-null", "jgl-surface-drawn", "jgl-global-palette",
];
const SURFACES: &[&str] = &["jgl-surface", "jgl-surface-or-null", "jgl-surface-drawn"];
const SPRITES: &[&str] = &["jgl-sprite", "jgl-sprite-new", "jgl-sprite-memory"];
const LISTS: &[&str] = &["jgl-objects", "jgl-object-list"];

fn value(cx: &mut Cx, k: &Kind, edge: Option<usize>) -> Result<Val, GenError> {
    let base = k.base;
    if objects::KINDS.iter().any(|(b, _)| *b == base) {
        objects::value(cx, base, edge)
    } else if sprite::KINDS.iter().any(|(b, _)| *b == base) {
        sprite::value(cx, base, edge)
    } else if draw::KINDS.iter().any(|(b, _)| *b == base) {
        draw::value(cx, base, edge)
    } else if surface::KINDS.iter().chain(&surface::ROW_KINDS).any(|(b, _)| *b == base) {
        surface::value(cx, k.text, edge)
    } else {
        palette::value(cx, base, edge)
    }
}

/// The surface's slots' functions, each once (two pairs of slots share theirs).
fn surface_names() -> &'static [&'static str] {
    let mut out: Vec<&'static str> = Vec::new();
    for (_, n) in &surface::SLOTS {
        if !out.contains(n) {
            out.push(n);
        }
    }
    Box::leak(out.into_boxed_slice())
}

fn names(slots: &'static [(i64, &'static str)]) -> &'static [&'static str] {
    Box::leak(slots.iter().map(|(_, n)| *n).collect::<Vec<_>>().into_boxed_slice())
}

pub fn modules() -> Vec<Module> {
    let kinds = objects::KINDS
        .iter()
        .chain(&palette::KINDS)
        .chain(&palette::GDI_KINDS)
        .chain(&sprite::KINDS)
        .chain(&surface::KINDS)
        .chain(&surface::ROW_KINDS)
        .chain(&draw::KINDS)
        .map(|(base, edges)| {
            let d = KindDecl::new(base, *edges);
            let d = if matches!(*base, "jgl-shade-table" | "jgl-pixel-table" | "jgl-shades") { d.wide() } else { d };
            if matches!(*base, "jgl-x" | "jgl-y" | "jgl-extent" | "jgl-colour" | "jgl-key" | "jgl-create-size") { d.param() } else { d }
        })
        .collect();
    vec![
        Module {
            name: "jgl",
            kinds,
            looping: Some(Loop::Order(ORDER)),
            value: Some(value),
            copies: vec![
                CopyRule { slot: "jgl_palette", names: names(&palette::SLOTS), bases: PALETTES },
                CopyRule { slot: "jgl_sprite", names: names(&sprite::SLOTS), bases: SPRITES },
                CopyRule { slot: "jgl_object", names: names(&objects::NODE_SLOTS), bases: LISTS },
                CopyRule { slot: "jgl_surface", names: surface_names(), bases: SURFACES },
                CopyRule { slot: "jgl_sprite_draw", names: names(&sprite::DRAW_SLOTS), bases: &["jgl-surface-drawn"] },
            ],
            hooks: vec![Hook { slot: "jgl", when: draw::hooked, run: draw::hook }],
            ..Module::default()
        },
        graphsy::module(),
        font::module(),
    ]
}
