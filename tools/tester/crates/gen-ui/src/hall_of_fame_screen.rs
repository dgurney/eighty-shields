//! The Hall of Fame's screen (civ3/ui/hall_of_fame_screen.cpp), on the form at its global
//! (hall_of_fame, civ3/include/civ3/game/hall_of_fame.h's HallOfFame).
//!
//! - hall-form: the form as its set-up leaves it for its drawing, mouse, button and timer: its vtable
//!   (close, 8; run, 0x110; end, 0x114; refresh, 0x124), its surface (0x274), its 24 labels (short
//!   texts, some with the German letters the orders spell out), its button's vtable (its draw,
//!   0x124), its two lists of high scores (none to six each, the first by score as the read makes it,
//!   the shown one in any order, each node's vtable a deleting destructor), the boxes of the
//!   civilizations' names (as the set-up makes them for the scenario's civilizations but the
//!   barbarians, those past them as a scenario of more civilizations left them, or as the static
//!   form's zeros), the heads' boxes, the check box's and the corner's, what the mouse is over and
//!   the last it was, the column and its order, the civilizations checked and the check box's two
//!   bytes; and the world it reads: the scenario's civilizations (up to 32 RACE records, each a
//!   vtable whose name and noun getters answer with the record, whose first bytes are then the
//!   text, and its unique colour), its eight difficulties (conquests.biq's), and the colour schemes'
//!   palettes. For its set-up and show the form is as the constructor or an earlier show left it,
//!   and the set-up reads Labels.txt (hall-labels-file) and HighScores.cv3 (hof-scores-in).
//! - hall-x, hall-y: a point of the form: in a civilization's box, a head's, the check box, the
//!   corner's box, at its top left, or anywhere on it.
//! - hall-list: a list of high scores (none to eight) of its own; hall-score: a high score, as
//!   the read and the insert make one; hall-score-ref: a place of the sort's array, which holds a
//!   high score of the form's world (the global's labels name the kinds of end).
//! - hall-surface: the form's surface; hall-text: a text, or none; hall-buffer: room for a text with
//!   its German letters spelt out.

use civ3_gen::args::{Kind, Val};
use civ3_gen::state::Sparse;
use civ3_gen_checks::real_biq;
use civ3_gen_controls::engine_check_box::box_guests;
use civ3_gen_controls::engine_choice_draw::surface_bytes;
use civ3_gen_controls::ui_parts::begin;
use civ3_gen_core::registry::{KindDecl, Module};
use civ3_gen_engine::common::{self, *};
use civ3_gen_units::place_sparse;
use civ3_gen_world::cx::Cx;

// hall_of_fame.h's HallOfFame.
const FORM_SIZE: usize = 0x3BC4;
const SURFACE: usize = 0x274;
const LABELS: usize = 0x574;
const LABEL_SIZE: usize = 0x104;
const LABEL_COUNT: usize = 24;
const BUTTON: usize = 0x1E58;
const LISTS: [usize; 2] = [0x252C, 0x2538];
const CIV_BOXES: usize = 0x3904;
const HEADS: usize = 0x3B04;
const CHECK_BOX: usize = 0x3B54;
const CLOSE_BOX: usize = 0x3B74;
const CHECKED_AT: usize = 0x3B8C;
const HOVERED: usize = 0x3B90;
const LAST_HOVERED: usize = 0x3B94;
const REVERSED: usize = 0x3B98;
const COLUMN: usize = 0x3B9C;
const SHOWN_CIVS: usize = 0x3BA0;
const ALL_CHECKED: usize = 0x3BC0;
const CLEARED: usize = 0x3BC1;
// A HighScore and its list.
const NODE_SIZE: usize = 0x11C;
const NODE_NAME: usize = 0x4;
const NODE_RACE: usize = 0x104;
const NODE_SCORE: usize = 0x108;
const NODE_DIFFICULTY: usize = 0x10C;
const NODE_VICTORY: usize = 0x110;
const NODE_WON: usize = 0x114;
const NODE_NEXT: usize = 0x118;
const LIST_SIZE: i64 = 0xC;
// A RACE record (biq/civilization.h): its size and unique colour, and the scheme's palettes.
const CIV_SIZE: usize = 0x974;
const CIV_UNIQUE_COLOUR: usize = 0x934;
const PALETTES: i64 = 32;
// A DIFF record's size, and the game's eight.
const DIFFICULTY_SIZE: usize = 0x7C;
const DIFFICULTIES: usize = 8;
// The set-up's boxes (hall_set_up): the civilizations' names four to a column, the heads' x and y,
// the check box and the corner's.
const HEAD_X: [i64; 5] = [0x101, 0x13E, 0x216, 0x272, 0x2CE];
const HEAD_Y: i64 = 0xE1;
const CHECK: [i64; 4] = [0x26E, 0x62, 0x27E, 0x72];
const CLOSE: [i64; 4] = [0x2DA, 0x16, 0x34C, 0x66];
fn civ_box(k: i64, width: i64) -> [i64; 4] {
    let left = k / 4 * 0x5F + 0xDA;
    let top = k % 4 * 0x10 + 0x7E;
    [left, top, left + width, top + 0x10]
}

// The labels' texts: HALL_OF_FAME_WIN's of the game's Labels.txt are short; the kinds of end
// (7 up) sometimes with the German letters, and alike, so the orders by text tie.
const LABEL_TEXTS: [&[u8]; 8] = [b"HALL OF FAME", b"Rank", b".", b"", b"Score", b"(Won)", b"(Lost)", b"All Leaders On"];
const VICTORY_TEXTS: [&[u8]; 6] = [b"Domination", b"Milit\xe4r", b"Cultural", b"Cultural", b"Gro\xdfe", b"Milita\x65r"];
// The leaders' names a score has: as the game's (a leader's), the same twice, with the German
// letters, and empty.
const NAMES: [&[u8]; 8] = [b"Attila", b"Julius Caesar", b"Attila", b"M\xfcller", b"Mueller", b"Gro\xdf", b"", b"\xc4ra"];
const SCORES: [i64; 8] = [0, 1, 230, 230, 2373, 9999, -5, 100000];

/// The form's world: the civilizations' count and the boxes of the points the mouse kinds pick.
struct World {
    civs: i64,
    boxes: Vec<[i64; 4]>,
}

/// The scenario's civilizations, `n` RACE records: each its vtable (get_name, 0xc, and get_noun,
/// 0x18, the getter, which answers with the record) and its unique colour, a scheme's; and the
/// schemes' palettes, as diplomacy_draw's colours make them. A record's texts are then its first
/// bytes, its vtable's address: the records take one of up to three vtables, so that the orders by
/// civilization meet both names that differ and names that tie.
fn civilizations(cx: &mut Cx, n: i64) -> R<()> {
    let tables = cx.rng.randrange(1, 4);
    let mut vtables = Vec::with_capacity(tables as usize);
    for _ in 0..tables {
        vtables.push(table(cx, &[(0xC, "getter"), (0x18, "getter")])?);
    }
    let mut data = Sparse::new(CIV_SIZE * n as usize);
    for k in 0..n as usize {
        let vtable = cx.rng.choice(&vtables);
        data.put(CIV_SIZE * k, &d(vtable));
        data.put(CIV_SIZE * k + CIV_UNIQUE_COLOUR, &d(cx.rng.randrange_to(PALETTES)));
    }
    let at = place_sparse(cx, &data)?;
    cx.st.write32(cx.places["scenario_civilizations"], at);
    cx.st.write32(cx.places["scenario_civilization_count"], n);
    let slots = table(cx, &[(0x20, "palette_entry")])?;
    let mut palettes = Vec::with_capacity(PALETTES as usize);
    for _ in 0..PALETTES {
        let rgb: Vec<u8> = (0..3).map(|_| cx.rng.choice(&[0, 1, 0x7F, 0x80, 0xFF])).collect();
        let entry = place(cx, 3)?;
        cx.st.write(entry, &rgb);
        let jgl_palette = place(cx, 8)?;
        cx.st.write(jgl_palette, &words(&[slots, entry]));
        let palette = place(cx, 8)?;
        cx.st.write(palette, &words(&[0, jgl_palette]));
        palettes.push(palette);
    }
    cx.st.write(cx.places["player_palettes"], &words(&palettes));
    Ok(())
}

/// The scenario's difficulties: conquests.biq's eight DIFF records, as its reader leaves them.
fn difficulties(cx: &mut Cx) -> R<()> {
    let real = real_biq::first_file_records("DIFF");
    assert!(real.len() >= DIFFICULTIES, "conquests.biq has fewer DIFF records than a game's eight");
    let records: Vec<u8> = real[..DIFFICULTIES].iter().flat_map(|body| real_biq::memory("DIFF", body)).collect();
    assert_eq!(records.len(), DIFFICULTIES * DIFFICULTY_SIZE);
    let at = place(cx, records.len() as i64)?;
    cx.st.write(at, &records);
    cx.st.write32(cx.places["scenario_difficulties"], at);
    Ok(())
}

/// A high score's bytes, as the read makes one: its vtable, the leader's name, a civilization of
/// the scenario's (now and then of another scenario's, past them, as the file is the install's),
/// the score, a difficulty, the kind of end (the game's nine) and whether the player won.
/// `beyond`: whether its civilization may be past the scenario's, which no order by civilization
/// meets (it would read past the records: the game's sort crashes there).
fn score_bytes(cx: &mut Cx, vtable: i64, civs: i64, beyond: bool, next: i64) -> Vec<u8> {
    let mut b = vec![0u8; NODE_SIZE];
    b[0..4].copy_from_slice(&d(vtable));
    let name = cx.rng.choice(&NAMES);
    b[NODE_NAME..NODE_NAME + name.len()].copy_from_slice(name);
    let race = if !beyond || cx.rng.random() < 0.85 { cx.rng.randrange_to(civs.max(1)) } else { cx.rng.randrange(civs.max(1), 33) };
    let score = cx.rng.choice(&SCORES);
    let difficulty = cx.rng.randrange_to(DIFFICULTIES as i64);
    let victory = cx.rng.randrange_to(9);
    let won = cx.rng.choice(&[0, 1, 1]);
    for (at, v) in [(NODE_RACE, race), (NODE_SCORE, score), (NODE_DIFFICULTY, difficulty), (NODE_VICTORY, victory), (NODE_WON, won), (NODE_NEXT, next)] {
        b[at..at + 4].copy_from_slice(&d(v));
    }
    b
}

/// `n` high scores in a chain, sorted by score the most first where `sorted` (the read's insert keeps
/// them so): their addresses.
fn chain(cx: &mut Cx, n: usize, civs: i64, beyond: bool, sorted: bool) -> R<Vec<i64>> {
    let vtable = table(cx, &[(0, "thiscall1")])?;
    let mut nodes = Vec::with_capacity(n);
    for _ in 0..n {
        nodes.push(place(cx, NODE_SIZE as i64)?);
    }
    let mut bytes: Vec<Vec<u8>> = (0..n).map(|_| score_bytes(cx, vtable, civs, beyond, 0)).collect();
    if sorted {
        bytes.sort_by_key(|b| std::cmp::Reverse(i32::from_le_bytes(b[NODE_SCORE..NODE_SCORE + 4].try_into().unwrap())));
    }
    for (k, b) in bytes.iter_mut().enumerate() {
        let next = nodes.get(k + 1).copied().unwrap_or(0);
        b[NODE_NEXT..NODE_NEXT + 4].copy_from_slice(&d(next));
        cx.st.write(nodes[k], b);
    }
    Ok(nodes)
}

/// A list's three dwords: its vtable, its first node and its cursor, which the last walk left at none
/// or a node.
fn list_words(cx: &mut Cx, nodes: &[i64]) -> Vec<u8> {
    let first = nodes.first().copied().unwrap_or(0);
    let cursor = if nodes.is_empty() || cx.rng.random() < 0.6 { 0 } else { cx.rng.choice(nodes) };
    words(&[cx.places["high_score_list_vtable"], first, cursor])
}

fn form(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let a = cx.places["hall_of_fame"];
    if cx.ctx.get::<World>().is_some() {
        return Ok(a);
    }
    let function = cx.ctx.function.clone();
    let set_up = matches!(function.as_str(), "hall_of_fame_set_up" | "hall_of_fame_show");
    // The scenario's civilizations, the barbarians' among them: from one (no boxes) to 32.
    let civs = match edge {
        Some(0) => 1,
        Some(1) => 32,
        Some(2) => 2,
        _ => cx.rng.choice(&[4, 8, 8, 16, 32, 32]),
    };
    civilizations(cx, civs)?;
    difficulties(cx)?;
    let mut data = Sparse::new(FORM_SIZE);
    data.put(0, &d(table(cx, &[(0x8, "thiscall0"), (0x110, "window_run"), (0x114, "thiscall0"), (0x124, "thiscall0")])?));
    data.put(SURFACE, &surface_bytes(cx, None)?);
    data.put(BUTTON, &d(table(cx, &[(0x124, "thiscall0")])?));
    for k in 0..LABEL_COUNT {
        let text: &[u8] = if (7..16).contains(&k) { cx.rng.choice(&VICTORY_TEXTS) } else { cx.rng.choice(&LABEL_TEXTS) };
        let mut bytes = text.to_vec();
        bytes.push(0);
        data.put(LABELS + LABEL_SIZE * k, &bytes);
    }
    // The column, which the shown list is sorted by: by civilization, the scores are of the
    // scenario's civilizations.
    let column = cx.rng.randrange_to(5);
    data.put(COLUMN, &d(column));
    // The lists: the set-up's read empties them first, so its own are a previous show's.
    for (k, at) in LISTS.into_iter().enumerate() {
        let n = cx.rng.randrange_to(if set_up { 3 } else { 7 }) as usize;
        let nodes = chain(cx, n, civs, column != 2, k == 0)?;
        let list = list_words(cx, &nodes);
        data.put(at, &list);
    }
    // The boxes as the set-up makes them: the names' widths are the text width's stub's.
    let mut boxes = Vec::new();
    for k in 0..32i64 {
        let r = if k < civs - 1 {
            civ_box(k, cx.rng.randrange(0x14, 0x5A))
        } else if cx.rng.random() < 0.7 {
            [0; 4]
        } else {
            civ_box(k, cx.rng.randrange(0x14, 0x5A))
        };
        data.put(CIV_BOXES + 16 * k as usize, &words(&r));
        boxes.push(r);
    }
    for (k, x) in HEAD_X.into_iter().enumerate() {
        let r = [x, HEAD_Y, x + cx.rng.randrange(0x14, 0x50), HEAD_Y + cx.rng.choice(&[0xC, 0xE, 0x12])];
        data.put(HEADS + 16 * k, &words(&r));
        boxes.push(r);
    }
    data.put(CHECK_BOX, &words(&CHECK));
    data.put(CLOSE_BOX, &words(&CLOSE));
    boxes.push(CHECK);
    boxes.push(CLOSE);
    data.put(CHECKED_AT, &d(cx.rng.getrandbits(32)));
    for at in [HOVERED, LAST_HOVERED] {
        let v = match cx.rng.randrange_to(3) {
            0 => -1,
            1 => -2 - cx.rng.randrange_to(5),
            _ => cx.rng.randrange_to((civs - 1).max(1)),
        };
        data.put(at, &d(v));
    }
    data.put(REVERSED, &d(cx.rng.randrange_to(2)));
    let checked: Vec<u8> = match cx.rng.randrange_to(4) {
        0 => vec![0; 32],
        1 => vec![1; 32],
        _ => (0..32).map(|_| cx.rng.choice(&[0u8, 1])).collect(),
    };
    data.put(SHOWN_CIVS, &checked);
    data.put(ALL_CHECKED, &[cx.rng.randrange_to(2) as u8]);
    data.put(CLEARED, &[cx.rng.randrange_to(2) as u8]);
    cx.st.write_sparse(a, &data);
    if set_up {
        // The close button's sprite's size, its art's, which the set-up makes its button of.
        let sprites = cx.places["close_button_sprites"];
        cx.st.write32(sprites + 0x18, cx.rng.randrange(0x10, 0x30));
        cx.st.write32(sprites + 0x1C, cx.rng.randrange(0x10, 0x30));
        // The resolution's, which places the form in the middle.
        cx.st.write32(cx.places["screen_width"], cx.rng.choice(&[1024, 1280, 1600, 8192]));
        cx.st.write32(cx.places["screen_height"], cx.rng.choice(&[768, 1024, 1200, 8192]));
    }
    cx.ctx.set(World { civs, boxes });
    Ok(a)
}

/// A point of the form: in one of its boxes (a civilization's, a head's, the check box or the
/// corner's), at its top left, which the boxes the set-up never made have, or anywhere on it.
fn point(cx: &mut Cx, edge: Option<usize>) -> (i64, i64) {
    let w = cx.ctx.get::<World>().expect("hall-form before the point");
    let boxes = w.boxes.clone();
    let civs = w.civs;
    let pick = |cx: &mut Cx, r: [i64; 4]| (cx.rng.randrange(r[0], r[2] + 1), cx.rng.randrange(r[1], r[3] + 1));
    match edge.unwrap_or_else(|| cx.rng.choice(&[0, 0, 1, 1, 2, 3, 4, 5])) {
        0 => {
            let k = cx.rng.randrange_to((civs - 1).max(1)) as usize;
            pick(cx, boxes[k])
        }
        1 => {
            let k = 32 + cx.rng.randrange_to(5) as usize;
            pick(cx, boxes[k])
        }
        2 => pick(cx, boxes[37]),
        3 => pick(cx, boxes[38]),
        4 => (0, 0),
        _ => (cx.rng.randrange_to(0x400), cx.rng.randrange_to(0x300)),
    }
}

/// A point's coordinates, the x made first and the y taken from it.
struct Point(i64);

fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    match base {
        "hall-form" => int(form(cx, edge)?),
        "hall-surface" => int(form(cx, edge)? + SURFACE as i64),
        "hall-x" => {
            form(cx, None)?;
            let (x, y) = point(cx, edge);
            cx.ctx.set(Point(y));
            int(x)
        }
        "hall-y" => {
            let y = cx.ctx.get::<Point>().expect("hall-x before hall-y").0;
            int(y)
        }
        "hall-list" => {
            let civs = cx.rng.choice(&[2, 8, 32]);
            civilizations(cx, civs)?;
            let n = edge.unwrap_or_else(|| cx.rng.randrange_to(9) as usize);
            // The insert's list is by score, as it keeps it; the sort's and the destructor's any.
            let sorted = cx.ctx.function == "high_scores_insert";
            let nodes = chain(cx, n, civs, false, sorted)?;
            let list = list_words(cx, &nodes);
            let at = place(cx, LIST_SIZE)?;
            cx.st.write(at, &list);
            if cx.ctx.function == "high_scores_sort" {
                difficulties(cx)?;
                labels_of_global(cx)?;
            }
            int(at)
        }
        "hall-score" => {
            let civs = 32;
            let vtable = table(cx, &[(0, "thiscall1")])?;
            let b = score_bytes(cx, vtable, civs, true, 0);
            let at = place(cx, NODE_SIZE as i64)?;
            cx.st.write(at, &b);
            int(at)
        }
        "hall-score-ref" => {
            if cx.ctx.get::<World>().is_none() {
                let civs = cx.rng.choice(&[2, 8, 32]);
                civilizations(cx, civs)?;
                labels_of_global(cx)?;
                cx.ctx.set(World { civs, boxes: Vec::new() });
            }
            let civs = cx.ctx.get::<World>().unwrap().civs;
            let vtable = table(cx, &[(0, "thiscall1")])?;
            let b = score_bytes(cx, vtable, civs, false, 0);
            let node = place(cx, NODE_SIZE as i64)?;
            cx.st.write(node, &b);
            let at = place(cx, 4)?;
            cx.st.write(at, &d(node));
            int(at)
        }
        // A text, never none: surface_draw_string's two callers pass the buffer they copied the head into
        // (0x0054102e, 0x005410bb).
        "hall-text" => {
            let text: &[u8] = match edge {
                Some(e) => [&b"Domination"[..], b"", b"M\xfcller \xdf\xe4\xf6\xfc", b"\xdf\xdf\xdf"][e],
                None => cx.rng.choice(&[&b"Score"[..], b"Gro\xdfe", b"\xc4ra", b"Rank", b"Victory Type"]),
            };
            int(string(cx, text)?)
        }
        "hall-buffer" => int(place(cx, 0x100)?),
        _ => unreachable!(),
    }
}

/// The global form's labels, which the orders by the kind of end read there.
fn labels_of_global(cx: &mut Cx) -> R<()> {
    let a = cx.places["hall_of_fame"];
    for k in 0..LABEL_COUNT {
        let text: &[u8] = if (7..16).contains(&k) { cx.rng.choice(&VICTORY_TEXTS) } else { cx.rng.choice(&LABEL_TEXTS) };
        let mut bytes = text.to_vec();
        bytes.push(0);
        cx.st.write(a + (LABELS + LABEL_SIZE * k) as i64, &bytes);
    }
    Ok(())
}

fn kinds() -> Vec<KindDecl> {
    let names = common::distinct(&[&box_guests()[..], &["thiscall0", "thiscall1", "window_run", "getter", "palette_entry", "jgl_is_rgb565"]].concat());
    vec![
        kind("hall-form", 3, &names).wide(),
        kind("hall-surface", 1, &names).wide(),
        kind("hall-x", 6, &names).wide(),
        KindDecl::new("hall-y", 1),
        kind("hall-list", 3, &names).wide(),
        kind("hall-score", 1, &names),
        kind("hall-score-ref", 1, &names).wide(),
        KindDecl::new("hall-text", 4),
        KindDecl::new("hall-buffer", 1),
    ]
}

pub fn module() -> Module {
    common::module("hall_of_fame_screen", kinds(), |cx, k: &Kind, edge| {
        begin(cx, k);
        value(cx, k.base, edge)
    })
}
