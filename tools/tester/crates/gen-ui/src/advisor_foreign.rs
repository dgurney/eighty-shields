//! The foreign advisor's screen (civ3/ui/advisor_foreign.cpp).
//!
//! - foreign-form: the screen as its show and its clicks leave it, over a spy's world (city_turn's
//!   espionage-screen), whose person on the screen is first in the list of the compared: their
//!   leaders' places, flags and boxes, the tab, what is hovered, its check boxes (each a virtual base
//!   whose vbtable's second place gives its window), and the two players' deals of the place chosen.
//! - foreign-form-base: the same at its second base (0x274).
//! - foreign-form-dataio: the same at its DataIO base (0x5b8), whose vtable's slot 0 is called.
//! - foreign-x, foreign-y: where the pointer is: on a tab, a leader, the check-all words or elsewhere.

use civ3_gen::args::{Kind, Val};
use civ3_gen::state::Sparse;
use civ3_gen_checks::invariants;
use civ3_gen_controls::engine_check_box::{rows_without_arena, NAMES};
use civ3_gen_controls::ui_parts::{begin, font_with};
use civ3_gen_core::registry::{KindDecl, Module};
use civ3_gen_engine::common::{self, *};
use civ3_gen_units::{place as place_bytes, place_sparse, read32};
use civ3_gen_world::cx::Cx;

use crate::advisor_espionage::pedia_and_needs;

const FORM_SIZE: usize = 0x9590;
const SURFACE: usize = 0x274;
const DATAIO: usize = 0x5B8;
const SURFACE_SIZE: usize = 0x2B8;
const PARENT: usize = 0x130;
const MODE: usize = 0x5D4;
const COMPARED: usize = 0x5D8;
const FLAGS: usize = 0x5F8;
const SHOWN: usize = 0x600;
const HIGHLIGHTS: [usize; 2] = [0x35F4, 0x35F8];
const LEADER_XS: usize = 0x3614;
const LEADER_YS: usize = 0x3634;
const LINE_COUNTS: usize = 0x3654;
const SAID: usize = 0x3754;
const HOVER_LEADER: usize = 0x37D8;
const SHOWN_LEADER: usize = 0x37DC;
const HOVER_TAB: usize = 0x37E0;
const SHOWN_TAB: usize = 0x37E4;
const CURSOR_SET: usize = 0x37E8;
const DEALS_SCROLL: usize = 0x37EC;
const IN_DIPLOMACY: usize = 0x37F0;
const SPOKEN: usize = 0x37F1;
const BYTES: [usize; 5] = [0x37F9, 0x37FA, 0x37FB, 0x37FC, 0x37FD];
const TAB_BOXES: usize = 0x3800;
const LEADER_BOXES: usize = 0x3830;
const BOX_ALL: usize = 0x38C0;
const BOX_NONE: usize = 0x38D0;
const CLOSE_BUTTON: usize = 0x3FC4;
const SCROLL_BAR: usize = 0x81CC;
const DEALS_OF: usize = 0x958C;
const CHECK_BOXES: [(usize, usize); 2] = [(0x4698, 6), (0x6E10, 3)];
const CHECK_BOX_SIZE: usize = 0x694;
const CHECK_BOX_FORM: usize = 0x20;
const CHECK_BOX_BASE: usize = 0x598;
const CHECK_BOX_ROWS: usize = 0xC0;
const CHECK_BOX_MARKS: usize = 0xF0;
const CIV_SIZE: i64 = 0x974;
const CIV_LEADER_TITLE: i64 = 0x3C;
const TEXTS: [usize; 19] = [
    0x1770, 0x1464, 0x1568, 0x166C, 0x1874, 0x1978, 0x1A7C, 0xE4C, 0x1B80, 0x1C84, 0x1D88, 0x1E8C, 0x1F90, 0x125C, 0x27B0, 0x28B4, 0x29B8, 0x2FD0, 0x30D4,
];
const TEXT_MPP: usize = 0x31D8;
const LEADER_X: [i64; 8] = [0x16B, 0xB9, 0x210, 0x6B, 0x263, 0xB9, 0x210, 0x16B];
const LEADER_Y: [i64; 8] = [0x63, 0xAD, 0xAD, 0x15E, 0x15E, 0x20E, 0x20E, 0x255];
const TABS: [(i64, i64); 3] = [(0x2DF, 0x327), (0x32B, 0x373), (0x377, 0x3BF)];
const PLAYER_ERA: i64 = 0xF4;
const PLAYER_AT_WAR: i64 = 0xD30;
const PLAYER_CONTACT: i64 = 0xEB0;
const PLAYER_TREATIES: i64 = 0xF30;
const PLAYER_ALLIANCES: i64 = 0xFB0;
const PLAYER_EMBARGOES: i64 = 0x1030;
const PLAYER_COLOR: i64 = 0x10F8;
const PLAYER_DEALS: i64 = 0x1624;
const GAME_TURN: i64 = 0x54;
const GAME_PLAYER_BITS: i64 = 0x68;
const PALETTES: usize = 32;

/// A list of `groups` deals' sides: each a header (its items' count at 8, its last turn at 0xc, the next at
/// 0x10) and that many items (three words from 4, the next at 0x10). Its first node.
fn deal_chain(cx: &mut Cx, groups: &[(i64, i64)]) -> R<i64> {
    let mut next = 0;
    for (count, until) in groups.iter().rev() {
        for _ in 0..*count {
            let mut node = Sparse::new(0x14);
            node.put(4, &words(&[cx.rng.randrange_to(4), 0, 0]));
            node.put(0x10, &d(next));
            next = place_sparse(cx, &node)?;
        }
        let mut head = Sparse::new(0x14);
        head.put(8, &words(&[*count, *until, next]));
        next = place_sparse(cx, &head)?;
    }
    Ok(next)
}

/// Where the pointer is, for foreign-y.
struct Pointer(i64);

fn form(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let me = cx.ctx.screen_player.expect("a foreign-form needs an espionage-screen before it");
    let players = cx.places["players"];
    let game = cx.places["game"];
    let mut data = Sparse::new(FORM_SIZE);
    data.put(0, &d(table(cx, &[(0x8, "thiscall0"), (0x110, "window_run"), (0x124, "thiscall0"), (0x128, "thiscall0"), (0x170, "thiscall0")])?));
    let parent_table = table(cx, &[(0x8, "thiscall0"), (0xD4, "thiscall1")])?;
    let parent = place_bytes(cx, &d(parent_table))?;
    data.put(PARENT, &d(parent));
    data.put(SURFACE, &[0; SURFACE_SIZE]);
    data.put(SURFACE + 0x5C, &d(font_with(cx, false)?));
    let control = table(cx, &[(0x4, "thiscall1"), (0x8, "thiscall0"), (0x124, "thiscall0")])?;
    data.put(0x38F0, &d(control));
    data.put(CLOSE_BUTTON, &d(control));
    data.put(SCROLL_BAR, &d(control));

    // Who has met whom, both ways, and the rows of relations it draws from: treaties both ways too.
    let m = invariants::contacts(cx.rng, &mut |_| 0, 0.75, invariants::PLAYERS);
    let at = |p: usize, field: i64| players + invariants::PLAYER_SIZE * p as i64 + field;
    for (p, row) in m.iter().enumerate() {
        cx.st.write(at(p, PLAYER_CONTACT), &words(row));
    }
    // Ensure states with > 7 contacted active players exist so foreign_advisor_arrange opens more_civs_button.
    if cx.ctx.function == "foreign_advisor_arrange" && (edge == Some(0) || cx.rng.random() < 0.5) {
        let mut bits = read32(cx.st, game + GAME_PLAYER_BITS);
        for p in 1..=10usize {
            bits |= 1 << p;
            cx.st.write32(at(p, 0x1C), p as i64);
            if p != me as usize {
                cx.st.write32(at(me as usize, PLAYER_CONTACT + 4 * p as i64), 1);
                cx.st.write32(at(p, PLAYER_CONTACT + 4 * me), 1);
            }
        }
        cx.st.write32(game + GAME_PLAYER_BITS, bits);
    }
    let mut treaties = vec![vec![0i64; 32]; 32];
    for a in 0..32 {
        for b in a + 1..32 {
            if cx.rng.random() < 0.3 {
                let v = cx.rng.choice(&[1, 2, 4, 5, 6]);
                treaties[a][b] = v;
                treaties[b][a] = v;
            }
        }
    }
    for p in 0..32 {
        cx.st.write(at(p, PLAYER_TREATIES), &words(&treaties[p]));
        // Who it is allied with or embargoes, against whom: bits by player.
        let allies: Vec<i64> = (0..32).map(|_| cx.rng.choice(&[0, 0, 0, 0xE, 0x4])).collect();
        cx.st.write(at(p, PLAYER_ALLIANCES), &words(&allies));
        let embargoes: Vec<i64> = (0..32).map(|_| cx.rng.choice(&[0, 0, 0, 0xE, 0x4])).collect();
        cx.st.write(at(p, PLAYER_EMBARGOES), &words(&embargoes));
        cx.st.write32(at(p, PLAYER_COLOR), cx.rng.randrange_to(PALETTES as i64 - 1));
        cx.st.write32(at(p, PLAYER_ERA), cx.rng.randrange_to(4));
        for b in 0..32 {
            cx.st.write32(at(p, PLAYER_DEALS + 0x10 * b), 0);
        }
    }
    let war = invariants::wars(cx.rng, 0.2, invariants::PLAYERS);
    for (p, row) in war.iter().enumerate() {
        cx.st.write(at(p, PLAYER_AT_WAR), row);
    }

    // The players it compares: the player first, then others in the game it has met, or empty places.
    let bits = read32(cx.st, game + GAME_PLAYER_BITS);
    let others: Vec<i64> = (1..32).filter(|p| *p != me && bits >> p & 1 != 0).collect();
    let mut compared = vec![me];
    // Mostly few, so that some it has met are not listed, whom its menu offers.
    let empties = cx.rng.choice(&[0.4, 0.9, 0.9]);
    for _ in 1..8 {
        let p = if others.is_empty() || cx.rng.random() < empties { -1 } else { cx.rng.choice(&others) };
        compared.push(if compared.contains(&p) { -1 } else { p });
    }
    data.put(COMPARED, &words(&compared));
    // Which are shown: some, or now and then one alone, whose place the menu of those not listed takes.
    let alone = if cx.rng.random() < 0.3 { Some(cx.rng.randrange_to(8) as usize) } else { None };
    for k in 0..8 {
        let flag = match alone {
            Some(a) => u8::from(a == k),
            None => cx.rng.choice(&[0, 1, 1]),
        };
        data.put(FLAGS + k, &[flag]);
        data.put(SPOKEN + k, &[cx.rng.randrange_to(2) as u8]);
    }
    for k in 0..9 {
        data.put(SHOWN + k, &[cx.rng.choice(&[0, 1, 1, 1])]);
    }
    for at in TEXTS.into_iter().chain([TEXT_MPP]) {
        data.put(at, b"Word\0");
    }
    // The leaders: their centres (the arrange's) and boxes, as the show lays them out.
    for k in 0..8 {
        data.put(LEADER_XS + 4 * k, &d(LEADER_X[k] + 0x39));
        data.put(LEADER_YS + 4 * k, &d(LEADER_Y[k] + 0x20));
        data.put(LEADER_BOXES + 0x10 * k, &words(&[LEADER_X[k], LEADER_Y[k], LEADER_X[k] + 0x72, LEADER_Y[k] + 0x50]));
    }
    let counts: Vec<i64> = (0..64).map(|_| cx.rng.choice(&[0, 0, 0, 1, 2])).collect();
    data.put(LINE_COUNTS, &words(&counts));
    data.put(SAID, &d(cx.rng.randrange_to(3)));
    for (k, (l, r)) in TABS.iter().enumerate() {
        data.put(TAB_BOXES + 0x10 * k, &words(&[*l, 0x122, *r, 0x136]));
    }
    data.put(BOX_ALL, &words(&[0x2E9, 0x219, 0x333, 0x229]));
    data.put(BOX_NONE, &words(&[0x36C, 0x219, 0x3B6, 0x229]));
    // What is hovered, as a move leaves it.
    let hover = cx.rng.choice(&[-1, -1, 0, 1, 3, 7]);
    data.put(HOVER_LEADER, &d(hover));
    data.put(SHOWN_LEADER, &d(cx.rng.choice(&[-1, hover])));
    let tab = cx.rng.choice(&[-1, 0, 1, 2]);
    data.put(HOVER_TAB, &d(tab));
    data.put(SHOWN_TAB, &d(cx.rng.choice(&[-1, tab])));
    data.put(CURSOR_SET, &[cx.rng.randrange_to(2) as u8]);
    data.put(DEALS_SCROLL, &d(cx.rng.choice(&[0, 0, 5])));
    data.put(IN_DIPLOMACY, &[cx.rng.choice(&[0, 0, 1])]);
    for at in BYTES {
        data.put(at, &[cx.rng.randrange_to(2) as u8]);
    }
    let mode = match edge {
        Some(e) => (e % 3) as i64,
        None => cx.rng.randrange_to(3),
    };
    data.put(MODE, &d(mode));
    // The highlight's sprites, or none once closed: a deleting destructor and the art's palette, which its slot
    // 0x14 gives and which takes the colours.
    let target_table = table(cx, &[(0x14, "thiscall3")])?;
    let target = place_bytes(cx, &d(target_table))?;
    let art_table = table(cx, &[(0x14, "sprite_palette_part")])?;
    let art = place_bytes(cx, &words(&[art_table, target]))?;
    let sprite_table = table(cx, &[(0, "thiscall1")])?;
    for at in HIGHLIGHTS {
        let sprite = place_bytes(cx, &words(&[sprite_table, art]))?;
        data.put(at, &d(sprite));
    }
    // The players' palettes by colour: each its jgl palette at 4, or none.
    let palette_table = table(cx, &[(0x10, "thiscall3")])?;
    let jgl_palette = place_bytes(cx, &d(palette_table))?;
    let with = place_bytes(cx, &words(&[0, jgl_palette]))?;
    let without = place_bytes(cx, &words(&[0, 0]))?;
    let mut palettes = Vec::with_capacity(PALETTES);
    for _ in 0..PALETTES {
        palettes.push(cx.rng.choice(&[with, with, without]));
    }
    cx.st.write(cx.places["player_palettes"], &words(&palettes));
    // The background surface, with its art or none yet.
    let image = table(cx, &[(0xD8, "art_size"), (0xDC, "art_size")])?;
    let art_at = if cx.rng.random() < 0.8 { place_bytes(cx, &d(image))? } else { 0 };
    cx.st.write(cx.places["advisor_background"] + 4, &d(art_at));
    cx.st.write(civ3_gen_stubs::consts::ART_SIZE, &d(cx.rng.choice(&[0x400, 0x300])));
    cx.st.write32(cx.places["foreign_deals_sprite"] + 0x18, 0xE0);
    let turn = cx.rng.choice(&[0, 5, 100]);
    cx.st.write32(game + GAME_TURN, turn);
    // The deals of the place chosen, both ways, with turns left to run or none.
    // A click chooses a place only where a player is.
    let places: Vec<i64> = (1..8).filter(|k| compared[*k as usize] != -1).collect();
    let chosen = if places.is_empty() || cx.rng.random() < 0.3 { -1 } else { cx.rng.choice(&places) };
    data.put(DEALS_OF, &((chosen & 0xFFFF) as u16).to_le_bytes());
    let other = if chosen == -1 { -1 } else { compared[chosen as usize] };
    if other != -1 {
        let n = cx.rng.choice(&[0, 1, 2, 3]);
        let mut theirs = Vec::new();
        let mut ours = Vec::new();
        for _ in 0..n {
            let until = turn + cx.rng.choice(&[-1, 3, 20, 40]);
            theirs.push((cx.rng.randrange_to(4), until));
            ours.push((cx.rng.randrange_to(4), until));
        }
        let (head_theirs, head_ours) = (deal_chain(cx, &theirs)?, deal_chain(cx, &ours)?);
        cx.st.write32(at(other as usize, PLAYER_DEALS + 0x10 * me), head_theirs);
        cx.st.write32(at(me as usize, PLAYER_DEALS + 0x10 * other), head_ours);
    }
    // The check boxes: each a virtual base whose vbtable's 4 gives the window, its slots a button's.
    let vbtable = place_bytes(cx, &words(&[0, CHECK_BOX_FORM as i64, CHECK_BOX_BASE as i64]))?;
    let window = table(cx, &[(0x4, "thiscall1"), (0x8, "thiscall0"), (0x124, "thiscall0")])?;
    for (first, n) in CHECK_BOXES {
        for k in 0..n {
            let box_at = first + CHECK_BOX_SIZE * k;
            data.put(box_at, &d(vbtable));
            data.put(box_at + CHECK_BOX_FORM, &d(window));
            // Its one row, of id 0, which the show gives it, and whether it is marked.
            let rows = rows_without_arena(cx, &[0], &NAMES)?;
            data.put(box_at + CHECK_BOX_BASE + CHECK_BOX_ROWS, &rows);
            data.put(box_at + CHECK_BOX_BASE + CHECK_BOX_MARKS, &d(cx.rng.randrange_to(2)));
        }
    }
    // The advisors' window, which it runs again after diplomacy.
    let advisors = table(cx, &[(0x110, "window_run")])?;
    cx.st.write(cx.places["advisors"], &d(advisors));
    // The civilizations' leaders' titles (slot 0x14), which the names read: text in the record.
    let civs = read32(cx.st, cx.places["scenario_civilizations"]);
    let civ_table = read32(cx.st, civs);
    cx.st.write32(civ_table + 0x14, entry(cx, "civ_leader_title"));
    for k in 0..2 {
        cx.st.write(civs + CIV_SIZE * k + CIV_LEADER_TITLE, b"Chief\0");
    }
    // The word before the player's contact, which a right click on an empty place tests as the contact of
    // player -1 (0x005359e5), and which then asks for the race before the players' array: clear.
    cx.st.write32(at(me as usize, PLAYER_CONTACT - 4), 0);
    pedia_and_needs(cx)?;
    place_sparse(cx, &data)
}

fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    match base {
        "foreign-form" => int(form(cx, edge)?),
        "foreign-form-base" => int(form(cx, edge)? + SURFACE as i64),
        "foreign-form-dataio" => int(form(cx, edge)? + DATAIO as i64),
        "foreign-x" => {
            // On a leader mostly, else a tab, a word or nothing; foreign-y takes the same place.
            let k = cx.rng.randrange_to(8) as usize;
            let (x, y) = match cx.rng.randrange_to(10) {
                0..=5 => (LEADER_X[k] + 2, LEADER_Y[k] + 2),
                6 => (TABS[k % 3].0 + 2, 0x128),
                7 => (0x2F0, 0x220),
                8 => (0x370, 0x220),
                _ => (0, 0),
            };
            cx.ctx.set(Pointer(y));
            int(x)
        }
        "foreign-y" => int(cx.ctx.get::<Pointer>().expect("a foreign-y needs a foreign-x before it").0),
        _ => panic!("advisor_foreign: no kind {base}"),
    }
}

pub fn module() -> Module {
    let guests = &["thiscall0", "thiscall1", "thiscall3", "art_size", "sprite_palette_part", "civ_leader_title"];
    let kinds = vec![
        kind("foreign-form", 3, guests).wide(),
        kind("foreign-form-base", 3, guests).wide(),
        kind("foreign-form-dataio", 3, guests).wide(),
        KindDecl::new("foreign-x", 1),
        KindDecl::new("foreign-y", 1),
    ];
    common::module("advisor_foreign", kinds, |cx, k: &Kind, edge| {
        begin(cx, k);
        value(cx, k.base, edge)
    })
}
