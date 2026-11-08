//! file_dialog.py: the engine's Windows file box (civ3/engine/file_dialog.cpp): the dialog's
//! object, and the answer that the tester's stubs of GetSaveFileNameA and GetOpenFileNameA
//! give, which its definition of the platform's dialog (tests/platform/dialog.cpp) gives too.
//!
//! - file-dialog: the object, its file and name to start at empty or set, its filter (its end
//!   at the empty string after it), extension and folder, and the answer: none (cancelled), a
//!   path, or a name without a folder.
//! - file-dialog-new: the object as its constructor leaves it, its name to start at and
//!   extension set or not, as the Save and Load screens set them before they add their one
//!   filter (0x00592652, 0x00592f9a).
//! - dialog-title: the name to start at that the screens give (0x005925b3, 0x00592f5c): none
//!   of the code bounds its length, so also one of the longest the field takes and one more.
//! - dialog-extension: the save files' extension, the only one given (save_extension, which
//!   no code writes: 0x00592f6e, 0x005925d6).
//! - dialog-description: a filter's description, the label the screens look up
//!   (text_buffer_check_ptr), labels.txt's or a mod's, up to the longest that leaves the end
//!   pointer whole, and one too long.
//! - dialog-patterns: a filter's patterns, the screens' "*." and the extension.
//! - search-folder: what the Load screen sets the search folder to (0x005932aa, the
//!   scenario's folder at 0x00a94b20): a path with a drive, from the root, relative, or one
//!   that runs past the folder's 0x100 bytes.

use crate::{put_string, spelled, string};
use civ3_gen::args::{Kind, Val};
use civ3_gen::harness::GenError;
use civ3_gen::state::Sparse;
use civ3_gen_core::registry::{KindDecl, Loop, Module};
use civ3_gen_stubs::marks::file_dialog::DIALOG_ANSWER;
use civ3_gen_world::cx::Cx;

const FILE: usize = 0x004;
const TITLE: usize = 0x108;
const FILTER: usize = 0x310;
const EXTENSION: usize = 0x418;
const FOLDER: usize = 0x41C;
const SIZE: usize = 0x520;
const FILTER_END: usize = 0x414;

const LONG_ANSWER: [u8; 257] = spelled(b"Z:\\", b'd', b".SAV");
const LONG_FOLDER: [u8; 0x114] = spelled(b"C:\\", b'f', b"\\");
// The first is a dialog cancelled, of no path.
const ANSWERS: [&[u8]; 5] = [b"", b"C:\\Civ3\\Conquests\\Saves\\Mine.SAV", b"Z:\\home\\p\\Caf\xe9.SAV", b"x.SAV", &LONG_ANSWER];
const TITLES: [&[u8]; 3] = [b"", b"Latest.SAV", b"C:\\Civ3\\Conquests\\Saves\\Auto\\Conquests Autosave 4000 BC.SAV"];
// The longest that fits with "*.SAV" before the end pointer at +0x414, and one the filter has
// no room for. Of 0xfd to 0xff bytes, the pair's last NULs land on that pointer, which the
// setter then follows to memory nothing wrote: no state of those.
const DESCRIPTIONS: [&[u8]; 4] = [b"Civilization III Saved Games", b"", &[b'S'; 0xFC], &[b'L'; 0x100]];
const TITLES_GIVEN: [&[u8]; 5] = [b"", b"Latest", b"Conquests Autosave 4000 BC", &[b'n'; 0x104], &[b'n'; 0x105]];
const SEARCH_FOLDERS: [&[u8]; 5] = [b"C:\\Civ3\\Conquests\\Scenarios\\", b"\\Civ3\\Conquests\\Saves\\", b"Scenarios\\Mine\\", b"", &LONG_FOLDER];

fn value(cx: &mut Cx, k: &Kind, edge: Option<usize>) -> Result<Val, GenError> {
    let mut pick = |choices: &[&'static [u8]]| match edge {
        Some(e) => choices[e],
        None => cx.rng.choice(choices),
    };
    let a = match k.base {
        "dialog-title" => {
            let s = pick(&TITLES_GIVEN);
            string(cx.rng, cx.lay, cx.st, s)?
        }
        "dialog-extension" => string(cx.rng, cx.lay, cx.st, b"SAV")?,
        "dialog-description" => {
            let s = pick(&DESCRIPTIONS);
            string(cx.rng, cx.lay, cx.st, s)?
        }
        "dialog-patterns" => string(cx.rng, cx.lay, cx.st, b"*.SAV")?,
        "search-folder" => {
            let s = pick(&SEARCH_FOLDERS);
            string(cx.rng, cx.lay, cx.st, s)?
        }
        "file-dialog-new" => {
            let mut b = Sparse::new(SIZE);
            for at in [FILE, TITLE, 0x20C, FILTER, FILTER + 1, EXTENSION, FOLDER] {
                b.put(at, &[0]);
            }
            let named = match edge {
                Some(e) => e != 0,
                None => cx.rng.randrange_to(2) != 0,
            };
            if named {
                let title = cx.rng.choice(&TITLES_GIVEN[..3]);
                put_string(&mut b, TITLE, title);
                b.put(EXTENSION, b"SAV\0");
            }
            let al = cx.rng.randrange_to(4);
            let a = cx.lay.place(cx.rng, SIZE as i64, al)?;
            b.put_u32(FILTER_END, a + FILTER as i64);
            cx.st.write_sparse(a, &b);
            a
        }
        _ => {
            let mut b = Sparse::new(SIZE);
            let title = cx.rng.choice(&TITLES);
            put_string(&mut b, TITLE, title);
            if cx.rng.random() < 0.5 {
                b.put(FILE, &[0]);
            }
            const FLT: &[u8] = b"Civ3 Saves (*.SAV)\0*.SAV\0All Files (*.*)\0*.*\0\0";
            b.put(FILTER, FLT);
            let end_at = FILTER + FLT.len() - 1;
            let ext = cx.rng.choice(&[b"SAV" as &[u8], b""]);
            put_string(&mut b, EXTENSION, ext);
            let folder = cx.rng.choice(&[b"" as &[u8], b"Saves\\"]);
            put_string(&mut b, FOLDER, folder);
            let al = cx.rng.randrange_to(4);
            let a = cx.lay.place(cx.rng, SIZE as i64, al)?;
            b.put_u32(FILTER_END, a + end_at as i64);
            cx.st.write_sparse(a, &b);
            let answer = match edge {
                Some(e) => ANSWERS[e],
                None => cx.rng.choice(&ANSWERS),
            };
            let path = if answer.is_empty() { 0 } else { string(cx.rng, cx.lay, cx.st, answer)? };
            cx.st.write32(DIALOG_ANSWER, path);
            a
        }
    };
    Ok(Val::Int(a))
}

pub fn module() -> Module {
    Module {
        name: "file_dialog",
        // gen_overrides' one loop goes through the ini file's and these.
        slot: Some("ini_file"),
        kinds: vec![
            KindDecl::new("file-dialog", ANSWERS.len() as i64),
            KindDecl::new("file-dialog-new", 2),
            KindDecl::new("dialog-title", TITLES_GIVEN.len() as i64),
            KindDecl::new("dialog-extension", 1),
            KindDecl::new("dialog-description", DESCRIPTIONS.len() as i64),
            KindDecl::new("dialog-patterns", 1),
            KindDecl::new("search-folder", SEARCH_FOLDERS.len() as i64),
        ],
        looping: Some(Loop::First(&[])),
        value: Some(value),
        ..Module::default()
    }
}
