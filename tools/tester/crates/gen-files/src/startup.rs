//! startup.py: the start-up's folders, language, labels and fonts (civ3/game/install.cpp): the
//! language, the text labels' table with the popups' OK and Cancel, and files of the stdio
//! world at the names of the folders that the start-up makes and of the stale font file it
//! removes. All of them globals:
//!
//! - startup-folders: the language, 0 to 3 (2 keeps Cancel's case), with the world's records
//!   at Saves, Saves\Auto and Scenarios now and then, as directories or files;
//! - startup-labels: the labels' table, OK's and Cancel's labels (and the dword after them) of
//!   mixed case, code page 1252's letters, empty or long;
//! - startup-font: the default font, jgl's object, which the start-up passes on before it makes
//!   its own, with the world's record at LSANS.fot now and then, a file, read-only or not, or
//!   a directory.

use crate::{ljust, string};
use civ3_gen::args::{Kind, Val};
use civ3_gen::harness::GenError;
use civ3_gen::pyrandom::Random;
use civ3_gen::state::{Sparse, State};
use civ3_gen_core::registry::{KindDecl, Loop, Module};
use civ3_gen_stubs::files_stubs::{ATTR_ARCHIVE, ATTR_DIRECTORY, ATTR_NORMAL, ATTR_READONLY, F_ATTR, F_NAME, FILE_SIZE, NAME_MAX, NFILES};
use civ3_gen_world::cx::Cx;
use civ3_gen_world::files::World;

const FOLDERS: [&[u8]; 3] = [b"Saves", b"Saves\\Auto", b"Scenarios"];
const FONT_FILE: &[u8] = b"LSANS.fot";
const LANGUAGES: [i64; 4] = [0, 1, 2, 3];
const LABELS: [&[u8]; 5] = [b"Cancel", b"oK", b"", b"Abbrechen \xe4\xf6", &[b'x'; 60]];
// The labels' table as far as OK's and Cancel's labels, and the offsets they are at: Cancel
// and OK at 0x378 and 0x374 (civ3/game/install.cpp), and the dword after them.
const SLOTS: [usize; 3] = [0x37C, 0x378, 0x374];
const TABLE: usize = 0x380;
// The default font's object, which nothing here reads.
const FONT_SIZE: i64 = 0x40;

/// Gives a record of the world that no other name took `name`, with one of `attrs`, now and
/// then.
fn place(rng: &mut Random, st: &mut State, w: &mut World, taken: &mut Vec<i64>, name: &'static [u8], attrs: &[i64]) {
    let free: Vec<i64> = (0..NFILES).filter(|i| !taken.contains(i)).collect();
    if free.is_empty() || rng.random() < 0.4 {
        return;
    }
    let i = rng.choice(&free);
    taken.push(i);
    let attr = rng.choice(attrs);
    let rec = w.fs + i * FILE_SIZE;
    st.write(rec + F_NAME, &ljust(name, NAME_MAX));
    st.write(rec + F_ATTR, &[attr as u8]);
    let size = w.files[i as usize].2;
    w.files[i as usize] = (name.into(), attr, if attr & ATTR_DIRECTORY != 0 { 0 } else { size });
}

fn value(cx: &mut Cx, k: &Kind, edge: Option<usize>) -> Result<Val, GenError> {
    if k.base == "startup-labels" {
        // Labels at the three offsets: Cancel's, OK's and the dword after them.
        let mut table = Sparse::new(TABLE);
        let first = match edge {
            Some(e) => LABELS[e],
            None => cx.rng.choice(&LABELS),
        };
        let second = cx.rng.choice(&LABELS);
        let third = cx.rng.choice(&LABELS);
        for (o, s) in SLOTS.into_iter().zip([first, second, third]) {
            table.put_u32(o, string(cx.rng, cx.lay, cx.st, s)?);
        }
        let at = cx.lay.place(cx.rng, TABLE as i64, 0)?;
        cx.st.write_sparse(at, &table);
        return Ok(Val::Int(at));
    }
    let w = cx.world.as_deref_mut().expect("the start-up's kind has the stdio world");
    if k.base == "startup-folders" {
        let mut taken = Vec::new();
        for name in FOLDERS {
            place(cx.rng, cx.st, w, &mut taken, name, &[ATTR_DIRECTORY, ATTR_DIRECTORY, ATTR_NORMAL]);
        }
        return Ok(Val::Int(match edge {
            Some(e) => LANGUAGES[e],
            None => cx.rng.choice(&LANGUAGES),
        }));
    }
    place(cx.rng, cx.st, w, &mut Vec::new(), FONT_FILE, &[ATTR_NORMAL, ATTR_ARCHIVE | ATTR_READONLY, ATTR_DIRECTORY]);
    // The font that jgl's font system made at the start, which the start-up only passes on: an
    // object of its own.
    Ok(Val::Int(cx.lay.place(cx.rng, FONT_SIZE, 0)?))
}

pub fn module() -> Module {
    Module {
        name: "startup",
        kinds: vec![
            KindDecl::new("startup-folders", LANGUAGES.len() as i64).files(),
            KindDecl::new("startup-labels", LABELS.len() as i64),
            KindDecl::new("startup-font", 1).files(),
        ],
        looping: Some(Loop::Order(&["startup-folders", "startup-labels", "startup-font"])),
        value: Some(value),
        ..Module::default()
    }
}
