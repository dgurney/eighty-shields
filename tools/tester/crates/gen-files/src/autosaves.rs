//! autosaves.py: the autosaves (civ3/game/save.cpp): the folder and the name's prefix that the
//! autosave and the removal of the autosaves build their paths from, the text labels' table with
//! the label the names hold, and files of the stdio world at the paths they build.
//!
//! The world's names are 15 bytes at most, so the strings are short: a folder of a letter and a
//! '\', or none, and a prefix and a label of a letter or none. The stubs of the date's formatters
//! add a letter of two, `a` or `b`, so that an autosave's path is one of two, and the files of
//! the world take both now and then. A listing of the folder finds the names with a dot, the
//! world's directories among them, and the world has some of them in the folder too, which the
//! removal then removes. All of them globals:
//!
//! - autosaves-folder: the pointer to the folder: "s\", "S\" or "";
//! - autosaves-prefix: the pointer to the prefix: "C" or "";
//! - autosaves-labels: the labels' table, its autosave's label (and the dword after it) "L", ""
//!   or a name longer than a file of the world has.
//!
//! The first of them also gives the GAME section's time scale (dates::timescale), on which the
//! date in a name counts the game's turn.

use crate::{ljust, string};
use civ3_gen::args::{Kind, Val};
use civ3_gen::harness::GenError;
use civ3_gen::pyrandom::Random;
use civ3_gen::state::{Sparse, State};
use civ3_gen_core::registry::{KindDecl, Loop, Module};
use civ3_gen_rules::dates;
use civ3_gen_stubs::files_stubs::{F_NAME, FILE_SIZE, NAME_MAX};
use civ3_gen_world::cx::Cx;
use civ3_gen_world::files::World;

const FOLDERS: [&[u8]; 3] = [b"s\\", b"S\\", b""];
const PREFIXES: [&[u8]; 2] = [b"C", b""];
const LABELS: [&[u8]; 3] = [b"L", b"", b"a longer label"];
// The labels' table as far as the autosave's label, and the label's offset (0x300,
// civ3/game/save.cpp) and the dword's after it, which both hold it.
const LABELS_AT: [usize; 2] = [0x304, 0x300];
const TABLE: usize = 0x308;
// The letters the stubs of the date's formatters add, and the extension that follows, the
// image's ("." and the string save_extension points to).
const DATES: [&[u8]; 2] = [b"a", b"b"];
const EXTENSION: &[u8] = b".SAV";

/// "autosaves-folder", "autosaves-prefix" and "autosaves-timescale" of the state's ctx.
#[derive(Default)]
struct Made {
    folder: &'static [u8],
    prefix: &'static [u8],
    timescale: bool,
}

/// Gives the world's record i the name `s`, which fits.
fn name(st: &mut State, w: &mut World, i: usize, s: Vec<u8>) {
    st.write(w.fs + i as i64 * FILE_SIZE + F_NAME, &ljust(&s, NAME_MAX));
    w.files[i].0 = s.into();
}

fn held(w: &World) -> Vec<usize> {
    w.files.iter().enumerate().filter(|(_, f)| f.1 != 0).map(|(i, _)| i).collect()
}

/// Some of the files a listing finds (those with a dot) in the folder too, under another record.
fn folder_files(rng: &mut Random, st: &mut State, w: &mut World, folder: &[u8]) {
    for i in held(w) {
        let n = w.files[i].0.to_vec();
        if !n.contains(&b'.') || folder.is_empty() || (folder.len() + n.len()) as i64 >= NAME_MAX || rng.random() < 0.4 {
            continue;
        }
        let others: Vec<usize> = held(w).into_iter().filter(|k| *k != i).collect();
        if !others.is_empty() {
            let other = rng.choice(&others);
            name(st, w, other, [folder, &n].concat());
        }
    }
}

fn value(cx: &mut Cx, k: &Kind, edge: Option<usize>) -> Result<Val, GenError> {
    let w = cx.world.as_deref_mut().expect("an autosave's kind has the stdio world");
    let made = cx.ctx.get_or_insert_with(Made::default);
    // The GAME section's time scale, which the date of the turn in an autosave's name is counted
    // on, once.
    if !cx.places.is_empty() && !made.timescale {
        made.timescale = true;
        dates::timescale(cx.rng, cx.st, cx.places, None);
    }
    let a = match k.base {
        "autosaves-folder" => {
            let folder = match edge {
                Some(e) => FOLDERS[e],
                None => cx.rng.choice(&FOLDERS),
            };
            made.folder = folder;
            folder_files(cx.rng, cx.st, w, folder);
            string(cx.rng, cx.lay, cx.st, folder)?
        }
        "autosaves-prefix" => {
            let prefix = match edge {
                Some(e) => PREFIXES[e],
                None => cx.rng.choice(&PREFIXES),
            };
            made.prefix = prefix;
            string(cx.rng, cx.lay, cx.st, prefix)?
        }
        _ => {
            let label = match edge {
                Some(e) => LABELS[e],
                None => cx.rng.choice(&LABELS),
            };
            let mut table = Sparse::new(TABLE);
            let pointer = string(cx.rng, cx.lay, cx.st, label)?;
            for o in LABELS_AT {
                table.put_u32(o, pointer);
            }
            let at = cx.lay.place(cx.rng, TABLE as i64, 0)?;
            cx.st.write_sparse(at, &table);
            // The world's files at the paths of the autosaves of both letters, now and then.
            for date in DATES {
                let path = [made.folder, made.prefix, label, b" ", date, EXTENSION].concat();
                if (path.len() as i64) < NAME_MAX && !held(w).is_empty() && cx.rng.random() < 0.6 {
                    let i = cx.rng.choice(&held(w));
                    name(cx.st, w, i, path);
                }
            }
            at
        }
    };
    Ok(Val::Int(a))
}

pub fn module() -> Module {
    Module {
        name: "autosaves",
        kinds: vec![
            KindDecl::new("autosaves-folder", FOLDERS.len() as i64).files(),
            KindDecl::new("autosaves-prefix", PREFIXES.len() as i64).files(),
            KindDecl::new("autosaves-labels", LABELS.len() as i64).files(),
        ],
        // The label, whose kind names the world's files, after the strings before it.
        looping: Some(Loop::Order(&["autosaves-folder", "autosaves-prefix", "autosaves-labels"])),
        value: Some(value),
        ..Module::default()
    }
}
