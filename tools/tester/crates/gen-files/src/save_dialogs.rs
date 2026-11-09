//! The Save dialog's file and the Load command (civ3/game/save_dialogs.cpp): what the player
//! chooses in either dialog, conquests.ini's keys that the two read, and the path and network
//! state that the load's callers give it.
//!
//! The file window's browser runs and the Windows file box both answer what DIALOG_ANSWER points
//! to (the browser's stubs and the tester's GetSaveFileNameA and GetOpenFileNameA, file_dialog.rs):
//! a path, a name without a folder, a long path, or none, where the player cancels. The INI file's
//! table (files::make_world) gets WindowsFileBox now and then, "1" or "0" (the Windows file box,
//! or the file window), and for the load "Latest Save", which the Load command starts at, a save's
//! path without its extension, an autosave's or one with a drive; an entry the world made is
//! replaced, so that the table's other keys stay the world's.
//!
//! - save-dialog-out: the caller's buffer the path goes to, 0x100 bytes (save_game_dialog's), of
//!   what the caller's stack held.
//! - load-dialog-path: the path the load's callers give and the network game's state
//!   (multiplayer_state, net/multiplayer.cpp), together, as the callers pass a path only in a
//!   network game: none in a game of one player (the main menu's Load, 0x0054fca0, and Ctrl+L,
//!   0x004e2a9f) or one whose session is being set up (hosting, which is no network game yet);
//!   the host's empty buffer (0x004852a6), which it chooses a file into; and a client's or the
//!   host's path of a session's save ("MPSave.tmp", 0x00493ac8; the resynch's, 0x00478f52; one a
//!   player sent, 0x00491209), in a buffer of MAX_PATH as the host's is, which the load copies
//!   the path chosen into.
//! - dialog-search-folder (a global): the folder that the saved game's files are searched for in,
//!   saved_search_folder's bytes, which the save holds after its records (serialize_game_data): a
//!   scenario's, from the root, relative or none, as file_dialog.rs's search-folder, within its
//!   0x100 bytes.
//! - file-window: the file window (ecx) that the dialogs run its browser of, as they leave it
//!   before (its bytes, which the browser's stubs do not read), and the answer.
//! - dialog-scenario: the scenario (ecx) whose last load the load marks failed, its mark either.
//! - dialog-difficulties (a global): the scenario's DIFF records, conquests.biq's eight as its
//!   reader leaves them, whose name the load's popup gives for the game's difficulty.
//! - save-magic: what the original load_game copies the magic from, a saved game's mapped file:
//!   a save's ("CIV3", its NUL and the end of text), a scenario's ("BICQ" with no NUL before the
//!   VER# record's bytes), none, and text up to the 0x100 bytes its buffer has, which a file
//!   without a NUL there overruns (civ3/game/save.cpp).
//! - dialog-screen-player (a global): the screen player, 1, whose leader the load's popup names
//!   (player_leader_title): a custom leader's, its name and title its own, as the new game's setup
//!   lets the player give them; the leader's of its civilization are player_leader_title's tests'.

use crate::string;
use civ3_gen_checks::real_biq;
use civ3_gen::args::{Kind, Val};
use civ3_gen::harness::GenError;
use civ3_gen::random::Random;
use civ3_gen::state::State;
use civ3_gen_core::registry::{KindDecl, Loop, Module};
use civ3_gen_stubs::files_stubs::{FS_PROFILE, NPROFILE, PROFILE_ENTRY, PROFILE_KEY};
use civ3_gen_stubs::marks::file_dialog::DIALOG_ANSWER;
use civ3_gen_stubs::marks::hall_of_fame::HOF_LEADER;
use civ3_gen_world::cx::Cx;
use civ3_gen_world::files::World;

const OUT_SIZE: i64 = 0x100;
const PATH_SIZE: i64 = 0x104;
// The first is a dialog cancelled. The long one fills the buffers' 0x100 bytes but its NUL, as
// the browser's path (MAX_PATH) can.
const LONG_ANSWER: [u8; 0xFF] = crate::spelled(b"C:\\", b'd', b".SAV");
const ANSWERS: [&[u8]; 5] = [b"", b"C:\\Civ3\\Conquests\\Saves\\Mine.SAV", b"Mine.SAV", b"Saves\\auto\\Conquests Autosave 4000 BC.SAV", &LONG_ANSWER];
// WindowsFileBox: none (the default, 0), the Windows file box, the file window.
const WINDOWS: [Option<&[u8]>; 3] = [None, Some(b"1"), Some(b"0")];
// Latest Save: none (the default, saves\*.SAV), empty (the same), a save's, an autosave's and
// one with a drive.
const LATEST: [Option<&[u8]>; 5] =
    [None, Some(b""), Some(b"saves\\Mine"), Some(b"saves\\auto\\Conquests Autosave 4000 BC"), Some(b"C:\\Saves\\x")];
// multiplayer_state's values (civ3/net/multiplayer.cpp): none, idle, hosting, joining, host,
// client, closing.
const SINGLE: [i64; 5] = [0, 1, 2, 3, 6];
const HOST: i64 = 4;
const CLIENT: i64 = 5;
const SESSION_PATHS: [&[u8]; 3] = [b"MPSave.tmp", b"Saves\\resynch.sav", b"Saves\\MP\\Game1.SAV"];
const SEARCH_FOLDERS: [&[u8]; 4] = [b"C:\\Civ3\\Conquests\\Scenarios\\", b"\\Civ3\\Conquests\\Saves\\", b"Scenarios\\Mine\\", b""];
const FOLDER_SIZE: usize = 0x100;
// The file window's size (civ3/include/civ3/ui/file_window.h), and the scenario's mark of its last
// load (scenario.h's loaded).
const FILE_WINDOW_SIZE: i64 = 0x4EF0;
const SCENARIO_LOADED: i64 = 0x1E;
const DIFFICULTIES: usize = 8;
const LONG_MAGIC: [u8; 0xFF] = crate::spelled(b"CIV", b'x', b"!");
const MAGICS: [&[u8]; 4] = [b"CIV3\0\x1a", b"BICQVER#\x01\0", b"\0", &LONG_MAGIC];
// The player's record (civ3/include/civ3/game/player.h): its size, and its custom leader's name,
// title and the dword player_leader_title gives with them.
const PLAYER_SIZE: i64 = 0x20E4;
const PLAYER_CUSTOM_NAME: i64 = 0x10FC;
const PLAYER_CUSTOM_TITLE: i64 = 0x111C;
const PLAYER_CUSTOM_GENDER: i64 = 0x11AC;
const SCREEN_PLAYER: i64 = 1;
const NAMES: [&[u8]; 2] = [b"Mia", b"Xerxes the Great"];
const TITLES: [&[u8]; 2] = [b"Queen", b"Shahanshah"];

/// An entry of the INI file's table given `key` and `value`, in the place of one the world made or
/// left empty.
fn profile(rng: &mut Random, st: &mut State, w: &World, used: &mut Vec<i64>, key: &[u8], value: &[u8]) {
    let free: Vec<i64> = (0..NPROFILE).filter(|i| !used.contains(i)).collect();
    let i = rng.choice(&free);
    used.push(i);
    let at = w.fs + FS_PROFILE + i * PROFILE_ENTRY;
    let mut entry = vec![0u8; PROFILE_ENTRY as usize];
    entry[..key.len()].copy_from_slice(key);
    entry[PROFILE_KEY as usize..PROFILE_KEY as usize + value.len()].copy_from_slice(value);
    st.write(at, &entry);
}

/// What the dialogs answer: a path, or none.
fn answer(cx: &mut Cx, edge: Option<usize>) -> Result<(), GenError> {
    let answer = match edge {
        Some(e) => ANSWERS[e % ANSWERS.len()],
        None => cx.rng.choice(&ANSWERS),
    };
    let path = if answer.is_empty() { 0 } else { string(cx.rng, cx.lay, cx.st, answer)? };
    cx.st.write32(DIALOG_ANSWER, path);
    Ok(())
}

/// What the dialogs answer, and conquests.ini's keys: WindowsFileBox, and with `latest` Latest Save;
/// and no world's leader's name, which player_leader_name's stub would give instead of its own
/// (HOF_LEADER).
/// An edge state goes through each one's values: the answer's by the edge's remainder, the others'
/// by its quotients.
fn chosen(cx: &mut Cx, edge: Option<usize>, latest: bool) -> Result<(), GenError> {
    answer(cx, edge)?;
    cx.st.write32(HOF_LEADER, 0);
    let w = cx.world.as_deref().expect("a dialog's kind has the stdio world");
    let edge = edge.map(|e| e / ANSWERS.len());
    let mut used = Vec::new();
    let windows = match edge {
        Some(e) => WINDOWS[e % WINDOWS.len()],
        None => cx.rng.choice(&WINDOWS),
    };
    if let Some(v) = windows {
        profile(cx.rng, cx.st, w, &mut used, b"WindowsFileBox", v);
    }
    if latest {
        let value = match edge {
            Some(e) => LATEST[e / WINDOWS.len() % LATEST.len()],
            None => cx.rng.choice(&LATEST),
        };
        if let Some(v) = value {
            profile(cx.rng, cx.st, w, &mut used, b"Latest Save", v);
        }
    }
    Ok(())
}

fn value(cx: &mut Cx, k: &Kind, edge: Option<usize>) -> Result<Val, GenError> {
    let a = match k.base {
        "file-window" => {
            answer(cx, edge)?;
            let al = cx.rng.randrange_to(4);
            let a = cx.lay.place(cx.rng, FILE_WINDOW_SIZE, al)?;
            let bytes = cx.rng.randbytes(FILE_WINDOW_SIZE as usize);
            cx.st.write(a, &bytes);
            a
        }
        "dialog-scenario" => {
            let a = cx.places["scenario"];
            let loaded = match edge {
                Some(e) => e as u8,
                None => cx.rng.randrange_to(2) as u8,
            };
            cx.st.write(a + SCENARIO_LOADED, &[loaded]);
            a
        }
        "dialog-difficulties" => {
            let real = real_biq::first_file_records("DIFF");
            assert!(real.len() >= DIFFICULTIES, "conquests.biq has fewer DIFF records than a game's eight");
            let records: Vec<u8> = real[..DIFFICULTIES].iter().flat_map(|body| real_biq::memory("DIFF", body)).collect();
            let a = cx.lay.place(cx.rng, records.len() as i64, 0)?;
            cx.st.write(a, &records);
            a
        }
        "save-magic" => {
            let magic = match edge {
                Some(e) => MAGICS[e],
                None => cx.rng.choice(&MAGICS),
            };
            let tail = cx.rng.randbytes(8);
            let bytes = [magic, &[0][..], &tail].concat();
            let al = cx.rng.randrange_to(4);
            let a = cx.lay.place(cx.rng, bytes.len() as i64, al)?;
            cx.st.write(a, &bytes);
            a
        }
        "dialog-search-folder" => {
            let folder = match edge {
                Some(e) => SEARCH_FOLDERS[e],
                None => cx.rng.choice(&SEARCH_FOLDERS),
            };
            let mut bytes = vec![0u8; FOLDER_SIZE];
            bytes[..folder.len()].copy_from_slice(folder);
            cx.st.write(cx.places["saved_search_folder"], &bytes);
            u32::from_le_bytes([bytes[0], bytes[1], bytes[2], bytes[3]]) as i64
        }
        "dialog-screen-player" => {
            let player = cx.places["players"] + SCREEN_PLAYER * PLAYER_SIZE;
            let name = cx.rng.choice(&NAMES);
            let title = cx.rng.choice(&TITLES);
            cx.st.write(player + PLAYER_CUSTOM_NAME, &[name, &[0][..]].concat());
            cx.st.write(player + PLAYER_CUSTOM_TITLE, &[title, &[0][..]].concat());
            let gender = cx.rng.randrange_to(2);
            cx.st.write32(player + PLAYER_CUSTOM_GENDER, gender);
            SCREEN_PLAYER
        }
        "save-dialog-out" => {
            chosen(cx, edge, false)?;
            let al = cx.rng.randrange_to(4);
            let a = cx.lay.place(cx.rng, OUT_SIZE, al)?;
            let bytes = cx.rng.randbytes(OUT_SIZE as usize);
            cx.st.write(a, &bytes);
            a
        }
        _ => {
            // load-dialog-path.
            chosen(cx, edge, true)?;
            // The network's case by the edge's remainder of 4, which ANSWERS' 5 keeps apart from
            // the answer's.
            let case = match edge {
                Some(e) => e % 4,
                None => cx.rng.choices_weighted(&[0, 1, 2, 3], &[5.0, 1.0, 1.0, 2.0], 1)[0],
            };
            let state = match case {
                0 => cx.rng.choice(&SINGLE),
                1 | 2 => HOST,
                _ => CLIENT,
            };
            cx.st.write32(cx.places["multiplayer_state"], state);
            if case == 0 {
                0
            } else {
                let s: &[u8] = if case == 1 { b"" } else { cx.rng.choice(&SESSION_PATHS) };
                let al = cx.rng.randrange_to(4);
                let a = cx.lay.place(cx.rng, PATH_SIZE, al)?;
                let mut buf = vec![0u8; PATH_SIZE as usize];
                buf[..s.len()].copy_from_slice(s);
                cx.st.write(a, &buf);
                a
            }
        }
    };
    Ok(Val::Int(a))
}

pub fn module() -> Module {
    Module {
        name: "save_dialogs",
        kinds: vec![
            KindDecl::new("save-dialog-out", (ANSWERS.len() * WINDOWS.len()) as i64).files(),
            KindDecl::new("load-dialog-path", (ANSWERS.len() * 4) as i64).files(),
            KindDecl::new("dialog-search-folder", SEARCH_FOLDERS.len() as i64),
            KindDecl::new("dialog-difficulties", 1),
            KindDecl::new("save-magic", MAGICS.len() as i64),
            KindDecl::new("file-window", ANSWERS.len() as i64),
            KindDecl::new("dialog-scenario", 2),
            KindDecl::new("dialog-screen-player", 1),
        ],
        looping: Some(Loop::First(&[])),
        value: Some(value),
        ..Module::default()
    }
}
