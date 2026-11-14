//! The file browser (civ3/ui/file_browser.cpp).
//!
//! Both browsers move between folders by the current directory. The stubs keep one: CWD_PTR (files_stubs)
//! points at it, GetCurrentDirectoryA copies it out and SetCurrentDirectoryA resolves a path against it and
//! sets it, where it is at most FOLDER_MAX bytes (import_stubs); the tester's definitions of the platform's
//! current directory do the same (tools/tester/platform/file.cpp), and its file functions take a path in
//! that folder by its name in it, as the stubs take a relative name. So the original's moves and the
//! hand-written browser's leave the same folder in the same place, and their searches find the same files. The file system has no folders of its own: every folder is there, with
//! the world's files in it; the names here have no '\' at their start and no drive, which the two would
//! look up apart (a relative one is the same), nor dots or spaces at their ends, which the stub's
//! resolution keeps.
//!
//! - file-browser: the browser (ecx) as it is while open, its folder one of FOLDERS (short enough for a
//!   name in it to fit a path, as the game's are): random bytes but its flags (with and without
//!   files_only), the folder it was opened in (the game's), its file and extensions (none to four, with
//!   their dots and cases), its state (saving or loading), its window (WINDOW_SLOTS are callbacks, and
//!   its list of controls holds the text field, the list box's form and another, its cursor on any), its
//!   text field (its redraw a callback, its buffer one of TEXTS and its length) and its list box
//!   (list-box's, its rows the folders' and files' of the world's names, ".." among them now and then,
//!   with their ids, its form's open a callback, a row at least, and its surface's jgl surface none or one
//!   whose lock and unlock are callbacks); the world's files renamed NAMES, some of them folders, and "."
//!   and ".." among them now and then; focus_lost the text field now and then.
//! - file-browser-open: the same as the Save and Load screens open it: its folder the game's (the current
//!   directory as the game leaves it), its start folder one of START_FOLDERS, and none of its window in
//!   an edge state.
//! - file-browser-closed: the browser as the file window opens it (0x004a034c): file-browser-open's,
//!   closed since (no window or LISTBOX, no file or extensions, its start folder one of START_FOLDERS),
//!   its text field's vtable with its slot 4 too.
//! - browser-parent: the file window's form it opens in, file-browser's window.
//! - file-window-made: the file window (file_window()) as its constructor leaves it, which its
//!   window's making opens the browser in; file-window-shown, as it shows, its browser
//!   file-browser-open's in it; file-window-surface, that one's surface part; file-window-browser,
//!   that one's browser.
//! - browser-folder: what the list moves to: one of MOVES (among them folders of FOLDER_MAX bytes and one
//!   more).
//! - file-browser-new: the browser as its constructor leaves it (no file, extensions, window or LISTBOX,
//!   "." to start in), as the Save and Load screens make it before they set its file and extension.
//! - browser-path: what the screens set its file from (temp_str, 0x005925c4, or a name of their own,
//!   0x00592ffc): a name alone, with a folder, a drive or the root, up to 0x103 bytes, and one too long.
//!   None of 0x104: the original's copy's NUL would land on its return address.
//! - browser-start-folder: what set_file passes the start folder's setter: the path's folder (a drive's
//!   with its '\'), or none where it has none.
//! - browser-extension: the screens' only extension, "." and the save files' (save_extension, which no
//!   code writes).
//! - browser-entry: the name of a folder's entry, as the list tests it.

use std::borrow::Cow;
use std::sync::LazyLock;

use civ3_gen::args::{Kind, Val};
use civ3_gen::state::Sparse;
use civ3_gen_controls::ui_parts::{begin, list_box_bytes, Row, LIST_BOX_BASE, LIST_BOX_FORM};
use civ3_gen_core::registry::{KindDecl, Loop, Module};
use civ3_gen_engine::common::*;
use civ3_gen_engine::drawing;
use civ3_gen_stubs::files_stubs::{ATTR_DIRECTORY, ATTR_NORMAL, CWD_MAGIC, CWD_PTR, FILE_SIZE, F_ATTR, F_NAME, NAME_CAPACITY, NFILES};
use civ3_gen_stubs::marks::file_browser::FOLDER_MAX;
use civ3_gen_stubs::marks::ini_file::GAME_FOLDER;
use civ3_gen_units::ljust;
use civ3_gen_world::cx::Cx;

use crate::ui::control;

const SIZE: usize = 0x34BC;
const FLAGS: usize = 0x004;
// The file window's size, and its browser's and scroll bar's places in it.
const FILE_WINDOW_SIZE: i64 = 0x4EF0;
const IN_WINDOW: i64 = 0x674;
const SCROLL_BAR: usize = 0x3B30;
// The slots of a window that a key's routing calls: its key down, raw key down and command.
const KEY_SLOTS: Slots = &[(0x8C, "window_key_two"), (0x90, "window_key_one"), (0xD4, "window_key_one"), (0x124, "thiscall0")];
const FOLDER: usize = 0x034;
const OPENED_IN: usize = 0x138;
const PATH: usize = 0x23C;
const NAME: usize = 0x340;
const FILE: usize = 0x444;
const EXTENSION_COUNT: usize = 0x548;
const EXTENSIONS: usize = 0x54C;
const START_FOLDER: usize = 0x565;
const STATE: usize = 0x66C;
const WINDOW: usize = 0x670;
const LISTBOX_HANDLE: usize = 0x34B8;
const FIELD: usize = 0x143C;
const LIST_BOX: usize = 0x2DE0;
const PATH_SIZE: i64 = 0x104;
const SAVING: i64 = 100;
const LOADING: i64 = 200;
const FILES_ONLY: i64 = 4;
// The text field's buffer, at 0x1934, and its length, at 0x193c.
const FIELD_TEXT: usize = 0x1934;
const FIELD_LENGTH: usize = 0x193C;
// The list box's form, and its surface's jgl surface.
const BOX_FORM_JGL: usize = LIST_BOX + LIST_BOX_FORM + 0x274 + 4;

fn join(parts: &[&[u8]]) -> Vec<u8> {
    parts.concat()
}

fn repeated(prefix: &[u8], c: u8, n: i64) -> Vec<u8> {
    let mut out = prefix.to_vec();
    out.resize(prefix.len() + n as usize, c);
    out
}

// The folders the browser shows, each as Windows names it (absolute, without "." or ".."), which
// SetCurrentDirectoryA's resolution of it gives again.
static FOLDERS: LazyLock<Vec<Vec<u8>>> = LazyLock::new(|| {
    vec![GAME_FOLDER.to_vec(), join(&[GAME_FOLDER, b"\\Saves"]), b"C:\\".to_vec(), join(&[GAME_FOLDER, b"\\Saves\\Auto"]), repeated(b"C:\\", b'd', 0xE0)]
});
static START_FOLDERS: LazyLock<Vec<Vec<u8>>> = LazyLock::new(|| {
    vec![
        b".".to_vec(),
        b"Saves".to_vec(),
        b"Saves\\Auto".to_vec(),
        join(&[GAME_FOLDER, b"\\Saves"]),
        b"..".to_vec(),
        b"\\Civ3".to_vec(),
        b"C:\\".to_vec(),
        repeated(b"", b'x', FOLDER_MAX - GAME_FOLDER.len() as i64),
    ]
});
static MOVES: LazyLock<Vec<Vec<u8>>> = LazyLock::new(|| {
    vec![
        b".".to_vec(),
        b"..".to_vec(),
        b"Saves".to_vec(),
        b"Auto".to_vec(),
        b"Saves\\Auto".to_vec(),
        b"..\\..".to_vec(),
        join(&[GAME_FOLDER, b"\\Saves"]),
        b"\\Civ3".to_vec(),
        b"C:\\".to_vec(),
        repeated(b"", b'f', 0xF0),
        b"bench.SAV".to_vec(),
        b"Other".to_vec(),
        repeated(b"C:\\", b'g', FOLDER_MAX - 3),
        repeated(b"C:\\", b'h', FOLDER_MAX - 2),
    ]
});
// The world's names: files of the extensions and others, and folders.
const NAMES: [(&[u8], bool); 10] = [
    (b"bench.SAV", false),
    (b"a.sav", false),
    (b"Other.SAV", false),
    (b"x.txt", false),
    (b"noext", false),
    (b"q;r.SAV", false),
    (b"Auto", true),
    (b"Saves", true),
    (b"Other", true),
    (b"d.SAV", true),
];
const TEXTS: [&[u8]; 15] = [b"", b"bench.SAV", b"bench", b"Auto", b"..", b"  a.sav ", b"zzz", b"x.txt", b"ab:c", b"Saves\\Auto", b"Other\\a.sav", b"noext", b"q;r", b"Other", b"d"];
const FILES: [&[u8]; 8] = [b"", b"bench", b"bench.SAV", b"a.SAV", b"x.txt", b".SAV", b"noext", b"zzz"];
const EXTENSIONS_SEEN: [&[u8]; 4] = [b".SAV", b".sav", b".txt", b".BIQ"];
const WINDOW_SLOTS: Slots = &[(0x8, "thiscall0"), (0x100, "thiscall2"), (0x104, "thiscall1"), (0x110, "window_run"), (0x114, "thiscall0"), (0x130, "thiscall1")];

static PATHS: LazyLock<Vec<Vec<u8>>> = LazyLock::new(|| {
    vec![
        b"".to_vec(),
        b"Mine.SAV".to_vec(),
        b"Saves\\Mine.SAV".to_vec(),
        b"C:\\Civ3\\Conquests\\Saves\\Auto\\Conquests Autosave 4000 BC.SAV".to_vec(),
        b"C:\\x.SAV".to_vec(),
        b"\\Saves\\a.SAV".to_vec(),
        join(&[&repeated(b"C:\\", b'p', 0xFA), b"\\q.SAV"]),
        repeated(b"", b'r', 0x103),
        repeated(b"C:\\", b's', 0x102),
    ]
});
static START_FOLDERS_GIVEN: LazyLock<Vec<Option<Vec<u8>>>> = LazyLock::new(|| {
    vec![
        None,
        Some(b"C:\\".to_vec()),
        Some(b"Saves".to_vec()),
        Some(b"C:\\Civ3\\Conquests\\Saves\\Auto\\".to_vec()),
        Some(b"".to_vec()),
        Some(join(&[&repeated(b"C:\\", b't', 0x100), b"\\"])),
    ]
});
const ENTRIES: [&[u8]; 8] = [b"bench.SAV", b"a.sav", b"x.txt", b"noext", b".SAV", b"a.b.SAV", b"Other.SaV", b"x.SAVE"];

fn text(b: &mut Sparse, at: usize, s: &[u8]) {
    b.put(at, &[s, &[0]].concat());
}

/// The world's files renamed NAMES, and "." and ".." now and then, as a folder's listing finds them; its
/// entries, as (name, id): 0 for a folder, 1 for a file.
fn name_world(cx: &mut Cx) -> Vec<(&'static [u8], i64)> {
    let mut names = NAMES.to_vec();
    if cx.rng.random() < 0.7 {
        names.push((b".", true));
        names.push((b"..", true));
    }
    let picked = cx.rng.sample(&names, (NFILES as usize).min(names.len()));
    let w = cx.world.as_mut().expect("a browser's world");
    let fs = w.fs;
    let mut entries = Vec::with_capacity(picked.len());
    for (i, (name, folder)) in picked.into_iter().enumerate() {
        let rec = fs + i as i64 * FILE_SIZE;
        cx.st.write(rec + F_NAME, &ljust(name, NAME_CAPACITY as usize));
        let (_, mut attr, size) = w.files[i].clone();
        if folder {
            attr = ATTR_DIRECTORY;
        } else if attr == 0 || attr & ATTR_DIRECTORY != 0 {
            attr = ATTR_NORMAL;
        }
        cx.st.write(rec + F_ATTR, &d(attr));
        w.files[i] = (Cow::Borrowed(name), attr, size);
        entries.push((name, if folder { 0 } else { 1 }));
    }
    entries
}

/// The form the browser is drawn in: its slots callbacks, the list box's parent's fields, and its list of
/// controls with its cursor on any.
fn window(cx: &mut Cx, controls: &[i64]) -> R<i64> {
    let a = place(cx, 0x274)?;
    let obj = window_bytes(cx, controls)?;
    cx.st.write_sparse(a, &obj);
    Ok(a)
}

/// window's bytes, wherever the form is (the file window's own, FileWindow's).
fn window_bytes(cx: &mut Cx, controls: &[i64]) -> R<Sparse> {
    let mut obj = Sparse::new(0x274);
    obj.put(0, &d(table(cx, WINDOW_SLOTS)?));
    let holder = if cx.rng.random() < 0.5 {
        let h = place(cx, 4)?;
        write_table(cx, h, &[(0x1C, "thiscall0")])?;
        h
    } else {
        0
    };
    obj.put(0x94, &d(holder));
    let bits = cx.rng.getrandbits(32);
    obj.put(0x9C, &d(cx.rng.choice(&[0, 0x1000, bits])));
    let n = controls.len();
    let mut nodes = Vec::with_capacity(n);
    for _ in 0..n {
        nodes.push(place(cx, 0x10)?);
    }
    for (k, node) in nodes.iter().enumerate() {
        let first = cx.rng.getrandbits(32);
        let third = cx.rng.getrandbits(32);
        cx.st.write(*node, &words(&[first, controls[k], third, nodes[(k + 1) % n]]));
    }
    let k = cx.rng.randrange_to(n as i64);
    let head = cx.rng.getrandbits(32);
    obj.put(0x134, &words(&[head, nodes[0], nodes[k as usize], n as i64, k]));
    Ok(obj)
}

fn browser(cx: &mut Cx, edge: Option<usize>, opening: bool) -> R<i64> {
    browser_in(cx, edge, opening, None)
}

/// The browser, on its own or in the file window `host` (FileWindow's, at IN_WINDOW), which is then its
/// window.
fn browser_in(cx: &mut Cx, edge: Option<usize>, opening: bool, host: Option<i64>) -> R<i64> {
    let a = match host {
        Some(w) => w + IN_WINDOW,
        None => place(cx, SIZE as i64)?,
    };
    let entries = name_world(cx);
    let mut b = Sparse::new(SIZE);
    b.put(FLAGS, &d(cx.rng.choice(&[0, 0, 1, FILES_ONLY, FILES_ONLY | 1])));
    let folder: &[u8] = if opening {
        GAME_FOLDER
    } else {
        match edge {
            Some(e) => &FOLDERS[e % FOLDERS.len()],
            None => cx.rng.choice_ref(&FOLDERS),
        }
    };
    text(&mut b, FOLDER, folder);
    text(&mut b, OPENED_IN, GAME_FOLDER);
    text(&mut b, FILE, cx.rng.choice(&FILES));
    let count = cx.rng.randrange_to(5);
    b.put(EXTENSION_COUNT, &d(count));
    for k in 0..5 {
        let extension: &[u8] = if k < count || cx.rng.random() < 0.5 { cx.rng.choice(&EXTENSIONS_SEEN) } else { b"" };
        text(&mut b, EXTENSIONS + 5 * k as usize, extension);
    }
    text(&mut b, START_FOLDER, cx.rng.choice_ref(&START_FOLDERS));
    b.put(STATE, &d(cx.rng.choice(&[SAVING, LOADING])));
    // Its invisible LISTBOX: open makes one (a handle) unless that fails.
    b.put(LISTBOX_HANDLE, &d(cx.rng.choice(&[0, 0x00010010])));
    // Its OK and Cancel buttons' vtables, whose reset its close calls (and their show and hide, the file
    // window's).
    for button in [0x694, 0xD68] {
        b.put(button, &d(table(cx, &[(0x4, "thiscall1"), (0x8, "thiscall0"), (0x170, "thiscall0")])?));
    }
    // The text field: its redraw, its buffer of a name and its length, and its caret's timer (+0x1974),
    // stopped, where the test names its vtable; its show and slot 0xf0, the file window's.
    b.put(FIELD, &d(table(cx, &[(0x4, "thiscall1"), (0x8C, "window_key_two"), (0x90, "window_key_one"), (0xD4, "window_key_one"), (0xF0, "thiscall1"), (0x124, "thiscall0")])?));
    if let Some(timer) = cx.places.get("timer_vtable").copied() {
        b.put(FIELD + 0x1974, &words(&[timer, 0, 0, 0, 0, 0, 0, 0, 0, 0, 5, 0]));
    }
    // The buffer is a heap block (text_field_init's), after a header whose last byte is no blank, which the
    // trim of an empty name reads.
    let buffer = place(cx, 4 + PATH_SIZE)? + 4;
    let mut buffered = vec![0; 4];
    buffered.extend_from_slice(cx.rng.choice(&TEXTS));
    buffered.push(0);
    cx.st.write(buffer - 4, &buffered);
    b.put(FIELD + FIELD_TEXT, &d(buffer));
    b.put(FIELD + FIELD_LENGTH, &d(cx.rng.choice(&[PATH_SIZE - 1, PATH_SIZE - 1, 4, 0x10])));
    // The list box, its rows the folder's: its folders, ".." now and then, and its files.
    let mut rows: Vec<(i64, &'static [u8])> = entries.iter().filter(|(name, _)| *name != b"." && *name != b"..").map(|(name, i)| (*i, *name)).collect();
    if entries.iter().any(|(name, _)| *name == b"..") {
        rows.insert(0, (2, b".."));
    }
    cx.rng.shuffle(&mut rows);
    if rows.is_empty() {
        rows.push((1, b"bench.SAV"));
    } else {
        let keep = cx.rng.randrange(1, rows.len() as i64 + 1) as usize;
        rows.truncate(keep);
    }
    let rows: Vec<Row> = rows.into_iter().map(|(i, name)| (i, name, cx.rng.randrange(1, 3))).collect();
    // Its form's open, and the slots the file window's thunks pass on (0x004a0c00, 0x004a0c20).
    let boxed = list_box_bytes(cx, edge, Some(rows), &[(0x4, "thiscall1"), (0x8C, "window_key_two"), (0x90, "window_key_one"), (0xD4, "window_key_one"), (0xE4, "thiscall0"), (0xE8, "thiscall0")])?;
    for (off, run) in boxed.runs() {
        b.put(LIST_BOX + off, run);
    }
    // Its text colours, which list_box_attach (0x00616720) hands the surface when the browser opens: the
    // base's constructor (0x0060bda0) copies the twelve of +0x80..+0xac from list_color_defaults
    // (0x007300a8), in order.
    b.put(LIST_BOX + LIST_BOX_BASE + 0x80, &words(&[0, -1, -1, -1, -1, -1, 1, 1, 1, 1, 1, 1]));
    // Its jgl surface, whose rectangle's address (slot 0xd4, at its +0x24) the file window frames.
    let jgl = if cx.rng.random() < 0.5 { jgl_surface(cx, &[(0x10, "surface_lock_bits"), (0x24, "thiscall1")])? } else { 0 };
    b.put(BOX_FORM_JGL, &d(jgl));
    let controls = |cx: &mut Cx| -> R<Vec<i64>> { Ok(vec![a + FIELD as i64, a + (LIST_BOX + LIST_BOX_FORM) as i64, control(cx)?]) };
    let shown = match host {
        Some(w) => {
            let controls = controls(cx)?;
            let form = window_bytes(cx, &controls)?;
            cx.st.write_sparse(w, &form);
            w
        }
        None if opening && edge == Some(0) => 0,
        None => {
            let controls = controls(cx)?;
            window(cx, &controls)?
        }
    };
    b.put(WINDOW, &d(shown));
    cx.st.write_sparse(a, &b);
    // The current directory, the folder the browser shows, with room for the longest one the stubs'
    // SetCurrentDirectoryA sets (FOLDER_MAX).
    let cwd = place(cx, PATH_SIZE)?;
    cx.st.write(cwd, &[folder, &[0]].concat());
    cx.st.write(CWD_PTR, &words(&[cwd, CWD_MAGIC]));
    let lost = if cx.rng.random() < 0.4 {
        a + FIELD as i64
    } else {
        let bits = cx.rng.getrandbits(32);
        cx.rng.choice(&[0, bits])
    };
    cx.st.write(cx.places["focus_lost"], &d(lost));
    Ok(a)
}

/// A jgl surface with `slots`, and its rectangle (at +0x24), which its slot 0xd0 copies out and 0xd4 gives
/// the address of.
fn jgl_surface(cx: &mut Cx, slots: Slots) -> R<i64> {
    let j = place(cx, 0x34)?;
    let mut all = slots.to_vec();
    all.extend_from_slice(&[(0xD0, "menu_surface_rect"), (0xD4, "menu_surface_area")]);
    write_table(cx, j, &all)?;
    let (x, y) = (cx.rng.randrange(0, 700), cx.rng.randrange(0, 400));
    cx.st.write(j + 0x24, &words(&[x, y, x + cx.rng.randrange(1, 400), y + cx.rng.randrange(1, 400)]));
    Ok(j)
}

/// A live drawing surface's bytes (the drawing world's), its vtable `vtable`, as the governor's dialog
/// has its own; its jgl surface none now and then (where its window's making made none), else a copy of
/// the live one's that also gives its rectangle `rect` (slots 0xd0 and 0xd4, at its +0x24), as the
/// menus' drawn one has it.
fn drawn_surface(cx: &mut Cx, vtable: i64, rect: [i64; 4]) -> R<Vec<u8>> {
    const SURFACE_SIZE: usize = 0x2B8;
    let surface = drawing::value_int(cx, "drawing-surface-live", None)?;
    let mut bytes = read(cx, surface, SURFACE_SIZE);
    bytes[0..4].copy_from_slice(&d(vtable));
    let own = if cx.rng.random() < 0.1 {
        0
    } else {
        let jgl = u32::from_le_bytes(bytes[4..8].try_into().unwrap()) as i64;
        let inner = read(cx, jgl + 4, 0x20);
        let t = table(cx, &drawing::surface_slots_with(&[(0xD0, "menu_surface_rect"), (0xD4, "menu_surface_area")]))?;
        let mut copy = d(t).to_vec();
        copy.extend_from_slice(&inner);
        copy.extend_from_slice(&words(&rect));
        let own = place(cx, 0x34)?;
        cx.st.write(own, &copy);
        own
    };
    bytes[4..8].copy_from_slice(&d(own));
    Ok(bytes)
}

/// The file window (civ3/include/civ3/ui/file_window.h) as its constructor leaves it (`made`: as its
/// window's making finds it, its browser closed, file-browser-closed's) or as it shows: its form the
/// browser's window (window's), its jgl surface none or one with a rectangle, its title the Save
/// dialog's or the load's, its browser (file-browser-open's) and its scroll bar, whose vtable has its
/// show and hide; its bytes but those random.
fn file_window(cx: &mut Cx, edge: Option<usize>, made: bool) -> R<i64> {
    let w = place(cx, FILE_WINDOW_SIZE)?;
    cx.st.write(w, &cx.rng.randbytes(FILE_WINDOW_SIZE as usize));
    let a = browser_in(cx, edge, true, Some(w))?;
    let mut o = Sparse::new(FILE_WINDOW_SIZE as usize);
    // Its surface and its list box's form's, which the popups' frame (its art, popup_frame_art) is drawn
    // on, and the list box's form's own field in its surface (list_box_bytes').
    crate::governor::popup_frame_art(cx)?;
    let vtable = cx.places["file_window_surface_vtable"];
    let surface = drawn_surface(cx, vtable, [0, 0, 0x156, 0x192])?;
    o.put(0x274, &surface);
    let at = IN_WINDOW as usize + LIST_BOX + LIST_BOX_FORM + 0x274;
    let kept = read(cx, w + at as i64, 0x20);
    let mut surface = drawn_surface(cx, u32::from_le_bytes(kept[0..4].try_into().unwrap()) as i64, [0, 0, 0x131, 0x120])?;
    surface[0x1C..0x20].copy_from_slice(&kept[0x1C..0x20]);
    o.put(at, &surface);
    // Its parent, the main screen it is made over (window_create's, a stub here).
    o.put(0x130, &d(cx.places["main_screen"]));
    text(&mut o, 0x574, cx.rng.choice(&[&b"Save Game"[..], b"Load Game"]));
    o.put(SCROLL_BAR, &d(table(cx, &[(0x4, "thiscall1"), (0x8, "thiscall0")])?));
    // Where a key goes (window_key_down's and window_raw_key_down's routing): the text field and the list
    // box's window, with no callbacks or hooks of their own; the field without scroll bars and controls (a
    // line's), the list box's window with its scroll bars, none or each a window without controls, which
    // its list of controls holds (window_create makes them its children).
    let field = IN_WINDOW as usize + FIELD;
    let list = IN_WINDOW as usize + LIST_BOX + LIST_BOX_FORM;
    leaf(&mut o, field, &[]);
    let mut bars = Vec::new();
    for at in [0x26C, 0x270] {
        let bar = if cx.rng.random() < 0.5 {
            0
        } else {
            let b = place(cx, 0x274)?;
            let mut bytes = Sparse::new(0x274);
            bytes.put(0, &d(table(cx, KEY_SLOTS)?));
            bytes.put(0x9C, &d(0));
            bytes.put(0xA0, &d(0));
            leaf(&mut bytes, 0, &[]);
            cx.st.write_sparse(b, &bytes);
            bars.push(b);
            b
        };
        o.put(list + at, &d(bar));
    }
    let nodes = (0..bars.len()).map(|_| place(cx, 0x10)).collect::<R<Vec<i64>>>()?;
    for (k, node) in nodes.iter().enumerate() {
        cx.st.write(*node, &words(&[0, bars[k], 0, nodes[(k + 1) % nodes.len()]]));
    }
    leaf(&mut o, list, &nodes);
    cx.st.write_sparse(w, &o);
    if made {
        let mut b = Sparse::new(SIZE);
        cleared(&mut b);
        text(&mut b, START_FOLDER, cx.rng.choice_ref(&START_FOLDERS));
        b.put(LISTBOX_HANDLE, &d(0));
        cx.st.write_sparse(a, &b);
    }
    Ok(w)
}

/// The window at `at` of `o` without the callbacks and hooks a key reaches (input_callbacks 8 and 9, event
/// hooks 9 to 11) and without scroll bars, its list of controls `nodes`, its cursor on the first.
fn leaf(o: &mut Sparse, at: usize, nodes: &[i64]) {
    o.put(at + 0x14 + 9 * 4, &words(&[0, 0, 0]));
    o.put(at + 0x23C + 8 * 4, &words(&[0, 0]));
    if nodes.is_empty() {
        o.put(at + 0x26C, &words(&[0, 0]));
    }
    let first = nodes.first().copied().unwrap_or(0);
    o.put(at + 0x134, &words(&[0, first, first, nodes.len() as i64, 0]));
}

fn string_at(cx: &mut Cx, s: &[u8]) -> R<i64> {
    let align = cx.rng.randrange_to(4);
    let a = cx.lay.place(cx.rng, s.len() as i64 + 1, align)?;
    cx.st.write(a, &[s, &[0]].concat());
    Ok(a)
}

/// What the constructor leaves of a browser, and its closing: no path, name or file, no extensions, no
/// window or LISTBOX.
fn cleared(b: &mut Sparse) {
    for at in [PATH, NAME, FILE] {
        b.put(at, &[0]);
    }
    b.put(EXTENSION_COUNT, &d(0));
}

/// The browser as its constructor (0x00628c20) leaves it; its flags and state, which it does not set,
/// random.
fn new_browser(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let mut b = Sparse::new(SIZE);
    cleared(&mut b);
    text(&mut b, START_FOLDER, b".");
    b.put(WINDOW, &d(0));
    b.put(LISTBOX_HANDLE, &d(0));
    if edge_or_randrange(cx, edge, 2) != 0 {
        // Set up once before, closed (0x00628cf0) since: its start folder the one it closed in.
        text(&mut b, START_FOLDER, cx.rng.choice_ref(&START_FOLDERS));
    }
    let a = place(cx, SIZE as i64)?;
    cx.st.write_sparse(a, &b);
    Ok(a)
}

fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    match base {
        "file-browser-new" => int(new_browser(cx, edge)?),
        "browser-path" => {
            let e = edge_or_randrange(cx, edge, PATHS.len() as i64);
            int(string_at(cx, &PATHS[e])?)
        }
        "browser-start-folder" => {
            let e = edge_or_randrange(cx, edge, START_FOLDERS_GIVEN.len() as i64);
            match &START_FOLDERS_GIVEN[e] {
                None => {
                    reached(cx, "s0", "0x006297b9 passes its caller's folder, none where it gives none (test ebp,ebp at 0x00629799)");
                    int(0)
                }
                Some(folder) => int(string_at(cx, folder)?),
            }
        }
        "browser-extension" => int(string_at(cx, b".SAV")?),
        "browser-entry" => {
            let name = edge_or_choice(cx, edge, &ENTRIES);
            int(string_at(cx, name)?)
        }
        "file-browser" => int(browser(cx, edge, false)?),
        "file-browser-open" => int(browser(cx, edge, true)?),
        "file-window-made" => int(file_window(cx, edge, true)?),
        "file-window-shown" => int(file_window(cx, edge, false)?),
        "file-window-surface" => int(file_window(cx, edge, false)? + 0x274),
        "file-window-browser" => int(file_window(cx, edge, false)? + IN_WINDOW),
        "file-browser-closed" => {
            let a = browser(cx, edge, true)?;
            let mut b = Sparse::new(SIZE);
            cleared(&mut b);
            text(&mut b, START_FOLDER, cx.rng.choice_ref(&START_FOLDERS));
            b.put(WINDOW, &d(0));
            b.put(LISTBOX_HANDLE, &d(0));
            b.put(FIELD, &d(table(cx, &[(0x4, "thiscall1"), (0x124, "thiscall0")])?));
            cx.st.write_sparse(a, &b);
            int(a)
        }
        "browser-parent" => {
            let only = control(cx)?;
            int(window(cx, &[only])?)
        }
        "browser-folder" => {
            // Never none: the callers pass the start folder, a constant, a buffer of their own, or a name that
            // the click read a byte of.
            let e = edge_or_randrange(cx, edge, MOVES.len() as i64);
            int(string(cx, &MOVES[e])?)
        }
        _ => panic!("file_browser: no kind {base}"),
    }
}

const ORDER: &[&str] = &["file-window-made", "file-window-shown", "file-window-surface", "file-window-browser", "file-browser", "file-browser-open", "browser-folder", "file-browser-new", "browser-path", "browser-start-folder", "browser-extension", "browser-entry", "file-browser-closed", "browser-parent"];
// The file window's guests: the browser's and the drawing world's.
static WINDOW_GUESTS: LazyLock<Vec<(&'static str, Option<i64>)>> =
    LazyLock::new(|| GUESTS.iter().copied().chain(drawing::GUEST_NAMES.iter().map(|n| (*n, None))).collect());
const GUESTS: &[(&str, Option<i64>)] = &[
    ("thiscall0", None),
    ("thiscall1", None),
    ("thiscall2", None),
    ("thiscall3", None),
    ("cdecl1", None),
    ("surface_lock_bits", None),
    ("window_run", None),
    ("menu_surface_rect", None),
    ("menu_surface_area", None),
    ("window_key_one", None),
    ("window_key_two", None),
];

pub fn module() -> Module {
    Module {
        name: "file_browser",
        kinds: vec![
            KindDecl::new("file-browser", 4).guests(GUESTS).files(),
            KindDecl::new("file-browser-open", 4).guests(GUESTS).files(),
            KindDecl::new("browser-folder", MOVES.len() as i64),
            KindDecl::new("file-browser-new", 2),
            KindDecl::new("browser-path", PATHS.len() as i64),
            KindDecl::new("browser-start-folder", START_FOLDERS_GIVEN.len() as i64),
            KindDecl::new("browser-extension", 1),
            KindDecl::new("browser-entry", ENTRIES.len() as i64),
            KindDecl::new("file-browser-closed", 4).guests(GUESTS).files(),
            KindDecl::new("file-window-made", 4).guests(&WINDOW_GUESTS).files().wide(),
            KindDecl::new("file-window-shown", 4).guests(&WINDOW_GUESTS).files().wide(),
            KindDecl::new("file-window-surface", 4).guests(&WINDOW_GUESTS).files().wide(),
            KindDecl::new("file-window-browser", 4).guests(&WINDOW_GUESTS).files().wide(),
            KindDecl::new("browser-parent", 1).guests(GUESTS),
        ],
        looping: Some(Loop::Order(ORDER)),
        value: Some(|cx, k: &Kind, edge| {
            // Its fonts take this kind's guests, but its value isn't the interface's: it doesn't say that
            // allocations hold.
            let held = cx.ctx.allocations_hold;
            begin(cx, k);
            cx.ctx.allocations_hold = held;
            value(cx, k.base, edge)
        }),
        ..Module::default()
    }
}
