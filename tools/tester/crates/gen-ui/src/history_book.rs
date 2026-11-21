//! The Great History Book (civ3/ui/history_book.cpp), on the book at its global (history_book,
//! civ3/include/civ3/ui/history_book.h's HistoryBook).
//!
//! - history-book-state: the book as the function finds it. For its load: the historians', titles'
//!   and ranks' texts of an earlier load (blocks of the heap) or none, and the texts' and picture's
//!   files as last read, the ones the scenario gives now or others; and Great Books.txt in the stdio
//!   world, which the resolver gives a short path for, with its three sections (now and then one
//!   missing, or short of lines). For its show and pages: whether a game started it, the historians
//!   and titles (their texts and whether each was used, all of them now and then), the ranks' texts,
//!   its picture, and the popup's lines as the script's text leaves them (ten, the two of the title
//!   and the eight ranks', or a script of other lines); and the players in the game, the barbarians
//!   always: the show's and the happiest page's are a cities' world's (city_turn's make_world, whose
//!   cities hold citizens), the other pages' up to all 32, with treasuries, power, techs and cities as
//!   a game's.
//! - history-book-lines: the show's eight texts of a page: for their free, blocks of the heap or none;
//!   for a page, none, as the show clears them.
//! - history-book-rank: a place of a page's ranking: a player (1 to 31) and its measure.

use civ3_gen::args::{Kind, Val};
use civ3_gen::state::Sparse;
use civ3_gen_cities::city_turn;
use civ3_gen_controls::ui_parts::begin;
use civ3_gen_core::registry::{KindDecl, Module};
use civ3_gen_engine::common::{self, *};
use civ3_gen_files::scenario_list;
use civ3_gen_stubs::marks::interface_art::{RESOLVE_MAGIC, RESOLVE_MARK, RESOLVE_NAME, RESOLVE_PATH};
use civ3_gen_units::unit_queries;
use civ3_gen_world::cx::Cx;

use crate::interface_art::text_file;

// history_book.h's HistoryBook.
const BOOK_SIZE: usize = 0x2990;
const TEXTS: usize = 0x1418;
const STARTED: usize = 0x26B4;
const HISTORIANS: usize = 0x26B8;
const TITLES: usize = 0x2710;
const RANKS: usize = 0x2738;
const YEAR: usize = 0x2758;
const PICTURE: usize = 0x275C;
const PICTURE_WIDTH: usize = PICTURE + 0x18;
const PICTURE_PATH: usize = 0x2788;
const TEXT_PATH: usize = 0x288C;
// A player's fields (player.h) that the pages read.
const PLAYER_SIZE: i64 = 0x20E4;
const PLAYER_POWER: i64 = 0x24;
const PLAYER_GOLD: i64 = 0x44;
const PLAYER_CITIES: i64 = 0x194;
const PLAYER_TECHS: i64 = 0x1A0;
const GAME_PLAYER_BITS: i64 = 0x68;

// Great Books.txt's texts, as the game's install has them (its lines), and the file the resolver gives
// for its name.
const HISTORIANS_TEXT: [&[u8]; 11] = [b"Herodotus", b"Thucydides", b"Pliny", b"St. Augustine", b"Gibbon", b"Toynbee", b"Lord McCauley", b"Livy", b"Tacitus", b"The Venerable Bede", b"Machiavelli"];
const TITLES_TEXT: [&[u8]; 5] = [b"Wealthiest", b"Most Powerful", b"Most Advanced", b"Happiest", b"Largest"];
const RANKS_TEXT: [&[u8]; 8] = [b"Glorious", b"Great", b"Fine", b"Mediocre", b"Puny", b"Pathetic", b"Hopeless", b"Forgotten"];
const BOOK_PATH: &[u8] = b"t\\gb.txt";

/// The functions of the book's pages and its show, which read the players.
const READERS: &[&str] = &["history_book_show", "history_book_rank_wealth", "history_book_rank_power", "history_book_rank_techs", "history_book_rank_happiness", "history_book_rank_cities"];

/// A text placed with its terminator, or a block of the heap of what it held (an earlier load's).
fn text_or_block(cx: &mut Cx, text: &[u8], old: bool) -> R<i64> {
    if old {
        let n = cx.rng.randrange(1, 0x20);
        let bytes = cx.rng.randbytes(n as usize);
        let at = place(cx, n)?;
        cx.st.write(at, &bytes);
        Ok(at)
    } else {
        string(cx, text)
    }
}

/// Great Books.txt: the comment's section, then the three of the book in the install's order (now
/// and then another, or one missing, or with fewer lines than the book takes).
fn book_file(cx: &mut Cx) -> Vec<u8> {
    let mut sections: Vec<(&[u8], Vec<&[u8]>)> = vec![
        (b"#HISTORIAN", HISTORIANS_TEXT.to_vec()),
        (b"#BOOK_TITLE", TITLES_TEXT.to_vec()),
        (b"#HISTORY_RANK", RANKS_TEXT.to_vec()),
    ];
    match cx.rng.randrange_to(8) {
        0 => {
            let k = cx.rng.randrange_to(3) as usize;
            sections.remove(k);
        }
        1 => sections.reverse(),
        2 => {
            let k = cx.rng.randrange_to(3) as usize;
            let keep = cx.rng.randrange_to(sections[k].1.len() as i64) as usize;
            sections[k].1.truncate(keep);
        }
        _ => {}
    }
    let mut text = b"#COMMENT\r\nThis Popup should appear once every thousand years.\r\n\r\n".to_vec();
    for (key, lines) in sections {
        text.extend_from_slice(key);
        text.extend_from_slice(b"\r\n");
        for line in lines {
            text.extend_from_slice(line);
            text.extend_from_slice(b"\r\n");
        }
        text.extend_from_slice(b"\r\n");
    }
    text
}

/// The players in the game and the measures the pages rank them by. A cities' world's four for the
/// show and the happiest page; else up to all 32, each id its index (player_ids), the barbarians
/// always in.
fn players(cx: &mut Cx) -> R<()> {
    let players = cx.places["players"];
    let game = cx.places["game"];
    let cities = matches!(cx.ctx.function.as_str(), "history_book_show" | "history_book_rank_happiness");
    if cities {
        city_turn::make_world(cx, None, false)?;
    } else {
        unit_queries::player_ids(cx);
        let bits = match cx.rng.randrange_to(4) {
            0 => 0xFFFF_FFFF,
            1 => cx.rng.getrandbits(4),
            _ => cx.rng.getrandbits(32),
        } | 1;
        cx.st.write32(game + GAME_PLAYER_BITS, bits);
    }
    for k in 0..32 {
        let p = players + PLAYER_SIZE * k;
        let gold = cx.rng.choice(&[0, 0, 10, 250, 1000, 5000]);
        let split = cx.rng.randrange_to(gold + 1);
        cx.st.write32(p + PLAYER_GOLD, split);
        cx.st.write32(p + PLAYER_GOLD + 4, gold - split);
        // The power's rank (0 to 31) and the techs known, as a game's.
        cx.st.write32(p + PLAYER_POWER, cx.rng.choice(&[0, 1, 5, 17, 31]));
        cx.st.write32(p + PLAYER_TECHS, cx.rng.randrange_to(84));
        if cx.st.read_word32(p + PLAYER_CITIES).is_none() {
            cx.st.write32(p + PLAYER_CITIES, cx.rng.choice(&[0, 1, 1, 3, 8, 20]));
        }
    }
    Ok(())
}

/// The popup's lines as the script's text leaves them: the GREAT_HISTORY_BOOK's ten, or another
/// script's lines (none to twelve), the cursor at one of them.
fn popup_lines(cx: &mut Cx, data: &mut Sparse) -> R<()> {
    let n = if cx.rng.random() < 0.7 { 10 } else { cx.rng.choice(&[0, 1, 2, 5, 9, 11, 12]) };
    let mut b = scenario_list::constructed(cx.rng, cx.places);
    let mut entries: Vec<(i64, &[u8], i64)> = Vec::with_capacity(n);
    for k in 0..n {
        entries.push((k as i64, cx.rng.choice(&[&b"^1) The $HISTORY_RANK2"[..], b"^{$HISTORIAN0 has completed}", b""]), 0));
    }
    scenario_list::nodes(cx.rng, cx.lay, cx.st, cx.places, &entries, &mut b, None)?;
    if n == 0 {
        b[scenario_list::L_CURSOR..scenario_list::L_CURSOR + 4].copy_from_slice(&d(0));
    }
    data.put(TEXTS, &b);
    Ok(())
}

fn book(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let a = cx.places["history_book"];
    if cx.ctx.get::<Made>().is_some() {
        return Ok(a);
    }
    cx.ctx.set(Made);
    let function = cx.ctx.function.clone();
    let mut data = Sparse::new(BOOK_SIZE);
    if function == "history_book_load_art" {
        // The texts of an earlier load (a game before this one's), or none.
        let old = edge != Some(0) && cx.rng.random() < 0.5;
        for k in 0..11 {
            let t = if old && cx.rng.random() < 0.9 { text_or_block(cx, b"", true)? } else { 0 };
            data.put(HISTORIANS + 8 * k, &d(t));
        }
        for k in 0..5 {
            let t = if old && cx.rng.random() < 0.9 { text_or_block(cx, b"", true)? } else { 0 };
            data.put(TITLES + 8 * k, &d(t));
        }
        for k in 0..8 {
            let t = if old && cx.rng.random() < 0.9 { text_or_block(cx, b"", true)? } else { 0 };
            data.put(RANKS + 4 * k, &d(t));
        }
        // The files as last read: the same as the scenario gives now (an earlier game's of the same
        // scenario), in another case, or none (the first game's).
        let text: &[u8] = match edge.unwrap_or_else(|| cx.rng.randrange_to(4) as usize) {
            0 | 3 => b"",
            1 => BOOK_PATH,
            _ => b"T\\GB.TXT",
        };
        let mut t = text.to_vec();
        t.push(0);
        data.put(TEXT_PATH, &t);
        let picture: &[u8] = cx.rng.choice(&[&b""[..], b"art\\interface\\menuPedia.pcx", b"ART\\INTERFACE\\MENUPEDIA.PCX", b"x.pcx"]);
        let mut p = picture.to_vec();
        p.push(0);
        data.put(PICTURE_PATH, &p);
        let file = book_file(cx);
        let path = string(cx, BOOK_PATH)?;
        cx.st.write(RESOLVE_MARK, &d(RESOLVE_MAGIC));
        cx.st.write(RESOLVE_NAME, &d(cx.places["str_great_books_path"]));
        cx.st.write(RESOLVE_PATH, &d(path));
        cx.st.write_sparse(a, &data);
        text_file(cx, BOOK_PATH, &file)?;
        return Ok(a);
    }
    // A book loaded: its texts, as Great Books.txt gives them, a text each.
    let all_used = cx.rng.random() < 0.15;
    for (k, t) in HISTORIANS_TEXT.iter().enumerate() {
        let at = string(cx, t)?;
        let used = all_used || cx.rng.random() < 0.3;
        data.put(HISTORIANS + 8 * k, &d(at));
        data.put(HISTORIANS + 8 * k + 4, &[used as u8]);
    }
    for (k, t) in TITLES_TEXT.iter().enumerate() {
        let at = string(cx, t)?;
        let used = all_used || cx.rng.random() < 0.3;
        data.put(TITLES + 8 * k, &d(at));
        data.put(TITLES + 8 * k + 4, &[used as u8]);
    }
    for (k, t) in RANKS_TEXT.iter().enumerate() {
        let at = string(cx, t)?;
        data.put(RANKS + 4 * k, &d(at));
    }
    if function == "history_book_show" {
        let started = edge != Some(0) && cx.rng.random() < 0.9;
        data.put(STARTED, &[started as u8 | cx.rng.choice(&[0u8, 2])]);
        data.put(YEAR, &d(cx.rng.choice(&[-4000, -2950, 1, 1500, 2000])));
        data.put(PICTURE_WIDTH, &d(cx.rng.choice(&[0, 0x32])));
        popup_lines(cx, &mut data)?;
    }
    if READERS.contains(&function.as_str()) {
        players(cx)?;
    }
    cx.st.write_sparse(a, &data);
    Ok(a)
}

/// Whether this state made the book.
struct Made;

fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    match base {
        "history-book-state" => int(book(cx, edge)?),
        "history-book-lines" => {
            let at = place(cx, 0x20)?;
            let lines: Vec<i64> = if cx.ctx.function == "history_book_free_lines" {
                let mut v = Vec::with_capacity(8);
                for _ in 0..8 {
                    v.push(if edge == Some(0) || cx.rng.random() < 0.4 { 0 } else { text_or_block(cx, b"", true)? });
                }
                v
            } else {
                vec![0; 8]
            };
            cx.st.write(at, &words(&lines));
            int(at)
        }
        "history-book-rank" => {
            let at = place(cx, 8)?;
            let player = cx.rng.randrange(1, 32);
            let value = match edge {
                Some(e) => [0, 1][e],
                None => cx.rng.choice(&[0, 1, 1, 2, 5, 31, 250, 5000, -3]),
            };
            cx.st.write(at, &words(&[player, value]));
            int(at)
        }
        _ => unreachable!(),
    }
}

fn kinds() -> Vec<KindDecl> {
    let phase: Vec<&'static str> = city_turn::PHASE_GUESTS.iter().map(|g| g.0).collect();
    let names = common::distinct(&[&["thiscall1", "thiscall0"][..], &phase[..]].concat());
    vec![kind("history-book-state", 2, &names).wide(), KindDecl::new("history-book-lines", 2), KindDecl::new("history-book-rank", 2)]
}

pub fn module() -> Module {
    common::module("history_book", kinds(), |cx, k: &Kind, edge| {
        begin(cx, k);
        value(cx, k.base, edge)
    })
}
