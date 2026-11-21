//! The campaigns' record and the high scores (civ3/game/hall_of_fame.cpp): the
//! record with its vector of entries, the files of the stdio world that its file, the folder of
//! Conquests!' scenarios, Labels.txt and HighScores.cv3 are, the scenario's civilizations and
//! difficulties that a win's entry names, the Campaigns screen and the Hall of Fame's lists.
//!
//! The record's virtual methods are callbacks (overrides.toml's vtable global): its size is its
//! DataIO's size and 8 (record0), so that its file is small; its write writes nothing (record1);
//! its read (campaign_read) puts up to three entries in use, named "a" or "b" by turns, with scores
//! and difficulties from the queue's result, as a file's would. Its entries' destructor is a
//! callback too (thiscall1), which the vector's own methods, copies of the game's, call. The
//! world's names are 15 bytes at most, so the names are short: the record's file, Labels.txt's and
//! HighScores.cv3's are a letter or two, the scenarios' folder "c\" or none, and the campaigns'
//! labels short prefixes of the world's files' names.
//!
//! - hof-record: the record (ecx), of random bytes but its vtable (the global's), its DataIO's size
//!   (small), its count and its entries: none, or 10 to 13 of them, with room for more now and then,
//!   the count from none to all of them (where create makes the vector grow), each with the entries'
//!   vtable and a name of the world's files, one without its extension, "x", "a", "b" or none;
//!   hof-record-global, the same in place (campaign_record);
//! - hof-entries: the vector of such a record's entries (ecx, the record's +0x24), for its own
//!   methods; hof-entries-pos, one of its places, from its first entry to its end; hof-entries-end, a
//!   place at that one or after it, to the end; hof-count, a count of entries to insert or to make the
//!   vector, none to 13 (the record's own are its count and ten more, and ten);
//! - hof-src: a few entries (none to three) in a row, as the vector's algorithms take a range of its
//!   entries; hof-src-end, its end; hof-dest, as many entries in a row to copy them over, and
//!   hof-dest-end the end of such a row of its own; hof-raw, room for 13 entries of the driver's fill, as a block the vector
//!   allocates holds before its entries are built there;
//! - hof-record-bytes: for the record's read, its two dwords' records ("CMRC"), the count none to four,
//!   and an entry's records (GMRC, as hof-entry-bytes') for each; for the write, room for what it
//!   writes;
//! - hof-file (a global): the pointer to the record's file's name, "h", and the world's file of that
//!   name: one that the mapped file maps, an empty one and a directory, which it does not, none, or a
//!   read-only one, which create cannot make again;
//! - hof-folder (a global, in place): the folder of Conquests!' scenarios, "c\" or none;
//! - hof-scenario-file (a global, in place): the scenario's file whose name a campaign's win at the
//!   end of the game takes: in a folder or two, with an extension, two dots, none, or an empty name;
//! - hof-labels (a global, in place): the 19 labels, the campaigns' names from the tenth: prefixes of
//!   the world's files' names (of the "*.BIQ" that the create lists, two of which the world now has),
//!   others, empty ones (which every name starts with) and long ones;
//! - hof-labels-file (a global): the pointer to Labels.txt's name, "L.txt", and the world's file of
//!   that name: one with #CAMPAIGN_RECORD and 19 lines after it, short ones, which the constructor
//!   copies, one without the key, or none;
//! - hof-name: a campaign's name for record_add: "a", "b" (the read's), "x", or none (a cleared
//!   entry's);
//! - hof-civ, hof-difficulty, hof-player: the index of one of the scenario's civilizations, of its
//!   difficulties and of one of the first four players (a global, screen_player): never another,
//!   which the arrays do not have and the game never passes, nor the barbarians', which no one plays;
//! - hof-civs, hof-difficulties (globals): the scenario's civilizations, four, each a vtable of the
//!   getter (which answers with the object, whose first bytes are then its noun), sparse, as only the
//!   vtables are read, and its difficulties, conquests.biq's eight;
//! - hof-screen: the Campaigns screen (ecx), as far as its background's size and its Next button,
//!   whose vtable has thiscall0 at 8, and the image that pcx_read's stub gives the surface
//!   (HOF_IMAGE): none, or one whose vtable has surface_width and surface_height at 0xd8 and 0xdc;
//! - campaign-form: the Campaigns screen whole (ecx), as its show, paint and buttons find it: its
//!   random bytes but its vtable, its background's size, its buttons' vtables and its set-up's flag,
//!   and hof-screen's image;
//! - hof-scores-out, hof-scores-in (globals, in place): HighScores.cv3's name, "S", and the world's
//!   file of that name, that the writer appends to and the reader reads: none (with a free record for
//!   the writer's), an empty one (the writer's), or 1 to 4 lines as the writer writes them, names with
//!   '_' and without, numbers of every size, the last line with its newline or without; never an empty
//!   one for the reader, whose read then fills its entry with what the stack holds; and no failure of
//!   the world's, which would have the writer's fopen fail (and fprintf crash, as in the game) or a
//!   read fail short of the end, which the reader's loop never reaches;
//! - hof-hall: the Hall of Fame (ecx), of random bytes but its two lists, of none to two nodes each,
//!   whose vtable has thiscall1 at its destructor's slot; hof-form, the same as the whole form at
//!   its global (hall_of_fame) with its vtable, hof-form-surface its surface (+0x274), and
//!   hof-form-global, that in place;
//! - hof-players (a global, players): the first four players' race, difficulty, score (a float) and
//!   victory points (the second of unknown_11c8), where players has them and at their named globals,
//!   which the originals read, and the leader's name that player_leader_name's stub gives (HOF_LEADER):
//!   with spaces, without, empty or with bytes from 0x80 up.

use crate::saves::set_file;
use crate::{d, ljust, spelled, stem, string, words};
use civ3_gen::args::{Kind, Val};
use civ3_gen::harness::{DATA, FIXED_SLOTS_END, GenError, M32};
use civ3_gen::layout::Layout;
use civ3_gen::random::Random;
use civ3_gen::state::{Placed, Sparse, State, Where};
use civ3_gen_checks::{ranges, real_biq};
use civ3_gen_core::registry::{KindDecl, Loop, Module};
use civ3_gen_stubs::files_stubs::{ATTR_ARCHIVE, ATTR_DIRECTORY, ATTR_NORMAL, ATTR_READONLY, F_ATTR, F_SIZE, FILE_SIZE, FS_FAIL, FS_MAP_FAIL, FS_VIEW_FAIL};
use civ3_gen_stubs::marks::hall_of_fame::{HOF_IMAGE, HOF_LEADER};
use civ3_gen_world::cx::{Cx, Places};
use civ3_gen_world::files::{self, IOB_ENTRIES, IOINFO_BLOCK, IOINFO_OSFILE, IOINFO_SIZE, FILE_STRUCT, S_FLAG, World};

// The record and an entry (civ3/include/civ3/game/hall_of_fame.h).
const RECORD_SIZE: usize = 0x34;
const ENTRY_SIZE: usize = 0x348;
const DATAIO_SIZE_FIELD: usize = 0x0C;
const RECORD_COUNT: usize = 0x20;
const RECORD_ENTRIES: usize = 0x24;
const ENTRY_VERSION: usize = 0x1C;
const ENTRY_NAME: usize = 0x20;
const ENTRY_SCORE: usize = 0x128;
const ENTRY_CIVILIZATION: usize = 0x130;
const ENTRY_DIFFICULTY: usize = 0x134;
const ENTRY_CIV_NAME: usize = 0x140;
const ENTRY_DIFFICULTY_NAME: usize = 0x244;
// The record's edge states: the entries' number (0: no vector) and the count.
const RECORD_EDGES: [(i64, i64); 7] = [(10, 0), (10, 3), (10, 10), (11, 11), (0, 0), (13, 2), (12, 12)];
const ENTRY_NAMES: [&[u8]; 4] = [b"x", b"a", b"b", b""];
// The record's file and its edge states: (attributes, 0 for no file; non-empty).
const HOF_NAME: &[u8] = b"h";
const FILE_EDGES: [(i64, bool); 5] = [(ATTR_NORMAL, true), (0, false), (ATTR_NORMAL, false), (ATTR_DIRECTORY, false), (ATTR_ARCHIVE | ATTR_READONLY, true)];
const FOLDERS: [&[u8]; 2] = [b"c\\", b""];
// The scenario's files of a campaign's win (the end of the game's).
const SCENARIO_FILES: [&[u8]; 5] = [b"c\\1 Mesopotamia.biq", b"a\\b\\x.y.biq", b"q\\noext", b"\\.", b"d\\"];
// The labels: 19 of 0x104 bytes, the campaigns' from the tenth.
const LABEL_SIZE: usize = 0x104;
const LABEL_COUNT: usize = 19;
const FIRST_CAMPAIGN: usize = 10;
const LABELS_SIZE: usize = LABEL_SIZE * LABEL_COUNT;
// The scenarios the create lists ("*.BIQ"), and the campaigns' labels' edge states: their prefixes,
// other names, empty ones, long ones.
const SCENARIOS: [&[u8]; 5] = [b"1Ma.BIQ", b"2rx.biq", b"3a.BIQ", b"1M", b"1M.b.BIQ"];
const LONG_LABEL: [u8; 0x42] = spelled(b"1M", b'q', b"");
const LABEL_EDGES: [&[&[u8]]; 5] = [&[b"1M", b"2r", b"3"], &[b"zz"], &[b""], &[b"1Ma", b"1Mab"], &[&LONG_LABEL]];
const LABELS_NAME: &[u8] = b"L.txt";
// HALL_OF_FAME_WIN's lines: the install's, and others of a scenario's own file.
const HALL_LABELS: [[&[u8]; 2]; 24] = [
    [b"HALL OF FAME", b"Ruhmeshalle"], [b"List high scores for", b"Liste"], [b"Everyone", b""], [b":", b":"], [b",", b","],
    [b".", b")"], [b"None", b""], [b"Domination", b"Herrschaft"], [b"Military", b"Milit\xe4r"], [b"Cultural", b"Kultur"],
    [b"Diplomatic", b"Diplomatie"], [b"Space Race ", b"Weltraum"], [b"Retired", b""], [b"Rank", b"Rang"],
    [b"Score", b"Punkte"], [b"Name", b"Name"], [b"Civilization", b"Zivilisation"], [b"Difficulty", b"Stufe"],
    [b"Victory Type", b"Sieg"], [b"All Leaders On", b"Alle"], [b"All Leaders Off", b"Keine"],
    [b"Close (Art goes here?)", b""], [b"(Lost)", b"(Verloren)"], [b"(Won)", b"(Gewonnen)"],
];
const LABELS_KEY: &[u8] = b"#CAMPAIGN_RECORD";
const SCORES_NAME: &[u8] = b"S";
// The text of the sizes the conversions of %d take, signs and all.
const SCORE_NUMBERS: [i64; 9] = [0, 1, -1, 7, 230, 2373, 0x7FFFFFFF, -0x80000000, 100000];
// The civilizations and difficulties: their numbers and records' sizes, and a difficulty's name's
// offset.
const CIVS: i64 = 4;
const CIV_SIZE: i64 = 0x974;
// The scenario's fields of their arrays (scenario.h), which the originals read at their named
// globals.
const SCENARIO_CIVILIZATIONS: i64 = 0x3CC8;
const SCENARIO_DIFFICULTIES: i64 = 0xBB8;
const DIFFICULTIES: usize = 8;
const DIFFICULTY_SIZE: i64 = 0x7C;
// The Campaigns screen (CampaignScreen): its size, the background's size's fields, the Next button's
// place and the vtable slots that the set-up calls on it and on the background's image.
const SCREEN_SIZE: usize = 0x1AA4;
// The whole screen (hall_of_fame.h's CampaignScreen), to its next file's path, its buttons (Exit, the
// Hall of Fame, Next) and its set-up's flag.
const CAMPAIGN_SCREEN_SIZE: usize = 0x1BAC;
const CAMPAIGN_BUTTONS: [usize; 3] = [0x5A0, 0xC74, 0x13CC];
const CAMPAIGN_SHOW_NEXT: usize = 0x1AA0;
const SCREEN_WIDTH: usize = 0x58C;
const SCREEN_HEIGHT: usize = 0x590;
const NEXT_BUTTON: usize = 0x13CC;
const BUTTON_SLOTS: i64 = 0x10;
const IMAGE_SLOTS: i64 = 0xE0;
// The Hall of Fame (HallOfFame): its size, its lists' places, and a node's size and next.
const HALL_SIZE: usize = 0x2544;
// The whole form, to the end of its scroll bar (civ3/include/civ3/game/hall_of_fame.h).
const FORM_SIZE: usize = 0x3904;
const HALL_LISTS: [usize; 2] = [0x252C, 0x2538];
const NODE_SIZE: i64 = 0x11C;
const NODE_NEXT: i64 = 0x118;
// A player's fields (player.h) that the writer reads, and the named globals the originals read them
// at, of race, difficulty, score and victory points.
const PLAYER_SIZE: i64 = 0x20E4;
const PLAYER: [(i64, &str); 4] = [(0x20, "players_race"), (0x30, "players_difficulty"), (0x4C, "players_score"), (0x11CC, "players_victory_points")];
const LEADERS: [&[u8]; 5] = [b"Attila", b"Julius Caesar", b"", b"a  b ", b"\xe9l\xe8ve"];

/// The world's file `name` no more: the record of that name, if any, renamed.
fn no_file(st: &mut State, w: &mut World, name: &[u8]) {
    if let Some(i) = w.files.iter().position(|f| &*f.0 == name) {
        set_file(st, w, i, None, Some(b"z.zz"), None);
    }
}

/// The world's file `name`: one of its records renamed, with `attr` and `data` (as much as its room
/// holds), where a record has a name not in `avoid`.
fn world_file(rng: &mut Random, st: &mut State, w: &mut World, name: &'static [u8], attr: i64, data: &[u8], avoid: &[&[u8]]) {
    let i = match w.files.iter().position(|f| &*f.0 == name) {
        Some(i) => {
            set_file(st, w, i, None, None, None);
            i
        }
        None => {
            let slots: Vec<usize> = w.files.iter().enumerate().filter(|(_, f)| !avoid.contains(&&*f.0)).map(|(i, _)| i).collect();
            if slots.is_empty() {
                return;
            }
            rng.choice(&slots)
        }
    };
    let (at, _, cap) = w.records[i];
    let data = &data[..data.len().min(cap as usize)];
    let directory = attr & ATTR_DIRECTORY != 0;
    set_file(st, w, i, (!directory).then_some(data), Some(name), Some(attr));
    if directory || data.is_empty() {
        st.write32(w.fs + i as i64 * FILE_SIZE + F_SIZE, 0);
        w.records[i] = (at, 0, cap);
        w.files[i] = (name.into(), attr, 0);
    }
}

/// A stream and a handle free for fopen, as the game has them: where every stream is in use, one of
/// them (not a standard one) closed, or where only the standard ones are, a table as the C runtime's
/// start makes it, _iob's 20 streams, those after the standard ones free; where every handle is open,
/// the last of the first block closed.
pub fn free_stream(rng: &mut Random, lay: &mut Layout, st: &mut State, places: &Places, w: &mut World) -> Result<(), GenError> {
    if w.idle_streams.is_empty() && !w.table.contains(&0) {
        match w.streams.iter().copied().find(|a| !w.std_streams.contains(a)) {
            Some(busy) => {
                st.write32(busy + S_FLAG, 0);
                let k = w.streams.iter().position(|a| *a == busy).unwrap();
                w.streams.remove(k);
                w.idle_streams.push(busy);
            }
            None => {
                let iob = places["_iob"];
                let table = lay.place(rng, 4 * IOB_ENTRIES, 0)?;
                let entries: Vec<u8> = (0..IOB_ENTRIES).flat_map(|i| d(iob + i * FILE_STRUCT)).collect();
                st.write(table, &entries);
                for i in 3..IOB_ENTRIES {
                    st.write32(iob + i * FILE_STRUCT + S_FLAG, 0);
                }
                st.write32(places["__piob"], table);
                st.write32(places["_nstream"], IOB_ENTRIES);
            }
        }
    }
    if w.closed_fhs.is_empty() && !w.pioinfo.is_empty() {
        let entry = w.pioinfo[0] + (IOINFO_BLOCK - 1) * IOINFO_SIZE;
        st.write32(entry, M32);
        st.write(entry + IOINFO_OSFILE, &[0]);
        w.closed_fhs.push(IOINFO_BLOCK - 1);
    }
    Ok(())
}

/// "hof-names": the world's names, once the labels gave it its scenarios.
struct Names(Vec<Vec<u8>>);

/// The labels in place, and the world's scenarios that the create lists: two of SCENARIOS, of the
/// world's other files' records.
fn labels(cx: &mut Cx, edge: Option<usize>) -> Vec<i64> {
    let w = cx.world.as_deref_mut().expect("the labels' kind has the stdio world");
    let names = match edge {
        Some(e) => LABEL_EDGES[e],
        None => cx.rng.choice(&LABEL_EDGES),
    };
    let mut data = vec![0u8; LABELS_SIZE];
    for k in 0..LABEL_COUNT {
        let s = if k >= FIRST_CAMPAIGN {
            cx.rng.choice(names).to_vec()
        } else {
            let n = cx.rng.randrange_to(8) as usize;
            let mut text = files::text_bytes(cx.rng, n);
            text.retain(|b| *b != 0);
            text
        };
        data[k * LABEL_SIZE..k * LABEL_SIZE + s.len()].copy_from_slice(&s);
    }
    for name in cx.rng.sample(&SCENARIOS, 2) {
        let attr = if cx.rng.random() < 0.1 { ATTR_DIRECTORY } else { ATTR_NORMAL };
        let text = files::text_bytes(cx.rng, 4);
        world_file(cx.rng, cx.st, w, name, attr, &text, &[HOF_NAME, LABELS_NAME, SCORES_NAME]);
    }
    cx.ctx.set(Names(w.files.iter().filter(|f| f.1 != 0).map(|f| f.0.to_vec()).collect()));
    words(&data)
}

/// The functions whose entries' records go by their version and their DataIO's size (the
/// record's read, write and size and an entry's write and size): their entries have the version that a clear (1) or an
/// old file's read (0) leaves, and the size of the block that the read or write set last.
const VERSIONED: [&str; 5] =
    ["campaign_record_read", "campaign_record_write", "campaign_record_record_size", "campaign_entry_write", "campaign_entry_record_size"];

/// An entry, of random bytes (the driver's fill) but its vtable, its name and its texts, and for
/// the VERSIONED functions its version and its DataIO's size.
fn entry(rng: &mut Random, places: &Places, names: &[Vec<u8>], versioned: bool) -> Sparse {
    let mut e = Sparse::new(ENTRY_SIZE);
    e.put_u32(0, places["campaign_entry_vtable"]);
    if versioned {
        let version = if rng.random() < 0.8 { 1 } else { 0 };
        e.put_u32(ENTRY_VERSION, version);
        e.put_u32(DATAIO_SIZE_FIELD, if version >= 1 { 0x208 } else { 0x120 });
    }
    let pick = rng.random();
    let name: &[u8] = if !names.is_empty() && pick < 0.3 {
        rng.choice_ref(names)
    } else if !names.is_empty() && pick < 0.5 {
        stem(rng.choice_ref(names))
    } else {
        rng.choice(&ENTRY_NAMES)
    };
    let civ = rng.choice(&[b"Huns" as &[u8], b""]);
    let difficulty = rng.choice(&[b"Regent" as &[u8], b""]);
    for (at, s) in [(ENTRY_NAME, name), (ENTRY_CIV_NAME, civ), (ENTRY_DIFFICULTY_NAME, difficulty)] {
        e.put(at, &ljust(s, 0x104));
    }
    let any = rng.randrange_to(1 << 16);
    e.put_u32(ENTRY_SCORE, rng.choice(&[-1, 0, 230, any]));
    e.put_u32(ENTRY_DIFFICULTY, rng.randrange_to(8));
    // A RACE record's index, record_add's (the screen player's race).
    e.put_u32(ENTRY_CIVILIZATION, rng.randrange_to(CIVS));
    e
}

/// An entry's FOURCC, as campaign_entry_set_fourcc gives it.
const GMRC: i64 = u32::from_le_bytes(*b"GMRC") as i64;
/// The bytes of an entry's file records as campaign_entry_read takes them: its version's, its fields' from its
/// name to its race (0x120 bytes), and from version 1 its names' (0x208). Edge 0 and 1 are versions 0 and 1; 2 a
/// fields' record shorter than the block (a file of an older entry); 3 a record of another FOURCC, which the
/// read refuses (a damaged file).
const ENTRY_BYTES_EDGES: usize = 4;
fn entry_bytes(cx: &mut Cx, edge: Option<usize>) -> Result<i64, GenError> {
    let e = edge.unwrap_or_else(|| if cx.rng.random() < 0.8 { 1 } else { cx.rng.randrange_to(ENTRY_BYTES_EDGES as i64) as usize });
    let version = match e {
        0 => 0,
        1 | 3 => cx.rng.choice(&[1, 1, 2]),
        _ => cx.rng.randrange_to(2),
    };
    let fields = if e == 2 { cx.rng.randrange(0, 0x120) } else { 0x120 };
    let mut out = Vec::new();
    for (n, size) in [(0, 4), (1, fields), (2, 0x208)] {
        let fourcc = if e == 3 && n == 1 { GMRC ^ 0x20 } else { GMRC };
        out.extend_from_slice(&(fourcc as u32).to_le_bytes());
        out.extend_from_slice(&(size as u32).to_le_bytes());
        if n == 0 {
            out.extend_from_slice(&(version as u32).to_le_bytes());
        } else {
            out.extend(cx.rng.randbytes(size as usize));
        }
    }
    let a = cx.lay.place(cx.rng, out.len() as i64, 0)?;
    cx.st.write(a, &out);
    Ok(a)
}

/// The record (RECORD_EDGES), its entries placed.
fn record(cx: &mut Cx, edge: Option<usize>) -> Result<Sparse, GenError> {
    let (n, mut count) = match edge {
        Some(e) => RECORD_EDGES[e],
        None => {
            let n = cx.rng.randrange(10, 13);
            let last = [RECORD_EDGES[0], RECORD_EDGES[1], RECORD_EDGES[2], RECORD_EDGES[3], (n, -1)];
            cx.rng.choice(&last)
        }
    };
    if count < 0 {
        count = if cx.rng.random() < 0.85 { cx.rng.randrange_to(n + 1) } else { n };
    }
    let mut r = Sparse::new(RECORD_SIZE);
    r.put_u32(0, cx.places["campaign_record_vtable"]);
    r.put_u32(DATAIO_SIZE_FIELD, cx.rng.randrange_to(0x100));
    r.put_u32(RECORD_COUNT, count);
    if n != 0 {
        let room = n + if cx.rng.random() < 0.3 { cx.rng.randrange(1, 3) } else { 0 };
        let size = ENTRY_SIZE as i64;
        let first = cx.lay.place(cx.rng, room * size, 0)?;
        let names = cx.ctx.get::<Names>().map_or(&[][..], |n| &n.0);
        for k in 0..room {
            let e = entry(cx.rng, cx.places, names, VERSIONED.contains(&cx.ctx.function.as_str()));
            cx.st.write_sparse(first + k * size, &e);
        }
        r.put_u32(RECORD_ENTRIES + 4, first);
        r.put_u32(RECORD_ENTRIES + 8, first + n * size);
        r.put_u32(RECORD_ENTRIES + 12, first + room * size);
    } else {
        r.put(RECORD_ENTRIES + 4, &[0; 12]);
    }
    Ok(r)
}

/// The vector of entries that the methods' kinds made: its first entry and its end, and its last
/// place given.
#[derive(Clone, Copy)]
struct Vector {
    first: i64,
    last: i64,
    pos: i64,
}

/// The range of entries the algorithms' kinds made: its first entry and their count.
#[derive(Clone, Copy)]
struct Range(i64, i64);

/// `n` entries in a row, placed.
fn entries(cx: &mut Cx, n: i64) -> Result<i64, GenError> {
    let first = cx.lay.place(cx.rng, (n * ENTRY_SIZE as i64).max(4), 0)?;
    let names = cx.ctx.get::<Names>().map_or(Vec::new(), |n| n.0.clone());
    for k in 0..n {
        let mut e = entry(cx.rng, cx.places, &names, VERSIONED.contains(&cx.ctx.function.as_str()));
        e.put_u32(8, GMRC);
        cx.st.write_sparse(first + k * ENTRY_SIZE as i64, &e);
    }
    Ok(first)
}

/// The record's file records that its read reads: its two dwords' and its entries'.
fn record_bytes(cx: &mut Cx) -> Result<i64, GenError> {
    if cx.ctx.function != "campaign_record_read" {
        return Ok(cx.lay.place(cx.rng, 0x10 + 5 * 0x340, 0)?);
    }
    let n = cx.rng.randrange_to(5);
    let mut out = Vec::new();
    for v in [cx.rng.randrange_to(2), n] {
        out.extend_from_slice(&(CMRC as u32).to_le_bytes());
        out.extend_from_slice(&4u32.to_le_bytes());
        out.extend_from_slice(&(v as u32).to_le_bytes());
    }
    for _ in 0..n {
        for size in [4, 0x120, 0x208] {
            out.extend_from_slice(&(GMRC as u32).to_le_bytes());
            out.extend_from_slice(&(size as u32).to_le_bytes());
            out.extend(cx.rng.randbytes(size));
        }
    }
    let a = cx.lay.place(cx.rng, out.len() as i64, 0)?;
    cx.st.write(a, &out);
    Ok(a)
}

/// The record's FOURCC.
const CMRC: i64 = u32::from_le_bytes(*b"CMRC") as i64;
/// The counts of entries the vector's methods take: none, one, a few, ten (the reset's) and more.
const COUNTS: [i64; 6] = [0, 1, 2, 3, 10, 13];

fn labels_text(rng: &mut Random, key: bool) -> Vec<u8> {
    let mut out = Vec::new();
    // Each label a word or two, as Labels.txt's are (none empty or of spaces alone, which its
    // reader's trim walks back past).
    let mut lines = Vec::new();
    for _ in 0..LABEL_COUNT + 1 {
        let n = rng.randrange(1, 6);
        let line: Vec<u8> = (0..n).map(|_| rng.choice(b"abcXYZ")).collect();
        lines.push(line);
    }
    for line in [b"x" as &[u8], if key { LABELS_KEY } else { b"#OTHER" }].into_iter().chain(lines.iter().map(|l| &l[..])) {
        out.extend(line);
        out.extend(b"\r\n");
    }
    out
}

fn score_lines(rng: &mut Random) -> Vec<u8> {
    let mut text = Vec::new();
    for _ in 0..rng.randrange(1, 5) {
        text.extend(rng.choice(&[b"Attila" as &[u8], b"Julius_Caesar", b"a_", b"x"]));
        for _ in 0..5 {
            text.extend(format!(" {}", rng.choice(&SCORE_NUMBERS)).bytes());
        }
        text.extend(rng.choice(&[b"\n" as &[u8], b"\r\n"]));
    }
    if rng.random() < 0.3 {
        while matches!(text.last(), Some(b'\r' | b'\n')) {
            text.pop();
        }
    }
    text
}

fn score_file(cx: &mut Cx, k: &Kind, edge: Option<usize>) -> Result<Vec<i64>, GenError> {
    let w = cx.world.as_deref_mut().expect("the scores' kind has the stdio world");
    // No failure of the world's that would make fopen fail (fprintf then writes to no stream, and
    // the game crashes too) or a read fail short of the end (whose fscanf never reaches it).
    cx.st.write32(w.fs + FS_FAIL, 0);
    let reader = k.base == "hof-scores-in";
    let e = match edge {
        Some(e) => e,
        None if reader => cx.rng.choices_weighted(&[0, 1], &[1.0, 3.0], 1)[0],
        None => cx.rng.choices_weighted(&[0, 1, 2], &[1.0, 3.0, 4.0], 1)[0],
    };
    // The reader's file has lines (1), the writer's none or lines (1, 2).
    let lines = if reader { e == 1 } else { e == 2 };
    if !reader {
        free_stream(cx.rng, cx.lay, cx.st, cx.places, w)?;
    }
    let others = |w: &World, least: i64| -> Vec<usize> {
        (0..w.files.len()).filter(|i| w.records[*i].2 >= least && &*w.files[*i].0 != HOF_NAME && &*w.files[*i].0 != LABELS_NAME).collect()
    };
    if e == 0 {
        no_file(cx.st, w, SCORES_NAME);
        // A record free for fopen's new file.
        if w.files.iter().all(|f| f.1 != 0) {
            let i = cx.rng.choice(&others(w, 0));
            cx.st.write32(w.fs + i as i64 * FILE_SIZE + F_ATTR, 0);
            w.files[i].1 = 0;
            w.files[i].2 = 0;
        }
    } else {
        let text = if lines { score_lines(cx.rng) } else { Vec::new() };
        let room = others(w, text.len() as i64 + 0x40);
        no_file(cx.st, w, SCORES_NAME);
        if !room.is_empty() {
            let i = cx.rng.choice(&room);
            set_file(cx.st, w, i, Some(if text.is_empty() { b"\0" } else { &text }), Some(SCORES_NAME), Some(ATTR_NORMAL));
            if text.is_empty() {
                cx.st.write32(w.fs + i as i64 * FILE_SIZE + F_SIZE, 0);
                w.records[i].1 = 0;
                w.files[i] = (SCORES_NAME.into(), ATTR_NORMAL, 0);
            }
        }
    }
    Ok(words(&ljust(SCORES_NAME, 16)))
}

fn value(cx: &mut Cx, k: &Kind, edge: Option<usize>) -> Result<Val, GenError> {
    // The vectors of entries and the lists' nodes are allocated without a check, and the C runtime's
    // streams need the thread's data: neither an allocation nor TlsSetValue fails
    // (make_args).
    cx.ctx.allocations_hold = true;
    Ok(match k.base {
        "hof-difficulty" => Val::Int(match edge {
            Some(e) => e as i64,
            None => cx.rng.randrange_to(DIFFICULTIES as i64),
        }),
        // Never the barbarians' (0): no one plays them, so they are neither a campaign's civilization
        // nor the screen's player.
        "hof-civ" | "hof-player" => Val::Int(match edge {
            Some(e) => e as i64 + 1,
            None => cx.rng.randrange(1, CIVS),
        }),
        "hof-folder" => {
            let s = match edge {
                Some(e) => FOLDERS[e],
                None => cx.rng.choice(&FOLDERS),
            };
            Val::Words(words(&ljust(s, 12)))
        }
        "hof-scenario-file" => {
            let name = match edge {
                Some(e) => SCENARIO_FILES[e],
                None => cx.rng.choice(&SCENARIO_FILES),
            };
            Val::Words(words(&ljust(name, name.len() as i64 + 4 - name.len() as i64 % 4)))
        }
        "hof-name" => {
            let s = match edge {
                Some(e) => ENTRY_NAMES[e],
                None => cx.rng.choice(&ENTRY_NAMES),
            };
            Val::Int(string(cx.rng, cx.lay, cx.st, s)?)
        }
        "hof-civs" => {
            // Each civilization's vtable, getter at its noun's slot (0x18), at its record's place;
            // the array is sparse.
            let vtable = cx.lay.place(cx.rng, 0x24, 0)?;
            let getter = cx.guests["getter"].entry();
            let slots: Vec<u8> = (0..9).flat_map(|k| d(if k == 6 { getter } else { cx.rng.getrandbits(32) })).collect();
            cx.st.write(vtable, &slots);
            let width = 0x10000 - 0x100 - CIVS * CIV_SIZE - FIXED_SLOTS_END;
            let first = cx.lay.probe(cx.rng, DATA + FIXED_SLOTS_END, width, 0, CIV_SIZE, CIVS, 4, 1000).expect("no room in the data region for the civilizations");
            for k in 0..CIVS {
                cx.lay.push_span((first + k * CIV_SIZE, first + k * CIV_SIZE + 4));
            }
            for k in 0..CIVS {
                cx.st.write32(first + k * CIV_SIZE, vtable);
            }
            cx.st.write32(cx.places["scenario"] + SCENARIO_CIVILIZATIONS, first);
            Val::Int(first)
        }
        "hof-difficulties" => {
            // conquests.biq's DIFF records, whole, as its reader leaves them.
            let real = real_biq::first_file_records("DIFF");
            assert!(real.len() >= DIFFICULTIES, "conquests.biq has fewer DIFF records than a game's eight");
            let size = DIFFICULTIES as i64 * DIFFICULTY_SIZE;
            let width = 0x10000 - 0x100 - size - FIXED_SLOTS_END;
            let first = cx.lay.probe(cx.rng, DATA + FIXED_SLOTS_END, width, 0, 0, 1, size, 1000).expect("no room in the data region for the difficulties");
            cx.lay.push_span((first, first + size));
            let records: Vec<u8> = real[..DIFFICULTIES].iter().flat_map(|body| real_biq::memory("DIFF", body)).collect();
            cx.st.write(first, &records);
            // The scenario's field too, which the hand-written code reads, where the global has a
            // place of its own.
            cx.st.write32(cx.places["scenario"] + SCENARIO_DIFFICULTIES, first);
            Val::Int(first)
        }
        "hof-screen" => {
            let mut screen = Sparse::new(SCREEN_SIZE);
            for at in [SCREEN_WIDTH, SCREEN_HEIGHT] {
                let any = cx.rng.getrandbits(32);
                screen.put_u32(at, cx.rng.choice(&[0, 1, 0x400, 0x300, any]));
            }
            let button = cx.lay.place(cx.rng, 4 * BUTTON_SLOTS, 0)?;
            let thiscall0 = cx.guests["thiscall0"].entry();
            cx.st.write32(button + 8, thiscall0);
            screen.put_u32(NEXT_BUTTON, button);
            let a = cx.lay.place(cx.rng, SCREEN_SIZE as i64, 0)?;
            cx.st.write_sparse(a, &screen);
            let mut image = 0;
            if edge == Some(1) || edge.is_none() && cx.rng.random() < 0.8 {
                let vt = cx.lay.place(cx.rng, IMAGE_SLOTS, 0)?;
                let width = cx.guests["surface_width"].entry();
                let height = cx.guests["surface_height"].entry();
                cx.st.write32(vt + 0xD8, width);
                cx.st.write32(vt + 0xDC, height);
                image = cx.lay.place(cx.rng, 0x10, 0)?;
                cx.st.write32(image, vt);
            }
            cx.st.write32(HOF_IMAGE, image);
            Val::Int(a)
        }
        "campaign-form" => {
            // Its bytes random but its vtable (its close, button, run, end and redraw), its background's size
            // (the PCX file's), its three buttons' vtables (their show, hide and redraw) and its set-up's
            // flag.
            let mut screen = Sparse::new(CAMPAIGN_SCREEN_SIZE);
            screen.put(0, &cx.rng.randbytes(CAMPAIGN_SCREEN_SIZE));
            let slots = |cx: &mut Cx, list: &[(i64, &str)]| -> Result<i64, GenError> {
                let vt = cx.lay.place(cx.rng, list.iter().map(|s| s.0).max().unwrap() + 4, 0)?;
                for (at, name) in list {
                    let entry = cx.guests[*name].entry();
                    cx.st.write32(vt + at, entry);
                }
                Ok(vt)
            };
            screen.put_u32(0, slots(cx, &[(0x8, "thiscall0"), (0xD4, "thiscall1"), (0x110, "thiscall3"), (0x114, "thiscall0"), (0x124, "thiscall0")])?);
            let any = cx.rng.randrange(1, 0x800);
            screen.put_u32(SCREEN_WIDTH, cx.rng.choice(&[0x400, 0x320, any]));
            let any = cx.rng.randrange(1, 0x600);
            screen.put_u32(SCREEN_HEIGHT, cx.rng.choice(&[0x300, 0x258, any]));
            for at in CAMPAIGN_BUTTONS {
                screen.put_u32(at, slots(cx, &[(0x4, "thiscall1"), (0x8, "thiscall0"), (0x124, "thiscall0")])?);
            }
            screen.put(CAMPAIGN_SHOW_NEXT, &[cx.rng.randrange_to(2) as u8]);
            let a = cx.lay.place(cx.rng, CAMPAIGN_SCREEN_SIZE as i64, 0)?;
            cx.st.write_sparse(a, &screen);
            // The image that pcx_read's stub gives its set-up's surface, as hof-screen's.
            let mut image = 0;
            if cx.rng.random() < 0.8 {
                let vt = cx.lay.place(cx.rng, IMAGE_SLOTS, 0)?;
                let width = cx.guests["surface_width"].entry();
                let height = cx.guests["surface_height"].entry();
                cx.st.write32(vt + 0xD8, width);
                cx.st.write32(vt + 0xDC, height);
                image = cx.lay.place(cx.rng, 0x10, 0)?;
                cx.st.write32(image, vt);
            }
            cx.st.write32(HOF_IMAGE, image);
            Val::Int(a)
        }
        "hof-hall" | "hof-form" | "hof-form-surface" | "hof-form-global" => {
            let mut hall = Sparse::new(if k.base == "hof-hall" { HALL_SIZE } else { FORM_SIZE });
            let vt = cx.lay.place(cx.rng, 0x20, 0)?;
            cx.st.write32(vt, cx.guests["thiscall1"].entry());
            for at in HALL_LISTS {
                let n = match edge {
                    Some(e) => e,
                    None => cx.rng.randrange_to(3) as usize,
                };
                let mut nodes = Vec::with_capacity(n);
                for _ in 0..n {
                    nodes.push(cx.lay.place(cx.rng, NODE_SIZE, 0)?);
                }
                for (k, node) in nodes.iter().enumerate() {
                    cx.st.write32(*node, vt);
                    cx.st.write32(node + NODE_NEXT, nodes.get(k + 1).copied().unwrap_or(0));
                }
                hall.put_u32(at + 4, nodes.first().copied().unwrap_or(0));
            }
            if k.base == "hof-hall" {
                let a = cx.lay.place(cx.rng, HALL_SIZE as i64, 0)?;
                cx.st.write_sparse(a, &hall);
                return Ok(Val::Int(a));
            }
            // The whole form at its global, the only one there is, whose destructor's callees
            // are the stubs': its vtable is the global's first dword.
            let a = cx.places["hall_of_fame"];
            let vtable = cx.places["hall_of_fame_vtable"];
            hall.put_u32(0, vtable);
            cx.st.write_sparse(a, &hall);
            Val::Int(match k.base {
                "hof-form" => a,
                // Its surface's `this`, which the surface's vtable's slots get.
                "hof-form-surface" => a + 0x274,
                _ => vtable,
            })
        }
        "hof-players" => {
            let leader = match edge {
                Some(e) => LEADERS[e],
                None => cx.rng.choice(&LEADERS),
            };
            let name = string(cx.rng, cx.lay, cx.st, leader)?;
            cx.st.write32(HOF_LEADER, name);
            for k in 0..4 {
                // A score and victory points as a game's are.
                let race = cx.rng.randrange_to(32);
                let difficulty = cx.rng.randrange_to(8);
                let any = cx.rng.uniform(0.0, 5000.0);
                let score = (cx.rng.choice(&[0.0, 230.5, 2373.0, any]) as f32).to_bits() as i64;
                let any = cx.rng.randrange_to(4000);
                let victory = cx.rng.choice(&[0, 230, 3730, any]);
                for ((off, named), v) in PLAYER.into_iter().zip([race, difficulty, score, victory]) {
                    cx.st.write32(cx.places["players"] + PLAYER_SIZE * k + off, v);
                    cx.st.write32(cx.places[named] + PLAYER_SIZE * k, v);
                }
            }
            // The global's first dword, the first player's vtable: an object's address, as in a
            // game.
            let vtable = cx.lay.place(cx.rng, 0x40, 0)?;
            cx.st.write(vtable, &[0; 0x40]);
            Val::Int(vtable)
        }
        "hof-labels" => Val::Words(labels(cx, edge)),
        "hof-file" => {
            let w = cx.world.as_deref_mut().expect("the record's file has the stdio world");
            let (attr, filled) = match edge {
                Some(e) => FILE_EDGES[e],
                None => cx.rng.choices_weighted(&FILE_EDGES, &[5.0, 3.0, 2.0, 1.0, 1.0], 1)[0],
            };
            let data = if filled {
                let n = cx.rng.randrange(1, 0x40) as usize;
                cx.rng.randbytes(n)
            } else {
                Vec::new()
            };
            if attr == 0 {
                no_file(cx.st, w, HOF_NAME);
            } else {
                world_file(cx.rng, cx.st, w, HOF_NAME, attr, &data, &[LABELS_NAME, SCORES_NAME]);
            }
            // Now and then the world's mappings, or their views, fail.
            if cx.rng.random() < 0.1 {
                let field = cx.rng.choice(&[FS_MAP_FAIL, FS_VIEW_FAIL]);
                cx.st.write32(w.fs + field, 1);
            }
            Val::Int(string(cx.rng, cx.lay, cx.st, HOF_NAME)?)
        }
        "hof-labels-file" => {
            let w = cx.world.as_deref_mut().expect("Labels.txt's kind has the stdio world");
            let e = match edge {
                Some(e) => e,
                None => cx.rng.choices_weighted(&[0, 1, 2], &[6.0, 1.0, 1.0], 1)[0],
            };
            if e < 2 {
                let text = labels_text(cx.rng, e == 0);
                let room: Vec<usize> = (0..w.files.len()).filter(|i| w.records[*i].2 >= text.len() as i64 && &*w.files[*i].0 != HOF_NAME).collect();
                if !room.is_empty() {
                    let i = cx.rng.choice(&room);
                    set_file(cx.st, w, i, Some(&text), Some(LABELS_NAME), Some(ATTR_NORMAL));
                }
            } else {
                no_file(cx.st, w, LABELS_NAME);
            }
            Val::Int(string(cx.rng, cx.lay, cx.st, LABELS_NAME)?)
        }
        "hall-labels-file" => {
            // The Hall of Fame's labels' file (its set-up's): the pointer to Labels.txt's name and the
            // world's file of that name, with HALL_OF_FAME_WIN's 24 lines after another section, or
            // without the section (a scenario's own Labels.txt), which leaves the labels cleared. A stream
            // and a handle free for its reader's fopen, and no failure of the stdio world's, as the game
            // reads its files whole (interface_art.rs's text_files).
            let w = cx.world.as_deref_mut().expect("Labels.txt's kind has the stdio world");
            cx.st.write32(w.fs + FS_FAIL, 0);
            free_stream(cx.rng, cx.lay, cx.st, cx.places, w)?;
            let with_section = edge != Some(1) && cx.rng.random() < 0.85;
            let mut text = b"#HOF_CAMPAIGN\r\nRecord\r\n\r\n".to_vec();
            if with_section {
                text.extend_from_slice(b"#HALL_OF_FAME_WIN\r\n");
                for k in 0..24 {
                    let line: &[u8] = cx.rng.choice(&HALL_LABELS[k]);
                    text.extend_from_slice(line);
                    text.extend_from_slice(b"\r\n");
                }
            }
            let room: Vec<usize> = (0..w.files.len()).filter(|i| w.records[*i].2 >= text.len() as i64 && &*w.files[*i].0 != HOF_NAME).collect();
            if let Some(&i) = room.first() {
                let i = if room.len() > 1 { cx.rng.choice(&room) } else { i };
                set_file(cx.st, w, i, Some(&text), Some(LABELS_NAME), Some(ATTR_NORMAL));
            }
            Val::Int(string(cx.rng, cx.lay, cx.st, LABELS_NAME)?)
        }
        "hof-scores-out" | "hof-scores-in" => Val::Words(score_file(cx, k, edge)?),
        "hof-record-global" => Val::Bytes(record(cx, edge)?),
        // An entry of the record, as its constructor and set_fourcc make it.
        "hof-entry" => {
            let names = cx.ctx.get::<Names>().map_or(Vec::new(), |n| n.0.clone());
            let mut e = entry(cx.rng, cx.places, &names, VERSIONED.contains(&cx.ctx.function.as_str()));
            e.put_u32(8, GMRC);
            let a = cx.lay.place(cx.rng, ENTRY_SIZE as i64, 0)?;
            cx.st.write_sparse(a, &e);
            Val::Int(a)
        }
        "hof-entry-bytes" => Val::Int(entry_bytes(cx, edge)?),
        "hof-entries" => {
            // An erase's vector has entries: its one caller erases what the record's constructor made
            // (campaign_record_construct, after its resize to ten).
            // A resize's is the new record's, without storage: its one caller resizes the vector its
            // constructor has just made empty (campaign_record_construct, 0x004a89d0).
            let edge = if cx.ctx.function == "campaign_entries_erase" && edge.is_some_and(|e| RECORD_EDGES[e].0 == 0) {
                Some(0)
            } else if cx.ctx.function == "campaign_entries_resize" {
                Some(RECORD_EDGES.iter().position(|r| r.0 == 0).expect("an edge without entries"))
            } else {
                edge
            };
            let r = record(cx, edge)?;
            let a = cx.lay.place(cx.rng, RECORD_SIZE as i64, 0)?;
            cx.st.write_sparse(a, &r);
            let first = r.get_u32(RECORD_ENTRIES + 4) as i64;
            let last = r.get_u32(RECORD_ENTRIES + 8) as i64;
            if first == 0 {
                ranges::reached(cx.st, Where::Name("s0".into()), Placed("campaign-entries-empty"), 4);
            }
            cx.ctx.set(Vector { first, last, pos: first });
            Val::Int(a + RECORD_ENTRIES as i64)
        }
        "hof-entries-pos" | "hof-entries-end" => {
            let v = *cx.ctx.get::<Vector>().expect("a place of hof-entries after it");
            let from = if k.base == "hof-entries-pos" { v.first } else { v.pos };
            let n = (v.last - from) / ENTRY_SIZE as i64;
            let k = match edge {
                Some(0) => 0,
                Some(_) => n,
                None => cx.rng.randrange_to(n + 1),
            };
            let at = from + k * ENTRY_SIZE as i64;
            cx.ctx.set(Vector { pos: at, ..v });
            Val::Int(at)
        }
        // The resize's only caller asks for ten (campaign_record_construct's CampaignEntries::least), and
        // the insert's call it for more entries than the vector has (the reset's, the read's and the
        // resize's), never none.
        "hof-count" => Val::Int(match cx.ctx.function.as_str() {
            "campaign_entries_resize" => 10,
            "campaign_entries_insert" => {
                let n = match edge {
                    Some(e) => COUNTS[e].max(1),
                    None => cx.rng.choice(&COUNTS[1..]),
                };
                if n != 10 {
                    ranges::reached(cx.st, Where::Name("s1".into()), Placed("campaign-entries-count"), 4);
                }
                n
            }
            _ => match edge {
                Some(e) => COUNTS[e],
                None => cx.rng.choice(&COUNTS),
            },
        }),
        "hof-src" => {
            let n = match edge {
                Some(e) => e as i64,
                None => cx.rng.randrange_to(4),
            };
            let first = entries(cx, n)?;
            cx.ctx.set(Range(first, n));
            Val::Int(first)
        }
        "hof-src-end" => {
            let Range(first, n) = *cx.ctx.get::<Range>().expect("hof-src before it");
            Val::Int(first + n * ENTRY_SIZE as i64)
        }
        "hof-dest-end" => {
            let Range(_, n) = *cx.ctx.get::<Range>().expect("hof-src before it");
            Val::Int(entries(cx, n)? + n * ENTRY_SIZE as i64)
        }
        "hof-dest" => {
            let Range(_, n) = *cx.ctx.get::<Range>().expect("hof-src before it");
            let first = entries(cx, n)?;
            cx.ctx.set(Range(first, n));
            Val::Int(first)
        }
        "hof-raw" => Val::Int(cx.lay.place(cx.rng, 13 * ENTRY_SIZE as i64, 0)?),
        "hof-record-bytes" => Val::Int(record_bytes(cx)?),
        _ => {
            let r = record(cx, edge)?;
            let a = cx.lay.place(cx.rng, RECORD_SIZE as i64, 0)?;
            cx.st.write_sparse(a, &r);
            Val::Int(a)
        }
    })
}

pub fn module() -> Module {
    Module {
        name: "hall_of_fame",
        kinds: vec![
            KindDecl::new("hof-record", RECORD_EDGES.len() as i64).files(),
            KindDecl::new("hof-record-global", RECORD_EDGES.len() as i64).files(),
            KindDecl::new("hof-file", FILE_EDGES.len() as i64).files(),
            KindDecl::new("hof-folder", FOLDERS.len() as i64),
            KindDecl::new("hof-labels", LABEL_EDGES.len() as i64).files(),
            KindDecl::new("hof-labels-file", 3).files(),
            KindDecl::new("hall-labels-file", 2).files(),
            KindDecl::new("hof-name", ENTRY_NAMES.len() as i64),
            KindDecl::new("hof-entry", 1),
            KindDecl::new("hof-entry-bytes", ENTRY_BYTES_EDGES as i64),
            KindDecl::new("hof-entries", RECORD_EDGES.len() as i64),
            KindDecl::new("hof-entries-pos", 2),
            KindDecl::new("hof-entries-end", 2),
            KindDecl::new("hof-count", COUNTS.len() as i64),
            KindDecl::new("hof-src", 4),
            KindDecl::new("hof-src-end", 1),
            KindDecl::new("hof-dest", 1),
            KindDecl::new("hof-dest-end", 1),
            KindDecl::new("hof-raw", 1),
            KindDecl::new("hof-record-bytes", 1),
            KindDecl::new("hof-civs", 1).guests(&[("getter", None)]),
            KindDecl::new("hof-difficulties", 1),
            KindDecl::new("hof-screen", 2).guests(&[("thiscall0", None), ("surface_width", None), ("surface_height", None)]),
            KindDecl::new("campaign-form", 1).guests(&[("thiscall0", None), ("thiscall1", None), ("thiscall3", None), ("surface_width", None), ("surface_height", None)]),
            KindDecl::new("hof-scores-out", 3).files(),
            KindDecl::new("hof-scores-in", 2).files(),
            KindDecl::new("hof-hall", 3).guests(&[("thiscall1", None)]),
            KindDecl::new("hof-form", 3).guests(&[("thiscall1", None)]),
            KindDecl::new("hof-form-surface", 3).guests(&[("thiscall1", None)]),
            KindDecl::new("hof-form-global", 3).guests(&[("thiscall1", None)]),
            KindDecl::new("hof-players", LEADERS.len() as i64),
            KindDecl::new("hof-civ", CIVS - 1),
            KindDecl::new("hof-difficulty", DIFFICULTIES as i64),
            KindDecl::new("hof-player", 3),
            KindDecl::new("hof-scenario-file", SCENARIO_FILES.len() as i64),
        ],
        // The labels, which name the world's files, before the record, whose entries take their
        // names.
        looping: Some(Loop::Order(&[
            "hof-labels", "hof-folder", "hof-file", "hof-labels-file", "hall-labels-file", "hof-scores-out", "hof-scores-in", "hof-record", "hof-record-global", "hof-entries", "hof-entries-pos", "hof-entries-end", "hof-count", "hof-src", "hof-src-end", "hof-dest", "hof-dest-end", "hof-raw", "hof-record-bytes", "hof-name", "hof-entry", "hof-entry-bytes", "hof-civs", "hof-difficulties",
            "hof-screen", "campaign-form", "hof-hall", "hof-form", "hof-form-surface", "hof-form-global", "hof-players", "hof-civ", "hof-difficulty", "hof-player", "hof-scenario-file",
        ])),
        value: Some(value),
        ..Module::default()
    }
}
