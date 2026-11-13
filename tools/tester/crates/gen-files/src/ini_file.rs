//! The engine's INI file (civ3/engine/ini_file.cpp), the object whose path its
//! reads take, of its folder and its name, and its section.
//!
//! - ini-file: the file, its folder null (the current directory's copy is made then), empty
//!   or a folder, its name null, empty or a name, of lengths around the 0x200 bytes of its
//!   path with the folder, its section empty or a name, and its path what an earlier read
//!   left.
//! - ini-file-path: the path the file is given its folder and name from: empty, a name, a folder and
//!   a name, folders and a name, or a folder alone with its '\'; never null, as its one caller's
//!   caller passes scenario_resolve's result (0x00404ae0), which is the name where none is found.

use crate::{put_string, string};
use civ3_gen::args::{Kind, Val};
use civ3_gen::harness::GenError;
use civ3_gen::state::Sparse;
use civ3_gen_core::registry::{KindDecl, Loop, Module};
use civ3_gen_stubs::marks::ini_file::GAME_FOLDER;
use civ3_gen_world::cx::Cx;

const PATH: usize = 0x0C;
const SECTION: usize = 0x20C;
const SIZE: usize = 0x250;

/// An INI file of the kind's edge: 0 without a folder, 1 without a name, 2 without a section,
/// 3 to 5 a folder and name of 0x1ff, 0x200 and 0x201 bytes with the '\' (0x200 fits, its NUL
/// in the section's first byte), 6 a short one; random otherwise.
fn value(cx: &mut Cx, k: &Kind, edge: Option<usize>) -> Result<Val, GenError> {
    if k.base == "ini-file-path" {
        const PATHS: [&[u8]; 5] = [b"", b"Warrior.ini", b"Art\\Warrior.ini", b"Art\\Units\\Warrior\\Warrior.ini", b"Art\\"];
        let e = match edge {
            Some(e) => e,
            None => cx.rng.randrange_to(PATHS.len() as i64) as usize,
        };
        return Ok(Val::Int(string(cx.rng, cx.lay, cx.st, PATHS[e])?));
    }
    // The path's copy is allocated unchecked.
    cx.ctx.allocations_hold = true;
    let e = match edge {
        Some(e) => e,
        None => cx.rng.randrange_to(7) as usize,
    };
    let folder = cx.rng.choice(&[b"" as &[u8], b"Art\\Units\\Warrior", b"C:\\x"]);
    let folder_null = e == 0 || edge.is_none() && cx.rng.random() < 0.3;
    let base = if folder_null { GAME_FOLDER.len() } else { folder.len() };
    let mut name = cx.rng.choice(&[b"" as &[u8], b"Warrior.ini", b"a"]).to_vec();
    if e == 3 || e == 4 {
        // Folder, '\' and name, without the NUL, of 0x1ff or 0x200 bytes.
        name = vec![b'n'; 0x1FE + (e - 3) - base];
    }
    let mut b = Sparse::new(SIZE);
    let folder_at = if folder_null { 0 } else { string(cx.rng, cx.lay, cx.st, folder)? };
    b.put_u32(4, folder_at);
    let name_at = if e == 1 { 0 } else { string(cx.rng, cx.lay, cx.st, &name)? };
    b.put_u32(8, name_at);
    let section = if e == 2 { b"" as &[u8] } else { cx.rng.choice(&[b"Animations" as &[u8], b"s"]) };
    put_string(&mut b, SECTION, section);
    if cx.rng.random() < 0.5 {
        b.put(PATH, &[0]);
    }
    let al = cx.rng.randrange_to(4);
    let a = cx.lay.place(cx.rng, SIZE as i64, al)?;
    cx.st.write_sparse(a, &b);
    Ok(Val::Int(a))
}

pub fn module() -> Module {
    Module {
        name: "ini_file",
        kinds: vec![KindDecl::new("ini-file", 7), KindDecl::new("ini-file-path", 5)],
        looping: Some(Loop::First(&[])),
        value: Some(value),
        ..Module::default()
    }
}
