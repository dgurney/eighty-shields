//! The scenario list (civ3/game/scenario_list.cpp): the scenario screen with
//! its list box, the screen's three name lists and Conquests!' search's static one, with their
//! nodes and items, the files of the stdio world that the folders' listings find, the scenario's
//! folders of Civilization III and Play the World, and Latest Scenario in the preferences' table.
//!
//! The world's names are 15 bytes at most and compared exactly, and its listings match a pattern's
//! last component only (tools/tester/platform/file.cpp), so that every folder's listing of "*.BIQ" finds
//! the same files: the scenarios' names are short, with their extensions in upper case, the case
//! the patterns have. The name lists' vtable holds copies of the game's fill of an item and free of
//! its name (COPIED), which the lists' add and the search's emptying call; their nodes' and items'
//! virtual bases have vtables of callbacks, which the emptying deletes them through.
//!
//! - slist-screen, slist-campaign-screen: the scenario screen (ecx), of random bytes but its vtable
//!   (thiscall0 at the slots the choice calls), its folders' flag (Conquests!' or the Scenarios
//!   folders; always Conquests!' for the campaign screen, which the Campaigns screen makes with 0),
//!   and its list box's vbtable, the game's, whose second virtual base has thiscall4 at its slot 4
//!   and as many rows as the lists have files (which the set-up's adds would have made); the world
//!   gets scenario files of three extensions, mostly, now and then a directory of such a name;
//! - slist-empty (globals, in place): a list as the screen's destructor leaves it, without nodes,
//!   with stale fields the add does not read;
//! - slist-lists, slist-filled (globals, in place): the three lists as the fill leaves them, in the
//!   order the toml names them: none to four nodes each, of distinct names sorted without case (a
//!   name now and then in two folders, the fill's unstable sort's only ties), with ids that are a
//!   permutation of each list's range in the listings' order and the tags of the folders they come
//!   from (only the first list's, of the current folder, for a screen of Conquests!); slist-filled
//!   has a file at least, as the list box's choice needs;
//! - slist-made (a global): the bit of Conquests!' search's list being made, set or not;
//!   slist-conquests (a global, in place): that list, all zeros (.bss) before it is made, else empty
//!   or with the nodes of earlier searches that found their file, which the search keeps;
//! - slist-vtable (a global): the name lists' vtable, the copies of the item's fill and the name's
//!   free;
//! - slist-civ3-root, slist-ptw-root (globals, in place): the scenario's folders of Civilization III
//!   and Play the World, set already (short ones) or empty, which the getters then set to the game's;
//! - slist-name: the search's name, a campaign's: the name of one of the world's BIQ files without
//!   its extension, of one an earlier search kept, or of none;
//! - slist-id: the list box's choice, the id of one of the lists' files;
//! - slist-latest (a global, in place: Latest Scenario's key): the key, and in the preferences'
//!   table "Prefs Format" 2 (now and then 1, which reads no string) and Latest Scenario: the path of
//!   one of the lists' files, as the list box's choice makes it, in another case now and then,
//!   another path, an empty one, or none.

use crate::{d, ljust, put_string, stem, string, words};
use civ3_gen::args::{Kind, Val};
use civ3_gen::harness::GenError;
use civ3_gen::layout::Layout;
use civ3_gen::random::Random;
use civ3_gen::state::{Sparse, State};
use civ3_gen_core::registry::{CopyRule, KindDecl, Loop, Module};
use civ3_gen_stubs::files_stubs::{ATTR_DIRECTORY, ATTR_NORMAL, F_ATTR, F_NAME, FILE_SIZE, FS_PROFILE, NAME_CAPACITY, NFILES, NPROFILE, PROFILE_ENTRY, PROFILE_KEY, PROFILE_VALUE};
use civ3_gen_world::cx::{Cx, Places};
use civ3_gen_world::files::World;

// The name lists (civ3/include/civ3/game/scenario_list.h): a list's size and the fields the states
// set (its arena and its base's 0, as its constructor makes them), a node's size and an item's. A
// node is its vbtable, id, item, next, prev and its base's vtable and arena; an item its vbtable,
// name, a dword, tag and its base's vtable and arena.
pub const LIST_SIZE: usize = 0x30;
pub const NODE_SIZE: i64 = 0x1C;
pub const ITEM_SIZE: i64 = 0x18;
pub const L_FIRST: usize = 0x08;
pub const L_CURSOR: usize = 0x0C;
const L_COUNT: usize = 0x10;
const L_INDEX: usize = 0x14;
const L_NAME: usize = 0x1C;
const L_UNKNOWN: usize = 0x20;
const L_TAG: usize = 0x24;
const TAG_CONQUESTS: i64 = 0x51434942;
const TAG_PTW: i64 = 0x58434942;
const TAG_CIV3: i64 = 0x20434942;
// The scenario screen: its size, the list box and its vbtable (the game's: the second virtual base
// 0x5d8 bytes from the vbptr), the base's fields, the folders' flag and the vtable's slots that the
// choice calls.
const SCREEN_SIZE: usize = 0x290C;
const LIST_BOX: usize = 0x2230;
const SCENARIOS: usize = 0x2908;
const LIST_BOX_VBTABLE: [i64; 3] = [0xFFFFFFFC, 0x60, 0x5D8];
const BASE: usize = LIST_BOX + 4 + 0x5D8;
const BASE_COUNT: usize = 0xD0;
const SCREEN_SLOTS: [usize; 2] = [0x124, 0x128];
// The scenario's folders' fields' size.
const ROOT_SIZE: usize = 0x104;
// The files of each list's extension, as the world names them; a few of each, so that the lists'
// names repeat across folders now and then.
const NAMES: [[&[u8]; 5]; 3] = [
    [b"a.BIQ", b"B.BIQ", b"c_d.BIQ", b"Ab.BIQ", b"z.BIQ"],
    [b"a.BIX", b"b.BIX", b"Bb.BIX", b"x y.BIX", b"_.BIX"],
    [b"a.BIC", b"C.BIC", b"cc.BIC", b"e (h).BIC", b"q.BIC"],
];
// The tags each list's files have: the current folder's BIQs in the first, the others' BIQs and
// every BIX in the second, every BIC in the third.
const TAGS: [&[i64]; 3] = [&[TAG_CONQUESTS], &[TAG_PTW, TAG_CIV3, TAG_CONQUESTS], &[TAG_CIV3, TAG_PTW, TAG_CONQUESTS]];
const FOLDERS: [&[u8]; 2] = [b"Conquests\\", b"Scenarios\\"];
// The scenario's folders as it holds them: set already, or empty.
const CIV3_ROOTS: [&[u8]; 4] = [b"c\\", b"..\\", b"c", b""];
const PTW_ROOTS: [&[u8]; 4] = [b"p\\", b"..\\Civ3PTW\\", b"p", b""];
// The game's folders, which the getters set where the scenario has none.
const DEFAULT_CIV3_ROOT: &[u8] = b"C:\\Civ3\\";
const DEFAULT_PTW_ROOT: &[u8] = b"C:\\Civ3\\civ3PTW\\";
const LATEST_KEY: &[u8] = b"Latest Scenario";
const FORMAT_KEY: &[u8] = b"Prefs Format";
// The game's copies in the name lists' vtable: the item's fill (slot 0) and the free of its name
// (slot 4).
const COPIED: [&str; 2] = ["name_list_fill_item", "name_list_free_item"];
const SCREEN_GUESTS: &[(&str, Option<i64>)] = &[("thiscall0", None), ("thiscall4", None)];

/// What the kinds of a state tell each other.
struct Lists {
    /// The BIQ files of the world, which the search lists.
    biq: Vec<Vec<u8>>,
    /// The screen's folders' flag.
    scenarios: usize,
    /// The screen's place; 0 for no screen.
    screen: i64,
    /// The next of the three lists.
    index: usize,
    /// The next list's first id.
    ids: i64,
    /// (list, id, name, tag) of the lists' files.
    files: Vec<(usize, i64, &'static [u8], i64)>,
    /// The bit of Conquests!' search's list.
    made: bool,
    /// The names earlier searches kept.
    kept: Vec<Vec<u8>>,
    civ3: &'static [u8],
    ptw: &'static [u8],
}

impl Default for Lists {
    fn default() -> Lists {
        Lists { biq: Vec::new(), scenarios: 1, screen: 0, index: 0, ids: 0, files: Vec::new(), made: true, kept: Vec::new(), civ3: b"", ptw: b"" }
    }
}

/// Most of the world's files renamed scenario files of the lists' extensions, a few of them
/// directories; the names of the BIQ files that are not, which the search lists.
fn name_world(rng: &mut Random, st: &mut State, w: &mut World, lists: &mut Lists) {
    let pool: Vec<&'static [u8]> = NAMES.iter().flatten().copied().collect();
    let count = rng.randrange(2, NFILES) as usize;
    for i in rng.sample_indices(NFILES as usize, count) {
        let name = rng.choice(&pool);
        if w.files.iter().any(|f| &*f.0 == name) {
            continue;
        }
        let rec = w.fs + i as i64 * FILE_SIZE;
        st.write(rec + F_NAME, &ljust(name, NAME_CAPACITY));
        let mut attr = w.files[i].1;
        if attr == 0 || rng.random() < 0.1 {
            attr = if rng.random() < 0.5 { ATTR_DIRECTORY } else { ATTR_NORMAL };
            st.write32(rec + F_ATTR, attr);
        }
        w.files[i].0 = name.into();
        w.files[i].1 = attr;
    }
    lists.biq = w.files.iter().filter(|f| f.1 != 0 && f.1 & ATTR_DIRECTORY == 0 && f.0.ends_with(b".BIQ")).map(|f| f.0.to_vec()).collect();
}

fn screen(cx: &mut Cx, edge: Option<usize>, campaign: bool) -> Result<i64, GenError> {
    let mut s = Sparse::new(SCREEN_SIZE);
    let flag = if campaign {
        0
    } else {
        match edge {
            Some(e) => e % 2,
            None => cx.rng.randrange_to(2) as usize,
        }
    };
    let last = SCREEN_SLOTS[1] as i64 + 4;
    let vtable = cx.lay.place(cx.rng, last, 0)?;
    let mut slots = Sparse::new(last as usize);
    for slot in SCREEN_SLOTS {
        slots.put_u32(slot, cx.guests["thiscall0"].entry());
    }
    cx.st.write_sparse(vtable, &slots);
    s.put_u32(0, vtable);
    let vbtable = cx.lay.place(cx.rng, 4 * LIST_BOX_VBTABLE.len() as i64, 0)?;
    let bytes: Vec<u8> = LIST_BOX_VBTABLE.iter().flat_map(|v| d(*v)).collect();
    cx.st.write(vbtable, &bytes);
    s.put_u32(LIST_BOX + 4, vbtable);
    let base_vtable = cx.lay.place(cx.rng, 8, 0)?;
    cx.st.write32(base_vtable + 4, cx.guests["thiscall4"].entry());
    s.put_u32(BASE, base_vtable);
    s.put(BASE + BASE_COUNT, &[0; 4]);
    s.put_u32(SCENARIOS, flag as i64);
    if cx.ctx.function == "scenario_screen_end" {
        // Its two buttons, which the end hides (their slot 0x170), and its list box's rows (a name list at
        // 0xc0 of the box's base) as the show leaves them: some of the scenarios' names, or none.
        let last = 0x174;
        let buttons = cx.lay.place(cx.rng, last, 0)?;
        cx.st.write32(buttons + 0x170, cx.guests["thiscall0"].entry());
        for at in [0x1488usize, 0x1B5C] {
            s.put_u32(at, buttons);
        }
        let mut rows = constructed(cx.rng, cx.places);
        let n = cx.rng.randrange_to(4) as usize;
        let entries: Vec<(i64, &[u8], i64)> = (0..n).map(|k| (k as i64, cx.rng.choice(&NAMES[0]), TAG_CONQUESTS)).collect();
        nodes(cx.rng, cx.lay, cx.st, cx.places, &entries, &mut rows, None)?;
        if n == 0 {
            rows[L_CURSOR..L_CURSOR + 4].copy_from_slice(&d(0));
        }
        s.put(BASE + 0xC0, &rows);
    }
    let a = cx.lay.place(cx.rng, SCREEN_SIZE as i64, 0)?;
    cx.st.write_sparse(a, &s);
    let lists = cx.ctx.get_or_insert_with(Lists::default);
    lists.scenarios = flag;
    lists.screen = a;
    let w = cx.world.as_deref_mut().expect("a scenario screen's kind has the stdio world");
    name_world(cx.rng, cx.st, w, lists);
    Ok(a)
}

/// A list as its constructor leaves it, its item's fields stale.
pub fn constructed(rng: &mut Random, places: &Places) -> [u8; LIST_SIZE] {
    let mut b = [0u8; LIST_SIZE];
    b[0..4].copy_from_slice(&d(places["name_list_vtable"]));
    b[4..8].copy_from_slice(&d(places["name_list_vbtable"]));
    let stale = rng.getrandbits(32);
    b[L_CURSOR..L_CURSOR + 4].copy_from_slice(&d(rng.choice(&[0, stale])));
    b[L_NAME..L_NAME + 4].copy_from_slice(&d(rng.getrandbits(32)));
    let stale = rng.getrandbits(32);
    b[L_UNKNOWN..L_UNKNOWN + 4].copy_from_slice(&d(rng.choice(&[0, stale])));
    let stale = rng.getrandbits(32);
    b[L_TAG..L_TAG + 4].copy_from_slice(&d(rng.choice(&[TAG_CONQUESTS, TAG_PTW, TAG_CIV3, stale])));
    b[0x28..0x2C].copy_from_slice(&d(rng.getrandbits(32)));
    b
}

/// The list `b` given nodes of (id, name, tag), in their order, in a circle, and its cursor on the
/// node `cursor`, a random one for None, its index with it.
pub fn nodes(rng: &mut Random, lay: &mut Layout, st: &mut State, places: &Places, entries: &[(i64, &[u8], i64)], b: &mut [u8], cursor: Option<usize>) -> Result<(), GenError> {
    if entries.is_empty() {
        return Ok(());
    }
    let n = entries.len();
    let mut at = Vec::with_capacity(n);
    for _ in entries {
        at.push(lay.place(rng, NODE_SIZE, 0)?);
    }
    for (k, (ident, name, tag)) in entries.iter().enumerate() {
        let item = lay.place(rng, ITEM_SIZE, 0)?;
        let text = string(rng, lay, st, name)?;
        let fields = [places["name_item_vbtable"], text, 0, *tag, places["name_item_vtable"], 0];
        st.write(item, &fields.iter().flat_map(|v| d(*v)).collect::<Vec<u8>>());
        let fields = [places["name_node_vbtable"], *ident, item, at[(k + 1) % n], at[(k + n - 1) % n], places["name_node_vtable"], 0];
        st.write(at[k], &fields.iter().flat_map(|v| d(*v)).collect::<Vec<u8>>());
    }
    let k = match cursor {
        Some(k) => k,
        None => rng.randrange_to(n as i64) as usize,
    };
    b[L_FIRST..L_FIRST + 4].copy_from_slice(&d(at[0]));
    b[L_CURSOR..L_CURSOR + 4].copy_from_slice(&d(at[k]));
    b[L_COUNT..L_COUNT + 4].copy_from_slice(&d(n as i64));
    b[L_INDEX..L_INDEX + 4].copy_from_slice(&d(k as i64));
    Ok(())
}

/// One of the screen's lists, the next of the three, as the fill leaves it; the last writes the
/// list box's rows.
fn filled(cx: &mut Cx, edge: Option<usize>, least: bool) -> Result<Vec<i64>, GenError> {
    let own_rows = cx.ctx.function == "scenario_screen_end";
    let lists = cx.ctx.get_or_insert_with(Lists::default);
    let i = lists.index;
    lists.index = i + 1;
    let mut n = if lists.scenarios == 0 && i > 0 {
        0
    } else {
        match edge {
            Some(e) => [0, 1, 4][e],
            None => cx.rng.choice(&[0, 1, 2, 3, 4]),
        }
    };
    if least && i == 0 {
        n = n.max(1);
    }
    // Distinct names, but now and then one in two folders (the same name of another tag), sorted
    // without case.
    let mut names = cx.rng.sample(&NAMES[i], n);
    if n >= 2 && i > 0 && cx.rng.random() < 0.2 {
        names[1] = names[0];
    }
    let mut tags: Vec<i64> = names.iter().map(|_| cx.rng.choice(TAGS[i])).collect();
    if n >= 2 && names[0] == names[1] && tags[0] == tags[1] {
        tags[1] = *TAGS[i].iter().find(|t| **t != tags[0]).unwrap();
    }
    let mut order: Vec<usize> = (0..n).collect();
    order.sort_by_key(|k| names[*k].to_ascii_lowercase());
    let first = lists.ids;
    let mut ids: Vec<i64> = (first..first + n as i64).collect();
    cx.rng.shuffle(&mut ids);
    lists.ids = first + n as i64;
    let entries: Vec<(i64, &[u8], i64)> = order.iter().enumerate().map(|(k, o)| (ids[k], names[*o], tags[*o])).collect();
    let mut b = constructed(cx.rng, cx.places);
    nodes(cx.rng, cx.lay, cx.st, cx.places, &entries, &mut b, None)?;
    for (k, o) in order.iter().enumerate() {
        lists.files.push((i, ids[k], names[*o], tags[*o]));
    }
    // The box's rows' count, which the show sets to all the lists' rows; the end's test has rows of its own.
    if i == 2 && lists.screen != 0 && !own_rows {
        cx.st.write32(lists.screen + (BASE + BASE_COUNT) as i64, lists.ids);
    }
    Ok(words(&b))
}

/// Conquests!' search's list: zeros before it is made, else empty or with the files of earlier
/// searches that found theirs, each search's ids from 0, the cursor on the file the last one found.
fn conquests(cx: &mut Cx, edge: Option<usize>) -> Result<Vec<i64>, GenError> {
    let lists = cx.ctx.get_or_insert_with(Lists::default);
    if !lists.made {
        return Ok(words(&[0; LIST_SIZE]));
    }
    let e = match edge {
        Some(e) => e,
        None => cx.rng.choices_weighted(&[0, 1, 2], &[2.0, 2.0, 1.0], 1)[0],
    };
    let mut b = constructed(cx.rng, cx.places);
    let mut entries: Vec<(i64, &[u8], i64)> = Vec::new();
    for _ in 0..e {
        let n = cx.rng.randrange(1, 4) as usize;
        let names = cx.rng.sample(&NAMES[0], n);
        entries.extend(names.into_iter().enumerate().map(|(k, name)| (k as i64, name, TAG_CONQUESTS)));
    }
    nodes(cx.rng, cx.lay, cx.st, cx.places, &entries, &mut b, None)?;
    lists.kept = entries.iter().map(|(_, name, _)| name.to_vec()).collect();
    Ok(words(&b))
}

fn root(rng: &mut Random, edge: Option<usize>, roots: &[&'static [u8]]) -> &'static [u8] {
    match edge {
        Some(e) => roots[e],
        None => rng.choices_weighted(roots, &[3.0, 3.0, 1.0, 2.0], 1)[0],
    }
}

fn root_bytes(r: &[u8]) -> Val {
    let mut out = Sparse::new(ROOT_SIZE);
    put_string(&mut out, 0, r);
    Val::Bytes(out)
}

/// A folder as its getter gives it: the scenario's with a '\' at its end, or the game's where it
/// has none.
fn effective(r: &[u8], default: &[u8]) -> Vec<u8> {
    if r.is_empty() {
        return default.to_vec();
    }
    let mut out = r.to_vec();
    if !r.ends_with(b"\\") {
        out.push(b'\\');
    }
    out
}

fn swapcase(s: &[u8]) -> Vec<u8> {
    s.iter().map(|b| if b.is_ascii_lowercase() { b.to_ascii_uppercase() } else { b.to_ascii_lowercase() }).collect()
}

/// Latest Scenario's key in place, and the preferences' table's format and Latest Scenario.
fn latest(cx: &mut Cx, edge: Option<usize>) -> Vec<i64> {
    let w = cx.world.as_deref_mut().expect("an slist-latest has the stdio world");
    let lists = cx.ctx.get_or_insert_with(Lists::default);
    let e = match edge {
        Some(e) => e,
        None => cx.rng.choices_weighted(&[0, 1, 2, 3, 4, 5], &[6.0, 3.0, 2.0, 1.0, 1.0, 1.0], 1)[0],
    };
    let folder = FOLDERS[lists.scenarios];
    let paths: Vec<Vec<u8>> = lists
        .files
        .iter()
        .map(|(_, _, name, tag)| {
            let r = match *tag {
                TAG_CIV3 => effective(lists.civ3, DEFAULT_CIV3_ROOT),
                TAG_PTW => effective(lists.ptw, DEFAULT_PTW_ROOT),
                _ => Vec::new(),
            };
            [&r, folder, *name].concat()
        })
        .collect();
    // Empty stays apart from none: e 3 writes an empty value, e 4 no entry.
    let value: Vec<u8> = if e < 2 && !paths.is_empty() {
        let p = cx.rng.choice_ref(&paths);
        if e == 1 { swapcase(p) } else { p.clone() }
    } else if e == 2 {
        [folder, b"gone.BIQ"].concat()
    } else if e == 3 || e == 4 {
        Vec::new()
    } else if !paths.is_empty() {
        cx.rng.choice_ref(&paths).clone()
    } else {
        b"x".to_vec()
    };
    let has_value = e != 4;
    let value = &value[..value.len().min(PROFILE_VALUE as usize - 1)];
    let fmt: &[u8] = if e == 5 { b"1" } else { b"2" };
    // The table rewritten: the format and Latest Scenario (or not) in two of its entries, none in
    // the others, which only the preferences' other tests read.
    let mut table = vec![0u8; (NPROFILE * PROFILE_ENTRY) as usize];
    let at = cx.rng.sample_indices(NPROFILE as usize, 2);
    for (k, key, v, set) in [(at[0], FORMAT_KEY, fmt, true), (at[1], LATEST_KEY, value, has_value)] {
        if set {
            let entry = &mut table[k * PROFILE_ENTRY as usize..];
            entry[..key.len()].copy_from_slice(key);
            entry[PROFILE_KEY as usize..PROFILE_KEY as usize + v.len()].copy_from_slice(v);
        }
    }
    cx.st.write(w.fs + FS_PROFILE, &table);
    w.profile = if has_value { vec![FORMAT_KEY, LATEST_KEY] } else { vec![FORMAT_KEY] };
    words(&ljust(LATEST_KEY, LATEST_KEY.len() as i64 + 1))
}

fn value(cx: &mut Cx, k: &Kind, edge: Option<usize>) -> Result<Val, GenError> {
    // An item whose name the heap cannot copy keeps a null one, which the sort and the searches
    // then read, and the C runtime's atexit needs the thread's data: neither an allocation nor
    // TlsSetValue fails (make_args).
    cx.ctx.allocations_hold = true;
    Ok(match k.base {
        "slist-screen" | "slist-campaign-screen" => Val::Int(screen(cx, edge, k.base == "slist-campaign-screen")?),
        "slist-empty" => Val::Words(words(&constructed(cx.rng, cx.places))),
        "slist-lists" | "slist-filled" => Val::Words(filled(cx, edge, k.base == "slist-filled")?),
        "slist-made" => {
            let made = match edge {
                Some(e) => e as i64,
                None => (cx.rng.random() < 0.8) as i64,
            };
            cx.ctx.get_or_insert_with(Lists::default).made = made != 0;
            Val::Int(made)
        }
        "slist-conquests" => Val::Words(conquests(cx, edge)?),
        "slist-vtable" => Val::Words(COPIED.iter().map(|n| cx.guests[&format!("copy:{n}")].entry()).collect()),
        "slist-civ3-root" => {
            let r = root(cx.rng, edge, &CIV3_ROOTS);
            cx.ctx.get_or_insert_with(Lists::default).civ3 = r;
            root_bytes(r)
        }
        "slist-ptw-root" => {
            let r = root(cx.rng, edge, &PTW_ROOTS);
            cx.ctx.get_or_insert_with(Lists::default).ptw = r;
            root_bytes(r)
        }
        "slist-name" => {
            let e = match edge {
                Some(e) => e,
                None => cx.rng.choices_weighted(&[0, 1, 2], &[5.0, 2.0, 2.0], 1)[0],
            };
            let lists = cx.ctx.get_or_insert_with(Lists::default);
            let gone = [b"gone.BIQ".to_vec()];
            let pool: &[Vec<u8>] = match e {
                0 => &lists.biq,
                1 => &lists.kept,
                _ => &gone,
            };
            let pool = if pool.is_empty() { &gone[..] } else { pool };
            let name = stem(cx.rng.choice_ref(pool));
            Val::Int(string(cx.rng, cx.lay, cx.st, name)?)
        }
        "slist-id" => {
            let listed = &cx.ctx.get_or_insert_with(Lists::default).files;
            assert!(!listed.is_empty(), "an slist-id needs slist-filled lists");
            let of_edge: Vec<i64> = listed.iter().filter(|f| Some(f.0) == edge).map(|f| f.1).collect();
            let all: Vec<i64> = listed.iter().map(|f| f.1).collect();
            Val::Int(cx.rng.choice(if of_edge.is_empty() { &all } else { &of_edge }))
        }
        _ => Val::Words(latest(cx, edge)),
    })
}

pub fn module() -> Module {
    Module {
        name: "scenario_list",
        kinds: vec![
            KindDecl::new("slist-screen", 2).guests(SCREEN_GUESTS).files(),
            KindDecl::new("slist-campaign-screen", 2).guests(SCREEN_GUESTS).files(),
            KindDecl::new("slist-empty", 1),
            KindDecl::new("slist-lists", 3),
            KindDecl::new("slist-filled", 3),
            KindDecl::new("slist-made", 2),
            KindDecl::new("slist-conquests", 3),
            KindDecl::new("slist-vtable", 1),
            KindDecl::new("slist-civ3-root", CIV3_ROOTS.len() as i64),
            KindDecl::new("slist-ptw-root", PTW_ROOTS.len() as i64),
            KindDecl::new("slist-name", 3).files(),
            KindDecl::new("slist-id", 3),
            KindDecl::new("slist-latest", 6).files(),
        ],
        // The screen, which names the world's files and says which folders it lists, then the
        // lists, which the search's name, the choice's id and Latest Scenario take a file of.
        looping: Some(Loop::Order(&[
            "slist-screen", "slist-campaign-screen", "slist-made", "slist-vtable", "slist-civ3-root", "slist-ptw-root", "slist-empty", "slist-lists", "slist-filled", "slist-conquests",
            "slist-name", "slist-id", "slist-latest",
        ])),
        value: Some(value),
        copies: vec![CopyRule { slot: "scenario_list", names: &COPIED, bases: &["slist-vtable"] }],
        ..Module::default()
    }
}
