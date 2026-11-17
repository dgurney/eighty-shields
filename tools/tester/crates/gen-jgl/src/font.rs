//! jgl.dll's font object (jgl/include/jgl/font.h, vtable 0x100688ac, 0x24 bytes) and what its
//! slots are given, as the exe's fonts (civ3/engine/fonts.cpp) make and use it.
//!
//! - jgl-font: the object. graphsy slot 0x74 makes it of jgl's heap, which gives new blocks
//!   zeroed (jgl/crt.cpp, docs/re/departures.md, "jgl.dll's new blocks"), and its constructor
//!   (0x1003c190) sets its vtable, its holder, its jgl object base (whose vtable 0x100688c0 is
//!   at +0x08; object_construct sets nothing else of it, so +0x0c keeps the heap's 0) and its
//!   +0x10, flags, font, +0x1c and resource to 0; the base is in the list of every jgl object
//!   (objects.rs), live. The exe makes one per font it makes,
//!   and gives it one of two slots at once: font_create (0x0062b660) slot 0x08, with "Times New
//!   Roman", 12 and no style (fonts_initialize's, the only caller's); font_create_file
//!   (0x0062b6b0) slot 0x04, with "LSANS.TTF", "Lucida Sans", a size of 6 to 42 and any of
//!   the three styles' bits (the exe's tests' kinds of the same, gen-engine's engine_fonts.rs),
//!   which installs the file and gives slot 0x08 the same face, size and style. Its holder is
//!   the exe's font's +0x04 (a DrawingFont of 0x20 bytes), whose font_release (0x0062b710) set
//!   its metrics to 0 and its extra height to -1 before the make; its first dword the font,
//!   which font_create stores before it calls the slot. Its vtable holds the copies of the slots
//!   its own slots call (0x08 and 0x0c, which slot 0x04 calls), 0 in the others. Its parameter
//!   names the stages a slot is given (`Stage`):
//!   - `new`: slot 0x04's, as the constructor left it;
//!   - `creating`: slot 0x08's, as the constructor left it or as slot 0x04 left it after it
//!     installed the file (its flags' bit 0 set, its resource the file's name);
//!   - none: the measures' and the release's: after slot 0x08, with its font or none (a font
//!     not made), its file installed or not, or after a slot 0x04 that did not install the
//!     file (its resource freed and cleared).
//! - jgl-font-path, jgl-font-face: slot 0x04's file and face, and slot 0x08's face (either).
//! - jgl-font-text: the text whose width slot 0x10 gives: its only callers, font_text_width's
//!   and font_text_width_n's (0x0062b750, 0x0062b790), return 0 for none before they call it,
//!   and jgl's surfaces draw in the font's HFONT itself (jgl/surface.cpp, select_font).
//!   jgl-font-length: its length or less (font_text_width_n's count, which it bounds by the
//!   text's length: the hook's).
//! - jgl-measuring-dc: the fonts' measuring context while fonts are made and measured: the one
//!   graphsy slot 0xb8 opened (fonts_initialize opens it first and fails without it).
//! - jgl-font-memory: the new block of 0x24 bytes that the constructor is called on, operator
//!   new's in graphsy slot 0x74 (0x1003bf20), its only caller: zeroed.
//! - jgl-font-base: a font's jgl object base (+0x08), which the base's vtable's slot 0
//!   (0x1003c710) is called on: the list's delete of every object (0x10001410) and graphsy's
//!   delete of an object (slot 0x88) call each object's slot 0 through it.
//! - jgl-font-holder: the exe's font's +0x04 that graphsy slot 0x74 and the constructor are
//!   given, after font_release (civ3/engine/fonts.cpp), which zeroes its metrics, sets its extra
//!   height to -1, and deletes its jgl font, whose pointer it leaves (or none, before the first
//!   make), which the constructor only keeps; and for a surface's select_font (slot 0xa8,
//!   jgl/surface.cpp), whose only callers pass a made font's (the exe's font's +0x04, whose
//!   first dword the font is: surface_set_font, civ3/engine/drawing.cpp), a made font's.

use civ3_gen::args::{Kind, Val};
use civ3_gen::harness::{image_place, GenError, GenResult};
use civ3_gen::state::Sparse;
use civ3_gen_core::registry::{CopyRule, Hook, KindDecl, Module, Phase};
use civ3_gen_world::cx::Cx;

use crate::win32::GDI_BASE;

const SIZE: i64 = 0x24;
const OBJECT_VTABLE: i64 = 0x100688c0;
const FLAGS: usize = 0x14;
const FONT: usize = 0x18;
const RESOURCE: usize = 0x20;
const INSTALLED: i64 = 1;
/// What jgl's heap gives a new block's bytes.
const FILL: u8 = 0;
/// The exe's font (DrawingFont), whose +0x04 is the holder.
const DRAWING_FONT: i64 = 0x20;

/// The slots of the font's vtable that its slots call, and their copies.
const SLOTS: [(i64, &str); 2] = [(0x08, "copy:font_object_create"), (0x0c, "copy:font_object_release")];
const COPIED: [&str; 2] = ["font_object_create", "font_object_release"];

const PATH: &[u8] = b"LSANS.TTF\0";
/// The resource's name that slot 0x04 makes of the path: its last four characters cut, and
/// ".fot".
const RESOURCE_NAME: &[u8] = b"LSANS.fot\0";
const FACES: [&[u8]; 2] = [b"Lucida Sans\0", b"Times New Roman\0"];
const TEXTS: [&[u8]; 6] = [b"\0", b"one\0", b"one two\0", b"two  spaces\0", b"longword followed by small words\0", b"1234567890\0"];

#[derive(Clone, Copy, PartialEq)]
enum Stage {
    New,
    Installed,
    Made,
    MadeInstalled,
    NotMade,
    NotInstalled,
}
const STAGES: i64 = 5;

fn stages(text: &str) -> &'static [Stage] {
    use Stage::*;
    match text.split_once(':').map_or("", |(_, p)| p) {
        "new" => &[New],
        "creating" => &[New, Installed],
        "" => &[Made, MadeInstalled, NotMade, NotInstalled, Made],
        p => panic!("no jgl-font stages {p}"),
    }
}

fn d(v: i64) -> [u8; 4] {
    (v as u32).to_le_bytes()
}

fn string(cx: &mut Cx, text: &[u8]) -> Result<i64, GenError> {
    let at = cx.lay.place(cx.rng, text.len() as i64, 1)?;
    cx.st.write(at, text);
    Ok(at)
}

fn font(cx: &mut Cx, k: &Kind, edge: Option<usize>) -> Result<i64, GenError> {
    Ok(font_of(cx, stages(k.text), edge)?.0)
}

/// A font of one of `stages`, live: its address and its holder's.
fn font_of(cx: &mut Cx, stages: &[Stage], edge: Option<usize>) -> Result<(i64, i64), GenError> {
    let stage = match edge {
        Some(e) => stages[e % stages.len()],
        None => cx.rng.choice(stages),
    };
    let at = cx.lay.place(cx.rng, SIZE, 4)?;
    // The exe's font, its holder at its +0x04: the font, the extra height and the metrics.
    let drawing = cx.lay.place(cx.rng, DRAWING_FONT, 4)?;
    let holder = drawing + 4;
    let made = matches!(stage, Stage::Made | Stage::MadeInstalled);
    let metrics: [i64; 5] = if made {
        let ascent = cx.rng.randint(1, 64);
        let descent = cx.rng.randint(0, 15);
        let internal = cx.rng.randint(0, 7);
        let external = cx.rng.randint(0, 3);
        [ascent + descent + external, ascent - internal, internal, ascent, descent]
    } else {
        [0, 0, cx.rng.randint(0, 7), 0, 0]
    };
    let mut h = vec![d(at), d(-1)];
    h.extend(metrics.iter().map(|v| d(*v)));
    cx.st.write(holder, &h.concat());
    let vtable = {
        let mut t = vec![0u8; 0x14];
        for (offset, name) in SLOTS {
            t[offset as usize..offset as usize + 4].copy_from_slice(&d(cx.guests[name].entry()));
        }
        let v = cx.lay.place(cx.rng, 0x14, 4)?;
        cx.st.write(v, &t);
        v
    };
    let mut data = Sparse::new(SIZE as usize);
    data.put(0, &[FILL; SIZE as usize]);
    data.put_u32(0, vtable);
    data.put_u32(4, holder);
    data.put_u32(8, image_place(OBJECT_VTABLE));
    for f in [0x10, FLAGS, FONT, 0x1c, RESOURCE] {
        data.put_u32(f, 0);
    }
    if matches!(stage, Stage::Installed | Stage::MadeInstalled) {
        data.put_u32(FLAGS, INSTALLED);
        data.put_u32(RESOURCE, string(cx, RESOURCE_NAME)?);
    }
    if made {
        data.put_u32(FONT, GDI_BASE + 4 * cx.rng.randint(0x10, 0x400));
    }
    cx.st.write_sparse(at, &data);
    crate::common::live(cx, at + 8);
    Ok((at, holder))
}

/// jgl-font-holder's (the module's doc).
fn holder(cx: &mut Cx, edge: Option<usize>) -> Result<i64, GenError> {
    if cx.ctx.function == "jgl_surface_select_font" {
        return Ok(font_of(cx, stages(""), edge)?.1);
    }
    let drawing = cx.lay.place(cx.rng, DRAWING_FONT, 4)?;
    let old = if cx.rng.random() < 0.5 { 0 } else { cx.lay.place(cx.rng, SIZE, 4)? };
    let mut h = vec![d(old), d(-1)];
    h.extend([0; 5].iter().map(|v| d(*v)));
    cx.st.write(drawing + 4, &h.concat());
    Ok(drawing + 4)
}

/// The hook: slot 0x10's length, the text's or less.
fn hook(p: &mut Phase) -> GenResult {
    let at = |p: &Phase, base: &str| p.args.iter().position(|(_, k)| k.base == base);
    if let (Some(t), Some(n)) = (at(p, "jgl-font-text"), at(p, "jgl-font-length")) {
        let text = p.vals[t].int();
        let length = if text == 0 {
            0
        } else {
            p.cx.st.read_written(text, 1).map(|_| ()).ok_or_else(|| GenError::Invalid("the font's text was not written".to_owned()))?;
            let mut n = 0;
            while p.cx.st.read_written(text + n, 1).is_some_and(|b| b[0] != 0) {
                n += 1;
            }
            n
        };
        p.vals[n] = Val::Int(if p.edge || length == 0 { length } else { p.cx.rng.randint(0, length) });
    }
    Ok(())
}

fn hooked(_: &str, bases: &[&'static str]) -> bool {
    bases.contains(&"jgl-font-length")
}

fn value(cx: &mut Cx, k: &Kind, edge: Option<usize>) -> Result<Val, GenError> {
    Ok(Val::Int(match k.base {
        "jgl-font" => font(cx, k, edge)?,
        "jgl-font-path" => string(cx, PATH)?,
        "jgl-font-memory" => {
            let at = cx.lay.place(cx.rng, SIZE, 4)?;
            cx.st.write(at, &[FILL; SIZE as usize]);
            at
        }
        "jgl-font-base" => font_of(cx, stages(""), edge)?.0 + 8,
        "jgl-font-holder" => holder(cx, edge)?,
        "jgl-font-face" => {
            let face = match edge {
                Some(e) => FACES[e % FACES.len()],
                None => cx.rng.choice(&FACES),
            };
            string(cx, face)?
        }
        "jgl-font-text" => {
            let text = match edge {
                Some(e) => TEXTS[e % TEXTS.len()],
                None => cx.rng.choice(&TEXTS),
            };
            string(cx, text)?
        }
        // The hook's.
        "jgl-font-length" => 0,
        "jgl-measuring-dc" => GDI_BASE + 4 * cx.rng.randint(0x10, 0x400),
        other => unreachable!("no jgl font kind {other}"),
    }))
}

pub fn module() -> Module {
    Module {
        name: "jgl_font",
        slot: Some("jgl"),
        kinds: vec![
            KindDecl::new("jgl-font", STAGES).param(),
            KindDecl::new("jgl-font-path", 1),
            KindDecl::new("jgl-font-face", FACES.len() as i64),
            KindDecl::new("jgl-font-text", TEXTS.len() as i64),
            KindDecl::new("jgl-font-length", 1),
            KindDecl::new("jgl-measuring-dc", 1),
            KindDecl::new("jgl-font-memory", 1),
            KindDecl::new("jgl-font-base", 5),
            KindDecl::new("jgl-font-holder", 1),
        ],
        value: Some(value),
        hooks: vec![Hook { slot: "jgl", when: hooked, run: hook }],
        copies: vec![CopyRule { slot: "jgl_font", names: &COPIED, bases: &["jgl-font", "jgl-font-base", "jgl-font-holder"] }],
        ..Module::default()
    }
}
