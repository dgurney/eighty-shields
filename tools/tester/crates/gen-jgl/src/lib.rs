//! The overrides suite's worlds of jgl.dll's objects, for the tests of its hand-written
//! functions (jgl/overrides.toml), which run in jgl's image in the tester (harness::JGL,
//! image_place): a kind of each object the functions take, made as jgl's own code leaves it,
//! each file's comment saying how the game makes it.
//!
//! - objects.rs: the objects' base and the list of every one of them;
//! - palette.rs: the palette object and its arguments;
//! - sprite.rs: the sprite object and its makes' arguments;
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
pub mod font;
pub mod graphsy;
pub mod objects;
pub mod palette;
pub mod sprite;
pub mod win32;

use civ3_gen::args::{Kind, Val};
use civ3_gen::harness::GenError;
use civ3_gen_core::registry::{CopyRule, KindDecl, Loop, Module};
use civ3_gen_world::cx::Cx;

/// The kinds in the order a state makes them: an object's arguments (sizes, ranges) before
/// what is made of them, the objects before the list that holds them.
const ORDER: &[&str] = &[
    "jgl-index", "jgl-count", "jgl-size", "jgl-bits", "jgl-pixels-or-null", "jgl-make-flag", "jgl-seed",
    "jgl-random-limit", "jgl-gdi-palette", "jgl-palette", "jgl-palette-or-null", "jgl-palette-memory", "jgl-holder",
    "jgl-rgb-out", "jgl-rgb-in", "jgl-quads", "jgl-sprite", "jgl-sprite-new", "jgl-sprite-memory", "jgl-graphsy",
    "jgl-graphsy-memory", "jgl-graphsy-member", "jgl-screen", "jgl-event-sink", "jgl-window", "jgl-changer",
    "jgl-activated", "jgl-key", "jgl-message", "jgl-wparam", "jgl-lparam", "jgl-palette-holder",
    "jgl-palette-holder-made", "jgl-display-modes", "jgl-display-records", "jgl-display-records-listed",
    "jgl-mode-index", "jgl-mode-width", "jgl-mode-height", "jgl-classic-width", "jgl-classic-height", "jgl-refresh",
    "jgl-dc", "jgl-deletable", "jgl-present-rect", "jgl-x", "jgl-y", "jgl-wheel", "jgl-mouse-keys", "jgl-hpalette",
    "jgl-font", "jgl-font-path", "jgl-font-face", "jgl-font-text", "jgl-font-length", "jgl-measuring-dc", "jgl-object",
    "jgl-object-node", "jgl-node-flag", "jgl-delete-flags", "jgl-objects", "jgl-object-list",
];

/// The kinds that make palettes, sprites and the list, whose tests copy their classes' methods.
const PALETTES: &[&str] = &["jgl-palette", "jgl-palette-or-null", "jgl-object", "jgl-objects", "jgl-object-list", "jgl-sprite"];
const SPRITES: &[&str] = &["jgl-sprite", "jgl-sprite-new", "jgl-sprite-memory"];
const LISTS: &[&str] = &["jgl-objects", "jgl-object-list"];

fn value(cx: &mut Cx, k: &Kind, edge: Option<usize>) -> Result<Val, GenError> {
    let base = k.base;
    if objects::KINDS.iter().any(|(b, _)| *b == base) {
        objects::value(cx, base, edge)
    } else if sprite::KINDS.iter().any(|(b, _)| *b == base) {
        sprite::value(cx, base, edge)
    } else {
        palette::value(cx, base, edge)
    }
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
        .map(|(base, edges)| KindDecl::new(base, *edges))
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
            ],
            ..Module::default()
        },
        graphsy::module(),
        font::module(),
    ]
}
