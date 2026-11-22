//! The diplomacy screen (civ3/ui/diplomacy_form.cpp).
//!
//! - diplomacy-form: the screen (diplomacy_form.h): its vtable's leave (slot 0x170) and refresh
//!   (0x124), the other party (one of the first players), whether they meet, the outcome, the mode,
//!   the trade's state and its flags; the offers of both sides to the other (lists of offers: a
//!   deleting destructor, a kind, an item, an amount, the next and previous), the player's choices (a
//!   list of the same); and the lists of what each side can trade: the categories (their names),
//!   whether each is opened and expanded, their items (12 bytes) and counts, the first rows shown and
//!   the selected ones; the run of its window (0x110) and the chat's field (a vtable at 0x2070), whether
//!   it is open and the other's messages counted; and the game's popup form.
//! - diplomacy-offers: a list of offers a deal brings (as above), or none.
//! - diplomacy-civ: the player whom the screen opens with: none (-1, the player chooses) or another
//!   civilization of the world, mostly its AI, as the places that open it pass (never the screen's
//!   player nor the barbarians);
//! - diplomacy-no-audience: whether the screen opens without an audience asked: always for none (-1)
//!   before it, which only the player's own command passes, else either;
//! - diplomacy-other: the other party of the open screen, of such a world: mostly its AI, else another
//!   civilization.
//! - diplomacy-city: the city a message of the player's names (0x43's, a threat): none (-1), or one of
//!   the world's, as the choices' reset finds it.
//!
//! The screen's player is the trader-screen of a players' world (city_turn), whose AI is mostly the
//! other party; the world's civilizations have the text each has in Text\diplomacy.txt (or none, -1),
//! which the AI's words read.

use civ3_gen::args::{Kind, Val};
use civ3_gen::state::{M32, Placed, Sparse};
use civ3_gen_checks::invariants;
use civ3_gen_controls::ui_parts::{begin, font_with};
use civ3_gen_core::registry::Module;
use civ3_gen_engine::common::{self, *};
use civ3_gen_stubs::consts::{POPUP_FORM, TEXT_LEFT, TEXT_LINES, TEXT_LINE_AT};
use civ3_gen_units::city_queries::CityQuery;
use civ3_gen_units::{place as place_bytes, place_sparse, read32};
use civ3_gen_world::cx::Cx;

use crate::diplomacy_window;
use crate::ui::snapshot;

// Up to the end of its chat's text field (a field of 0x1970 bytes at CHAT).
const FORM_SIZE: usize = 0x39E0;
const DRAWN: usize = 0xEA0;
const LEADER_TIME: usize = 0xEF0;
const OTHER: usize = 0xE98;
const MEETING: usize = 0xEA8;
const OUTCOME: usize = 0xEAC;
const MODE: usize = 0xED8;
const THEIR_OFFERS: usize = 0xF80;
const OUR_OFFERS: usize = 0x1180;
const CHOICES: usize = 0x1380;
const CHAT: usize = 0x2070;
const OPEN: usize = 0xEA7;
const MESSAGES_SAID: usize = 0xE9C;
const SURFACE: usize = 0x274;
const SURFACE_FONT: usize = 0x5C;
const CHAT_TEXT: usize = 0x1934;
const CHAT_LENGTH: usize = 0x193C;
// The bytes and dwords the methods test.
const FLAGS: [usize; 8] = [0xEE9, 0xEFC, 0xEFD, 0xEFE, 0xEFF, 0xF00, 0xF01, 0xF02];
const TRADE_STATE: usize = 0xEEC;
const UNKNOWN_1390: usize = 0x1390;
const SELECTED: [usize; 2] = [0xEB4, 0xEB8];
const FIRST_SHOWN: [usize; 2] = [0xEC4, 0xEC8];
const EXPANDED: usize = 0xF03;
const OUR_OPEN: usize = 0xF0E;
const THEIR_OPEN: usize = 0xF19;
const OUR_COUNTS: usize = 0xF24;
const THEIR_COUNTS: usize = 0xF50;
const CATEGORIES: usize = 0x139C;
const ITEMS: usize = 0x13A0;
const CIV_SIZE: i64 = 0x974;
const CIV_DIPLOMACY_TEXT: i64 = 0x968;
// The items of each category: the treaties, a player's (alliances, embargoes, contact), the maps, the
// resources, gold, the technologies, the cities and the units, as many as the assembly writes of each.
pub(crate) const ITEM_COUNTS: [i64; 11] = [3, 32, 32, 2, 32, 64, 64, 2, 128, 0x200, 0x2000];

// The words of a section of Text\diplomacy.txt, as the game's have them.
const WORDS: [&[u8]; 6] = [b"\"Greetings.\"", b"\"I, $AI0, greet you.\"", b"\"We have nothing to discuss.\"", b"\"Leave us in peace.\"", b"\"Our people love peace, but are skilled in the arts of war.\"", b""];
// The head's lines, by the section's script_line_condition (1 to 4).
const HEAD: [&str; 4] = ["#civ", "#power", "#mood", "#random"];
const SECTION_LINES: i64 = 96;

struct Civ(i64);

/// A list (16 bytes: a count at 4, the first and last items at 8 and 0xc) of up to three offers (0x18
/// bytes: a deleting destructor, a kind of the 11 categories at 4, an item at 8, an amount at 0xc, the
/// next and previous at 0x10 and 0x14).
fn offer_list(cx: &mut Cx) -> R<Vec<u8>> {
    let item_vtable = table(cx, &[(0, "thiscall1")])?;
    let goods = snapshot(cx).read(cx.st, cx.places["scenario_good_count"], 4).map(|g| i32::from_le_bytes(g.try_into().unwrap()) as i64);
    let n = cx.rng.choice(&[0, 0, 1, 2, 3]);
    let mut places = Vec::with_capacity(n);
    for _ in 0..n {
        places.push(place(cx, 0x18)?);
    }
    for (k, a) in places.iter().enumerate() {
        let mut data = Sparse::new(0x18);
        data.put(0, &d(item_vtable));
        let kind = cx.rng.choice(&[0, 0, 1, 3, 5, 7, 7, 8, 10]);
        // One of its category's items, which the form's lists have: a resource one of the world's GOOD
        // records, which the assembly lists (gold where it has none).
        let item: i64 = cx.rng.choice(&[0, 0, 1, 2]);
        let (kind, most) = match (kind, goods) {
            (5, Some(0)) => (7, ITEM_COUNTS[7]),
            (5, Some(n)) => (5, n.min(ITEM_COUNTS[5])),
            _ => (kind, ITEM_COUNTS[kind as usize]),
        };
        data.put(4, &d(kind));
        data.put(8, &d(item.rem_euclid(most)));
        data.put(0xC, &d(cx.rng.choice(&[0, 10, 1000])));
        data.put(0x10, &d(places.get(k + 1).copied().unwrap_or(0)));
        data.put(0x14, &d(if k != 0 { places[k - 1] } else { 0 }));
        cx.st.write_sparse(*a, &data);
    }
    let first = places.first().copied().unwrap_or(0);
    let last = places.last().copied().unwrap_or(0);
    Ok(words(&[0, n as i64, first, last]))
}

/// The section of Text\diplomacy.txt that the AI's words read, as the global text reader's stub gives
/// it (consts::TEXT_LINES): its head (#civ, #power and #mood, 0 or 1, and #random, the lines of a
/// group), each now and then left out, then its words, as many as the groups of the most lines that
/// the head can pick need; and the reader's line, which prefs_value points to in the game.
fn section(cx: &mut Cx) -> R<()> {
    let mut head: Vec<Vec<u8>> = Vec::new();
    for h in HEAD {
        if cx.rng.random() < 0.8 {
            let v = if h == "#random" { cx.rng.choice(&[0, 1, 2, 3]) } else { cx.rng.choice(&[0, 1]) };
            head.push(format!("{h} {v}").into_bytes());
        }
    }
    cx.rng.shuffle(&mut head);
    let mut lines: Vec<Vec<u8>> = head.clone();
    for _ in 0..SECTION_LINES {
        lines.push(cx.rng.choice(&WORDS).to_vec());
    }
    // Now and then fewer, which the reads past them find at the file's end.
    if cx.rng.random() < 0.1 {
        let keep = cx.rng.randrange(head.len() as i64 + 1, lines.len() as i64) as usize;
        lines.truncate(keep);
    }
    let data: Vec<u8> = lines.iter().flat_map(|x| [x.as_slice(), &[0]].concat()).collect();
    let at = place_bytes(cx, &data)?;
    cx.st.write(TEXT_LINES, &d(at));
    cx.st.write(TEXT_LEFT, &d(lines.len() as i64));
    let line = place(cx, 0x200)?;
    cx.st.write(line, &[0]);
    cx.st.write(TEXT_LINE_AT, &d(line));
    cx.st.write(cx.places["prefs_value"], &d(line));
    Ok(())
}

#[derive(Clone, Copy)]
pub(crate) struct LastForm(pub(crate) i64);

pub fn form(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let at = place(cx, FORM_SIZE as i64)?;
    let data = form_data(cx, edge, at)?;
    cx.st.write_sparse(at, &data);
    Ok(at)
}

/// The form's bytes, for it at `at`.
pub(crate) fn form_data(cx: &mut Cx, edge: Option<usize>, at: i64) -> R<Sparse> {
    let mut data = Sparse::new(FORM_SIZE);
    let slots = [&[(0x110, "window_run"), (0x124, "thiscall0"), (0x128, "thiscall0"), (0x170, "thiscall1")], diplomacy_window::SLOTS].concat();
    let vtable = table(cx, &slots)?;
    data.put(0, &d(vtable));
    data.put(CHAT, &d(table(cx, &[(0x4, "thiscall1"), (0x8, "thiscall0"), (0x124, "thiscall0")])?));
    // The chat's text and the most characters it takes, which the screen made it with.
    let chat_text = place(cx, 0x100)?;
    let text: &[u8] = cx.rng.choice(&[&b"\0"[..], &b"Hello\0"[..]]);
    cx.st.write(chat_text, text);
    data.put(CHAT + CHAT_TEXT, &d(chat_text));
    data.put(CHAT + CHAT_LENGTH, &d(cx.rng.choice(&[0x3F, 0xFF])));
    // Its surface's font, which the screen sets before it draws, whose line height the lists divide by.
    let font = font_with(cx, false)?;
    data.put(SURFACE + SURFACE_FONT, &d(font));
    let screen = cx.ctx.screen_player.map(|me| (me, cx.ctx.phase_id.expect("a trader-screen's AI")));
    if matches!(cx.ctx.function.as_str(), "diplomacy_form_advise_trade" | "diplomacy_form_ai_answer") {
        // The advisors' script, whose sections the foreign advisor's word on trade reads.
        crate::advisors::quip_lines(cx)?;
    } else if screen.is_some() {
        section(cx)?;
    }
    // The game's popup form, whose refusal of a meeting it shows.
    let popup = place(cx, 0x2140)?;
    cx.st.write(POPUP_FORM, &d(popup));
    data.put(OPEN, &[cx.rng.choice(&[0, 0, 1])]);
    data.put(MESSAGES_SAID, &d(cx.rng.randrange_to(3)));
    let other = if let Some((me, ai)) = screen {
        // The other party of a players' world (city_turn's trader-screen): mostly its AI, whose world is
        // the fullest, else another civilization; never the screen's player nor the barbarians.
        let mut others = vec![ai];
        others.extend((1..4).filter(|j| *j != me && *j != ai));
        let other = match edge {
            Some(e) => others[e % others.len()],
            None => {
                if cx.rng.random() < 0.6 {
                    ai
                } else {
                    cx.rng.choice(&others)
                }
            }
        };
        // The text each of the world's civilizations (two RACE records) has in Text\diplomacy.txt, which
        // the AI's words read, or none (-1).
        let civs = read32(cx.st, cx.places["scenario_civilizations"]);
        for k in 0..2 {
            let v = cx.rng.choice(&[-1, 0, 1, 2]);
            cx.st.write(civs + CIV_SIZE * k + CIV_DIPLOMACY_TEXT, &d(v));
        }
        other
    } else {
        match edge {
            Some(e) => (e % 4) as i64,
            None => cx.rng.choice(&[1, 2, 3]),
        }
    };
    data.put(OTHER, &d(other));
    // The players' flags of each other (player.h, 0x11e4: 0 from the constructor, which a hotseat game's
    // deals set), and the scenario's technologies' flags (TECH's 0x68), which what each side can trade
    // asks, where the world leaves them unset.
    let mem = snapshot(cx);
    for p in 0..32 {
        let at = cx.places["players"] + invariants::PLAYER_SIZE * p + 0x11E4;
        if mem.read(cx.st, at, 32).is_none() {
            let flags: Vec<u8> = (0..32).map(|_| u8::from(cx.rng.random() < 0.05)).collect();
            cx.st.write(at, &flags);
            reached_bytes(cx, at, Placed("hotseat-accepted"), 32);
        }
    }
    let techs = mem.read(cx.st, cx.places["scenario_techs"], 4);
    let count = mem.read(cx.st, cx.places["scenario_tech_count"], 4);
    if let (Some(techs), Some(count)) = (techs, count) {
        let techs = u32::from_le_bytes(techs.try_into().unwrap()) as i64;
        let count = i32::from_le_bytes(count.try_into().unwrap()) as i64;
        for t in 0..count.clamp(0, 128) {
            if mem.read(cx.st, techs + 0x74 * t + 0x68, 4).is_none() {
                let flags = (0..32).filter(|_| cx.rng.random() < 0.08).fold(0, |bits, b| bits | 1i64 << b);
                cx.st.write(techs + 0x74 * t + 0x68, &d(flags));
            }
        }
    }
    data.put(MEETING, &[cx.rng.randrange_to(2) as u8]);
    data.put(OUTCOME, &d(cx.rng.choice(&[0, 1, 4, 5, 2])));
    let mode = match edge {
        Some(e) => e as i64,
        None => cx.rng.choice(&[1, 2, 3, 4, 0]),
    };
    data.put(MODE, &d(mode));
    data.put(TRADE_STATE, &d(cx.rng.choice(&[0, 1, 1, 2])));
    data.put(UNKNOWN_1390, &d(cx.rng.choice(&[0, 5])));
    for at in FLAGS {
        data.put(at, &[cx.rng.randrange_to(2) as u8]);
    }
    for k in 0..32 {
        for base in [THEIR_OFFERS, OUR_OFFERS] {
            let list = if k as i64 == other { offer_list(cx)? } else { vec![0; 0x10] };
            data.put(base + 0x10 * k, &list);
        }
    }
    data.put(CHOICES, &offer_list(cx)?);
    // The lists of what each side can trade.
    for at in SELECTED.into_iter().chain(FIRST_SHOWN) {
        data.put(at, &d(cx.rng.choice(&[0, 0, 1, 3])));
    }
    for k in 0..11 {
        data.put(EXPANDED + k, &[cx.rng.randrange_to(2) as u8]);
        data.put(OUR_OPEN + k, &[cx.rng.choice(&[0, 1, 1])]);
        data.put(THEIR_OPEN + k, &[cx.rng.choice(&[0, 1, 1])]);
    }
    let mut names = Sparse::new(12 * 11);
    for k in 0..11 {
        let name: &[u8] = cx.rng.choice(&[&b"Gold\0"[..], &b"Maps\0"[..], &b"\0"[..]]);
        names.put(12 * k, &d(place_bytes(cx, name)?));
    }
    data.put(CATEGORIES, &d(place_sparse(cx, &names)?));
    // Each category's items (12 bytes: their object, ours and theirs to trade at 4 and 6, tradeable by us
    // and them at 5 and 7, the bits of the sides that offered them at 8), and the counts of each side's
    // that it has and has not offered, as the assembly counts them, which the list's drawing walks the
    // items until it has shown. The resources' items are the world's GOOD records, by their index (the
    // sides' spare copies of each are by it too), and the technologies' its TECH records: the assembly marks
    // none past them.
    let count_of = |cx: &mut Cx, name: &str| snapshot(cx).read(cx.st, cx.places[name], 4).map_or(6, |g| u32::from_le_bytes(g.try_into().unwrap()) as i64);
    let goods = count_of(cx, "scenario_good_count");
    let techs = count_of(cx, "scenario_tech_count");
    for k in 0..11 {
        let n = ITEM_COUNTS[k];
        let mut items = Sparse::new(12 * n as usize);
        let (mut ours, mut theirs) = (0, 0);
        for j in 0..n.min(6) {
            let at = 12 * j as usize;
            items.put(at, &d(cx.rng.randrange_to(4)));
            let mut bytes = [0u8; 4];
            for byte in &mut bytes {
                let records = match k {
                    5 | 6 => goods,
                    8 => techs,
                    _ => n,
                };
                *byte = if j < records { cx.rng.choice(&[0, 1, 1]) } else { 0 };
            }
            items.put(at + 4, &bytes);
            let offered = cx.rng.choice(&[0, 0, 1, 2, 3]);
            items.put(at + 8, &d(offered));
            ours += i64::from(bytes[0] != 0 && offered & 2 == 0);
            theirs += i64::from(bytes[2] != 0 && offered & 1 == 0);
        }
        data.put(ITEMS + 4 * k, &d(place_sparse(cx, &items)?));
        data.put(OUR_COUNTS + 4 * k, &d(ours));
        data.put(THEIR_COUNTS + 4 * k, &d(theirs));
    }
    // The parts drawn since the idle last showed them: the whole window now and then, else any of the
    // six that the mouse's moves and the advisor's fade draw again; and the time the leader's art was
    // drawn last, around the clock's.
    if matches!(cx.ctx.function.as_str(), "diplomacy_form_show_drawn" | "diplomacy_form_idle") {
        // Its window and surface as a shown form's of a window tree, which drawing a part again walks to
        // the screen: the form's own vtable and font kept, its window's form itself.
        let shown = civ3_gen_engine::engine_window_parts::value_int(cx, "window-shown-form", None)?;
        let window = read(cx, shown, 0x574);
        data.put(4, &window[4..]);
        data.put(0xB0, &d(at));
        data.put(SURFACE + SURFACE_FONT, &d(font));
        data.put(DRAWN, &[u8::from(cx.rng.random() < 0.2)]);
        for k in 1..7 {
            data.put(DRAWN + k, &[cx.rng.randrange_to(2) as u8]);
        }
        data.put(LEADER_TIME, &d(cx.rng.choice(&[0, 0x1388, 0x7FFF_FFFF, -1])));
    }
    diplomacy_window::fields(cx, &mut data)?;
    Ok(data)
}

fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    match base {
        "diplomacy-form" => {
            let at = form(cx, edge)?;
            cx.ctx.set(LastForm(at));
            // The other party's head (0x1bf4) as the screen holds it, which its destructor releases; and jgl's
            // object, which the game has from its start, and which the release of the form's sprites (sprite_release's
            // stub, drawing.rs) asks whether there is.
            if cx.ctx.function == "diplomacy_form_destruct" {
                crate::leader_art::object_at(cx, None, at + 0x1BF4)?;
                if !cx.st.contains_write(cx.places["jgl"]) {
                    let object = place_bytes(cx, &[0; 0x10])?;
                    cx.st.write(cx.places["jgl"], &d(object));
                }
            }
            int(at)
        }
        "diplomacy-civ" | "diplomacy-other" => {
            let me = cx.ctx.screen_player.unwrap_or_else(|| panic!("a {base} needs a trader-screen before it"));
            let ai = cx.ctx.phase_id.expect("a trader-screen's AI");
            let others: Vec<i64> = (1..4).filter(|j| *j != me && *j != ai).collect();
            if let Some(e) = edge {
                let case = if base == "diplomacy-other" { [ai, others[0]][e] } else { [M32, ai, others[0]][e] };
                cx.ctx.set(Civ(case));
                return int(case);
            }
            let civ = if base == "diplomacy-civ" && cx.rng.random() < 0.3 {
                M32
            } else if cx.rng.random() < 0.6 {
                ai
            } else {
                cx.rng.choice(&others)
            };
            cx.ctx.set(Civ(civ));
            int(civ)
        }
        "diplomacy-city" => {
            let n = cx.ctx.get::<CityQuery>().expect("a trader-screen's cities").cities.len() as i64;
            int(match edge {
                Some(e) => [M32, n - 1][e],
                None => {
                    if cx.rng.random() < 0.3 {
                        M32
                    } else {
                        cx.rng.randrange_to(n)
                    }
                }
            })
        }
        "diplomacy-no-audience" => {
            if cx.ctx.get::<Civ>().is_some_and(|c| c.0 == M32) {
                return int(1);
            }
            int(edge_or_randrange(cx, edge, 2) as i64)
        }
        "diplomacy-offers" => {
            // The offers a deal brings to the screen, or none.
            if edge == Some(0) || cx.rng.random() < 0.3 {
                return int(0);
            }
            let list = offer_list(cx)?;
            int(place_bytes(cx, &list)?)
        }
        // The form as the global it is (diplomacy_form), which its idle draws.
        "diplomacy-form-global" => {
            let at = cx.places["diplomacy_form"];
            Ok(Val::Bytes(form_data(cx, edge, at)?))
        }
        // The screen's player, whom its own command lets choose whom to talk to (the do_diplomacy's call
        // passes it).
        "diplomacy-me" => int(cx.ctx.screen_player.expect("a diplomacy-me needs a trader-screen before it")),
        // Either side's offers to the other party of the last form, the lists its words name.
        "diplomacy-form-offers" => {
            let at = cx.ctx.get::<LastForm>().expect("a form's offers need the form before them").0;
            let other = read32(cx.st, at + OTHER as i64);
            let base = match edge {
                Some(e) => [THEIR_OFFERS, OUR_OFFERS][e],
                None => cx.rng.choice(&[THEIR_OFFERS, OUR_OFFERS]),
            };
            int(at + base as i64 + 0x10 * other)
        }
        // The player's choices of the form, a list the choices' reset fills.
        "diplomacy-choices" => int(form(cx, edge)? + CHOICES as i64),
        // A text the screen wraps line by line: words as the AI's and the player's are, or what is left
        // of them after a line; never none, as each caller stops at none (diplomacy_form.cpp,
        // diplomacy_click.cpp and diplomacy_deal.cpp: `for (text = temp_str; text; ...)`).
        "diplomacy-wrap-text" => {
            let text: &[u8] = cx.rng.choice(&WORDS);
            let mut bytes = text.to_vec();
            if cx.rng.random() < 0.3 {
                bytes = [&bytes[..], b" ", &bytes[..], b" ", &bytes[..], b" ", &bytes[..]].concat();
            }
            bytes.push(0);
            int(place_bytes(cx, &bytes)?)
        }
        "diplomacy-form-surface" | "voice-peer" | "diplomacy-x" | "diplomacy-y" => diplomacy_window::value(cx, base, edge),
        _ => panic!("diplomacy_screen: no kind {base}"),
    }
}

pub fn module() -> Module {
    let kinds = vec![
        kind("diplomacy-form", 5, &["thiscall0", "thiscall1", "thiscall3", "art_size"]).wide(),
        kind("diplomacy-offers", 5, &["thiscall1"]),
        civ3_gen_core::registry::KindDecl::new("diplomacy-civ", 3),
        civ3_gen_core::registry::KindDecl::new("diplomacy-other", 2),
        civ3_gen_core::registry::KindDecl::new("diplomacy-no-audience", 2),
        civ3_gen_core::registry::KindDecl::new("diplomacy-city", 2),
        kind("diplomacy-form-surface", 5, &["thiscall0", "thiscall1", "thiscall3", "art_size"]).wide(),
        kind("diplomacy-form-global", 5, &["thiscall0", "thiscall1", "thiscall3", "art_size"]).wide(),
        kind("diplomacy-choices", 5, &["thiscall0", "thiscall1", "thiscall3", "art_size"]).wide(),
        civ3_gen_core::registry::KindDecl::new("diplomacy-wrap-text", 2),
        civ3_gen_core::registry::KindDecl::new("diplomacy-form-offers", 2),
        civ3_gen_core::registry::KindDecl::new("diplomacy-me", 1),
        civ3_gen_core::registry::KindDecl::new("voice-peer", 4),
        civ3_gen_core::registry::KindDecl::new("diplomacy-x", 4),
        civ3_gen_core::registry::KindDecl::new("diplomacy-y", 4),
    ];
    common::module("diplomacy_screen", kinds, |cx, k: &Kind, edge| {
        begin(cx, k);
        value(cx, k.base, edge)
    })
}
