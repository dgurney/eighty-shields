//! The diplomacy screen's clicks (civ3/ui/diplomacy_click.cpp).
//!
//! - diplomacy-click-form: the screen of diplomacy_screen's diplomacy-form as a click finds it, with
//!   what the click is aimed at: its 16 boxes as its init makes them, its paint (slot 0x58), the
//!   global form's vtable (whose run the advisors' box calls); the player's choices, of those its
//!   mode offers, each with the lines it takes; the other party now and then a person (a hotseat or
//!   a network game), with the hotseat deal's offers of the two; the text a popup's field took and
//!   the size of the radio buttons' art. The edge states aim at each choice and each box in turn;
//!   the others at a choice, a row of a side's list, a box, an offer on the table, a deal in force,
//!   an expression's button or anywhere.
//! - diplomacy-click-x, diplomacy-click-y: where that click is.
//! - diplomacy-click-player: one of the two parties of such a screen with a person on the other side,
//!   whose hotseat deal's methods and deals' nodes the clicks call; diplomacy-click-partner: the other
//!   of the two; diplomacy-click-offer, -offer-item and -offer-amount: an offer, mostly one of the
//!   player's to the partner in their hotseat deal; diplomacy-click-deal-node: a node of the player's
//!   deals in force with the partner, or none.
//! - diplomacy-click-network: the network object and the records of the players' machines, for the
//!   clicks' messages; diplomacy-click-civ: a civilization of the world; diplomacy-click-sprite: a
//!   sprite; diplomacy-click-game: the game, a hotseat one or not.
//!
//! The lines' heights that the screen's surface answers come from the queue of results, whose first
//! ones are one font's height for the calls before the click's place is known, so that the rows the
//! click's place is counted in are the font's.

use civ3_gen::args::{Kind, Val};
use civ3_gen::state::M32;
use civ3_gen_controls::ui_parts::begin;
use civ3_gen_core::registry::{KindDecl, Module, ReachedArg};
use civ3_gen_cities::city_turn::{deal_item, deal_nodes, query, turn, Item};
use civ3_gen_engine::common::{self, *};
use civ3_gen_stubs::consts::POPUP_FORM;
use civ3_gen_units::city_queries as cq;
use civ3_gen_units::{place as place_bytes, read32};
use civ3_gen_world::cx::Cx;

use crate::diplomacy_screen;

const OTHER: i64 = 0xE98;
const MEETING: i64 = 0xEA8;
const OUTCOME: i64 = 0xEAC;
const FIRST_ROWS: [i64; 2] = [0xEC8, 0xEC4];
const OFFERS_FIRST: [i64; 2] = [0xECC, 0xED0];
const DEALS_FIRST: i64 = 0xED4;
const MODE: i64 = 0xED8;
const TABLE: i64 = 0xEEC;
const EXPANDED: i64 = 0xF03;
const OPEN: [i64; 2] = [0xF19, 0xF0E];
const COUNTS: [i64; 2] = [0xF50, 0xF24];
const OFFERS: [i64; 2] = [0xF80, 0x1180];
const CHOICES: i64 = 0x1380;
const ITEMS: i64 = 0x13A0;
const PLAYER_AT_WAR: i64 = 0xD30;
const PLAYER_LISTS: i64 = 0x161C;
const BOXES: i64 = 0x13E0;
const GAME_HUMANS: i64 = 0x64;
const GAME_OFFLINE_MP: i64 = 0x339;
const HOTSEAT_AGREED: i64 = 0x11E4;
const HOTSEAT_OFFERS: i64 = 0x1CD0;
const MP_RECORD_SIZE: i64 = 0x63C;
const MP_RECORD_PLAYER: i64 = 0x62C;

// The boxes by id (x, y, width, height), as diplomacy_form_init adds them.
const BOX_RECTS: [[i64; 4]; 16] = [
    [0x16E, 0x2D1, 0x61, 0x18], [0x1CF, 0x2D1, 0x61, 0x18], [0x230, 0x2D1, 0x61, 0x18], [0x2E7, 0x236, 0x1A, 0x18],
    [0x2E7, 0x24E, 0x1A, 0x18], [0x105, 0x236, 0x1A, 0x18], [0x105, 0x24E, 0x1A, 0x18], [0x13C, 0x1CC, 0x192, 0x50],
    [0x119, 0x1DC, 0x1A, 0x18], [0x119, 0x1F4, 0x1A, 0x18], [0x2D6, 0x1DC, 0x1A, 0x18], [0x2D6, 0x1F4, 0x1A, 0x18],
    [0x352, 0, 0xB6, 0x6B], [0x32F, 0x6C, 0xC1, 0x5C], [0x220, 0x294, 0x55, 0x18], [0x27A, 0x294, 0x55, 0x18],
];

// What the player can say by the screen's mode (1 to 4), as diplomacy_form_reset_our_message_choices
// adds them.
const CHOICES_BY_MODE: [&[i64]; 4] = [
    &[0x3F, 0x41, 0x42, 0x47, 0x46, 0x43, 0x44, 0x4C, 0x4D],
    &[0x38, 0x39, 0x35, 0x36, 0x3A, 0x3B, 0x3C, 0x3D, 0x3E],
    &[0x48, 0x49, 0x3F, 0x40, 0x35, 0x36, 0x37, 0x4D],
    &[0x4A, 0x45, 0x4B, 0x4C, 0x4D],
];
const FIRST_CHOICE: i64 = 0x35;
const CHOICE_COUNT: usize = 25;

// The click's place, for the kinds of its coordinates.
#[derive(Clone)]
struct Click(i64, i64);

// The two parties (the other, the screen's player), each one's offers to the other in a hotseat
// game's deal, and the nodes of each one's deals in force with the other.
#[derive(Clone)]
struct Pair {
    players: [i64; 2],
    hotseat: [Vec<Item>; 2],
    deal_nodes: [Vec<i64>; 2],
}
// Which of the two a player's method is called on.
#[derive(Clone)]
struct Side(usize);

fn byte(cx: &mut Cx, at: i64) -> i64 {
    read(cx, at, 1)[0] as i64
}

/// The region map of the screen's boxes, in place.
fn boxes(cx: &mut Cx, form: i64) -> R<()> {
    let block = place(cx, 4 + 0x20 * 16)?;
    cx.st.write(block, &d(16));
    for (id, r) in BOX_RECTS.iter().enumerate() {
        // An entry's vtable, rectangle, detail and id; its tooltip none.
        let entry = words(&[cx.places["region_entry_vtable"], r[0], r[1], r[0] + r[2], r[1] + r[3], 0, id as i64, 0]);
        cx.st.write(block + 4 + 0x20 * id as i64, &entry);
    }
    let at = form + BOXES;
    cx.st.write(at, &[0; 0x60]);
    cx.st.write(at, &words(&[cx.places["region_map_vtable"], -1 & M32, -1 & M32]));
    cx.st.write(at + 0x18, &d(-1));
    cx.st.write(at + 0x48, &d(5));
    cx.st.write(at + 0x50, &words(&[block + 4, 16, 16, 1000]));
    Ok(())
}

/// The player's choices: `wanted` and others of the mode's, each of one or two lines, nine lines at
/// most. Their messages and lines in the list's order.
fn choices(cx: &mut Cx, form: i64, mode: i64, wanted: Option<i64>) -> R<Vec<(i64, i64)>> {
    let of_mode = CHOICES_BY_MODE[(mode - 1) as usize];
    let mut messages: Vec<i64> = of_mode.iter().copied().filter(|m| Some(*m) == wanted || cx.rng.random() < 0.4).collect();
    if messages.is_empty() {
        messages.push(cx.rng.choice(of_mode));
    }
    messages.truncate(5);
    if let Some(w) = wanted {
        if !messages.contains(&w) {
            messages[0] = w;
        }
    }
    let item_vtable = table(cx, &[(0, "thiscall1")])?;
    let list: Vec<(i64, i64)> = messages.iter().map(|m| (*m, cx.rng.choice(&[1, 1, 2]))).collect();
    let mut places = Vec::with_capacity(list.len());
    for _ in &list {
        places.push(place(cx, 0x18)?);
    }
    for (k, (message, lines)) in list.iter().enumerate() {
        let next = places.get(k + 1).copied().unwrap_or(0);
        let previous = if k != 0 { places[k - 1] } else { 0 };
        let arg = if *message == 0x43 { cx.rng.choice(&[-1 & M32, 0, 1]) } else { 0 };
        cx.st.write(places[k], &words(&[item_vtable, *message, arg, *lines, next, previous]));
    }
    cx.st.write(form + CHOICES, &words(&[0, list.len() as i64, places[0], *places.last().unwrap()]));
    Ok(list)
}

/// The rows of a side's list (0 theirs, 1 ours), as the click's walk counts them.
fn list_rows(cx: &mut Cx, form: i64, side: usize) -> i64 {
    let mut rows = 0;
    for k in 0..11 {
        if byte(cx, form + OPEN[side] + k) == 0 {
            continue;
        }
        rows += 1;
        if byte(cx, form + EXPANDED + k) != 0 {
            rows += read32(cx.st, form + COUNTS[side] + 4 * k);
        }
    }
    rows
}

/// A hotseat deal's offers of `from` to `to`: a list of the screen's kinds.
fn hotseat_offers(cx: &mut Cx, from: i64, to: i64) -> R<Vec<Item>> {
    let item_vtable = table(cx, &[(0, "thiscall1")])?;
    let items: Vec<Item> = (0..cx.rng.choice(&[0, 1, 2, 3]))
        .map(|_| {
            let kind = cx.rng.choice(&[0, 0, 1, 3, 5, 7, 8]);
            (kind, cx.rng.choice(&[0, 0, 1, 2]) % diplomacy_screen::ITEM_COUNTS[kind as usize], cx.rng.choice(&[0, 10, 1000]))
        })
        .collect();
    let (head, tail, _) = deal_nodes(cx, item_vtable, &items)?;
    let list = cx.places["players"] + cq::PLAYER_SIZE * from + HOTSEAT_OFFERS + 0x10 * to;
    cx.st.write(list + 4, &words(&[items.len() as i64, head, tail]));
    if !items.is_empty() {
        reached_bytes(cx, list + 4, "a hotseat game's deal: an offer of a person to another is added to this list (player_hotseat_offer_first, 0x0056b2db; player_hotseat_offer, 0x0056b34b), which the sessions, of one person, never make", 12);
    }
    Ok(items)
}

/// What each side can trade, as the assembly leaves it, with the offers on the table: the first
/// items of each category with their flags (a treaty, an alliance, an embargo and a map on both sides
/// or neither; contact on one side at most; a resource had but not always tradable; the others
/// tradable where had), a few of them offered (those of the two-sided categories by both), the lists
/// of the offers, and the counts of each side's items not offered. The offers of each side, in its
/// list's order.
fn tradables(cx: &mut Cx, form: i64, other: i64, long: bool) -> R<[Vec<Item>; 2]> {
    let goods = query(cx.ctx).goods.max(1);
    let techs = turn(cx.ctx).techs.max(1);
    let item_vtable = table(cx, &[(0, "thiscall1")])?;
    let mut offers: [Vec<Item>; 2] = [Vec::new(), Vec::new()];
    let most = if long { 9 } else { cx.rng.choice(&[0, 1, 3, 3]) };
    for k in 0..11i64 {
        let items = read32(cx.st, form + ITEMS + 4 * k);
        let listed = match k {
            0 => 3,
            1 | 2 | 4 => cq::PLAYERS,
            3 | 7 => 2,
            5 | 6 => goods.min(6),
            8 => techs.min(6),
            _ => 6,
        };
        let (mut ours, mut theirs, mut open) = (0, 0, [false, false]);
        for j in 0..diplomacy_screen::ITEM_COUNTS[k as usize].min(6) {
            // The players' items start at the first civilization.
            let has = j < listed && !(matches!(k, 1 | 2 | 4) && j == 0);
            let mut flags = [0u8; 4];
            if has {
                match k {
                    0..=3 => flags = [cx.rng.choice(&[0, 1, 1]); 4],
                    4 => match cx.rng.randrange_to(3) {
                        0 => flags = [1, 1, 0, 0],
                        1 => flags = [0, 0, 1, 1],
                        _ => {}
                    },
                    5 | 6 => {
                        for side in 0..2 {
                            flags[2 * side] = cx.rng.choice(&[0, 1, 1]);
                            flags[2 * side + 1] = if flags[2 * side] != 0 { cx.rng.choice(&[0, 1, 1]) } else { 0 };
                        }
                    }
                    _ => {
                        for side in 0..2 {
                            flags[2 * side] = cx.rng.choice(&[0, 1, 1]);
                            flags[2 * side + 1] = flags[2 * side];
                        }
                    }
                }
            }
            // Offered now and then, where it can be traded: by both sides, or by one.
            let mut offered = 0;
            let amount = if k == 7 { cx.rng.choice(&[1, 20, 350]) } else { 0 };
            if k <= 2 {
                if flags[1] != 0 && offers[0].len() < most && offers[1].len() < most && cx.rng.random() < 0.3 {
                    offered = 3;
                    offers[0].insert(0, (k, j, 0));
                    offers[1].insert(0, (k, j, 0));
                }
            } else {
                if flags[3] != 0 && offers[0].len() < most && cx.rng.random() < 0.3 {
                    offered |= 1;
                    offers[0].push((k, j, amount));
                }
                if flags[1] != 0 && offers[1].len() < most && cx.rng.random() < 0.3 {
                    offered |= 2;
                    offers[1].push((k, j, amount));
                }
            }
            open[1] |= flags[0] != 0;
            open[0] |= flags[2] != 0;
            ours += i64::from(flags[0] != 0 && offered & 2 == 0);
            theirs += i64::from(flags[2] != 0 && offered & 1 == 0);
            cx.st.write(items + 12 * j + 4, &flags);
            cx.st.write(items + 12 * j + 8, &d(offered));
        }
        cx.st.write32(form + COUNTS[1] + 4 * k, ours);
        cx.st.write32(form + COUNTS[0] + 4 * k, theirs);
        cx.st.write(form + OPEN[1] + k, &[u8::from(open[1])]);
        cx.st.write(form + OPEN[0] + k, &[u8::from(open[0])]);
    }
    for (side, list) in offers.iter().enumerate() {
        let (head, tail, _) = deal_nodes(cx, item_vtable, list)?;
        cx.st.write(form + OFFERS[side] + 0x10 * other + 4, &words(&[list.len() as i64, head, tail]));
    }
    Ok(offers)
}

/// The deals in force between the two: as many heads in each one's list, each with the count of its
/// items and its end, and its items of that side, peace the last of both sides'. The rows of each
/// deal, the longer of its sides.
fn deals(cx: &mut Cx, me: i64, other: i64, long: bool) -> R<(Vec<i64>, [Vec<i64>; 2])> {
    let goods = query(cx.ctx).goods.max(1);
    let (this_turn, techs) = {
        let t = turn(cx.ctx);
        (t.turn, t.techs.max(1))
    };
    let item_vtable = table(cx, &[(0, "thiscall1")])?;
    let n = if long { cx.rng.choice(&[2, 3, 4]) } else { cx.rng.choice(&[0, 1, 1, 2, 3]) };
    let mut sides: [Vec<Item>; 2] = [Vec::new(), Vec::new()];
    let mut rows = Vec::new();
    for _ in 0..n {
        // Due this turn or before mostly, as a deal that can be made anew is.
        let end = this_turn + cx.rng.choice(&[-5, -1, 0, 0, 0, 1, 20]);
        let peace = cx.rng.random() < 0.3;
        let mut longer = 0;
        for side in &mut sides {
            // The items a deal keeps are those that last (diplomacy.cpp's item_lasts).
            let mut items: Vec<Item> = (0..cx.rng.choice(&[0, 1, 1, 2, 3])).map(|_| deal_item(cx.rng, goods, techs)).collect();
            items.retain(|it| matches!(it.0, 1 | 2 | 5 | 6) || (it.0 == 0 && it.1 != 0) || (it.0 == 7 && it.1 == 0));
            if peace {
                items.push((0, 0, 0));
            }
            longer = longer.max(items.len() as i64);
            side.push((-1 & M32, items.len() as i64, end));
            side.extend(items);
        }
        rows.push(longer);
    }
    let players = cx.places["players"];
    let mut placed: [Vec<i64>; 2] = [Vec::new(), Vec::new()];
    for (side, (from, to)) in [(other, me), (me, other)].into_iter().enumerate() {
        let (head, tail, nodes) = deal_nodes(cx, item_vtable, &sides[side])?;
        cx.st.write(players + cq::PLAYER_SIZE * from + PLAYER_LISTS + 0x10 * to + 4, &words(&[sides[side].len() as i64, head, tail]));
        placed[side] = nodes;
    }
    Ok((rows, placed))
}

/// The screen with its click; `people` makes the other party a person.
fn form(cx: &mut Cx, edge: Option<usize>, people: bool) -> R<i64> {
    let me = cx.ctx.screen_player.expect("a diplomacy-click-form needs a trader-screen before it");
    let form = diplomacy_screen::form(cx, None)?;
    let vtable = table(cx, &[(0x58, "thiscall0"), (0x110, "window_run"), (0x124, "thiscall0"), (0x170, "thiscall1")])?;
    cx.st.write(form, &d(vtable));
    cx.st.write(cx.places["diplomacy_form"], &d(vtable));
    boxes(cx, form)?;
    let other = read32(cx.st, form + OTHER);

    // What the click is aimed at: a choice, a row of a side's list (any, or one of its gold's), a
    // box, an offer on the table or a deal in force, an expression of a network game, or anywhere.
    #[derive(Clone, Copy)]
    enum Aim {
        Choice(i64),
        List(usize, bool),
        Box(usize),
        Offer(usize),
        Deal,
        Face,
        Anywhere,
    }
    let aim = match edge {
        _ if people => Aim::Anywhere,
        Some(e) if e < CHOICE_COUNT => Aim::Choice(FIRST_CHOICE + e as i64),
        Some(e) => Aim::Box((e - CHOICE_COUNT) % 16),
        None => {
            let r = cx.rng.random();
            let side = cx.rng.randrange_to(2) as usize;
            if r < 0.3 {
                Aim::Choice(FIRST_CHOICE + cx.rng.randrange_to(CHOICE_COUNT as i64))
            } else if r < 0.42 {
                Aim::List(side, false)
            } else if r < 0.5 {
                Aim::List(side, true)
            } else if r < 0.72 {
                Aim::Box(cx.rng.randrange_to(16) as usize)
            } else if r < 0.84 {
                Aim::Offer(side)
            } else if r < 0.94 {
                Aim::Deal
            } else if r < 0.97 {
                Aim::Face
            } else {
                Aim::Anywhere
            }
        }
    };
    // The other party is a person in a game of several: never where a choice is aimed at (the AI's
    // alone take them), always for the boxes and the faces of people.
    let person = match aim {
        _ if people => true,
        Aim::Choice(_) => false,
        Aim::Box(14 | 15) | Aim::Face => true,
        Aim::Box(12 | 13) => edge.is_none() && cx.rng.random() < 0.1,
        _ => edge.is_none() && cx.rng.random() < 0.3,
    };
    let mut hotseat: [Vec<Item>; 2] = [Vec::new(), Vec::new()];
    // The game: of one person, a network game or a hotseat one, which hosts a session too (a game
    // of several people without one is not ruled out, and comes now and then).
    let (network, offline) = if matches!(aim, Aim::Face) {
        (true, false)
    } else if person {
        cx.rng.choice(&[(true, false), (true, false), (true, true), (true, true), (false, true), (false, false)])
    } else {
        cx.rng.choice(&[(false, false), (false, false), (true, false)])
    };
    let session = if network { cx.rng.choice(&[4, 5]) } else { cx.rng.choice(&[0, 0, 0, 1, 2, 3, 6]) };
    cx.st.write32(cx.places["multiplayer_state"], session);
    cx.st.write(cx.places["game"] + GAME_OFFLINE_MP, &[u8::from(offline)]);
    if person {
        let humans = cx.places["game"] + GAME_HUMANS;
        let v = read32(cx.st, humans) | 1 << other;
        cx.st.write32(humans, v);
        hotseat = [hotseat_offers(cx, other, me)?, hotseat_offers(cx, me, other)?];
        // Whether each has accepted their deal.
        let players = cx.places["players"];
        for (a, b) in [(me, other), (other, me)] {
            cx.st.write(players + cq::PLAYER_SIZE * a + HOTSEAT_AGREED + b, &[cx.rng.choice(&[0, 1])]);
        }
        // A meeting [guess] is with an AI.
        cx.st.write(form + MEETING, &[0]);
    }
    // The game's popup form's text slot, which the deals' ends call.
    let popup = read32(cx.st, POPUP_FORM);
    cx.st.write32(popup, turn(cx.ctx).popup_vtable);
    // Long lists now and then, which the table's and the lists' scrolling need.
    let long = matches!(aim, Aim::Box(4 | 6 | 9 | 11)) || cx.rng.random() < 0.15;
    let offers = tradables(cx, form, other, long)?;
    let (deal_rows, deal_nodes) = deals(cx, me, other, long)?;
    cx.ctx.set(Pair { players: [other, me], hotseat, deal_nodes });
    if long {
        for k in 0..11 {
            cx.st.write(form + EXPANDED + k, &[1]);
        }
    }
    // What a popup's field took last, and the size of the radio buttons' art, of the expressions.
    let entered: &[u8] = cx.rng.choice(&[&b"\0"[..], &b"0\0"[..], &b"1\0"[..], &b"25\0"[..], &b"400\0"[..], &b"99999\0"[..], &b"-5\0"[..], &b"x\0"[..]]);
    cx.st.write(cx.places["entered_text"], entered);
    let (face_width, face_height) = (cx.rng.choice(&[12, 16, 20]), cx.rng.choice(&[12, 16, 20]));
    cx.st.write(cx.places["radio_button_sprites"] + 0x18, &words(&[face_width, face_height]));
    // The table's rows scrolled within their lists.
    for at in OFFERS_FIRST.into_iter().chain([DEALS_FIRST]) {
        cx.st.write32(form + at, cx.rng.choice(&[0, 0, 0, 1, 2]));
    }
    // The font's height, which the first line heights asked are: the surface's stub answers a
    // result's low five bits and one.
    let height = cx.rng.choice(&[13, 15, 16, 18]);
    let asked = |n: usize| vec![height - 1; n];
    let time = cx.rng.getrandbits(31);
    let top = |mode: i64| if mode == 2 || mode == 3 { 0x8A } else { 0 };
    // The line heights asked before a box's own: of the choices' rows, where the click is in their
    // columns; then the click's sound takes a result.
    let before_box = |x: i64, y: i64, mode: i64| {
        if !(0x130..=0x2D8).contains(&x) {
            0
        } else if y < top(mode) + 3 * height + 0x15E {
            1
        } else {
            3
        }
    };
    let click = match aim {
        Aim::Choice(wanted) => {
            let modes: Vec<i64> = (1..=4).filter(|m| CHOICES_BY_MODE[(*m - 1) as usize].contains(&wanted)).collect();
            let mode = cx.rng.choice(&modes);
            cx.st.write32(form + MODE, mode);
            // While a deal is made the choices are taken with the new deal on the table, mostly.
            if mode == 2 && cx.rng.random() < 0.9 {
                cx.st.write32(form + TABLE, 1);
            }
            // At war, with peace alone on the table, which the player asks about.
            if wanted == 0x3B && cx.rng.random() < 0.4 {
                peace_alone(cx, form, me, other)?;
            }
            let list = choices(cx, form, mode, Some(wanted))?;
            let total: i64 = list.iter().map(|c| c.1).sum();
            // The choices end at the ninth row under the other's words.
            let mut row = 9 - total;
            for (message, lines) in &list {
                if *message == wanted {
                    row += cx.rng.randrange_to(*lines);
                    break;
                }
                row += lines;
            }
            // Now and then a row above them.
            if edge.is_none() && cx.rng.random() < 0.05 {
                row = cx.rng.randrange_to(9);
            }
            cx.ctx.first_results = [vec![time], asked(9)].concat();
            let y = 0x15E + top(mode) + 3 * height + row * height + cx.rng.randrange_to(height);
            Click(cx.rng.randrange(0x130, 0x2D9), y)
        }
        Aim::List(side, gold) => {
            let side = if person { 1 } else { side };
            if cx.rng.random() < 0.9 {
                cx.st.write32(form + MODE, 2);
                cx.st.write32(form + TABLE, 1);
            }
            if gold {
                cx.st.write(form + EXPANDED + 7, &[1]);
            }
            // The other list's first row, now and then past the rows that shutting a category leaves.
            let rows_beside = list_rows(cx, form, 1 - side);
            let first_beside = cx.rng.choice(&[0, 0, rows_beside - 1, rows_beside, rows_beside + 2]).max(0);
            cx.st.write32(form + FIRST_ROWS[1 - side], first_beside);
            let rows = list_rows(cx, form, side);
            let (mut first, mut row) = (0, 0);
            if rows > 0 {
                row = cx.rng.randrange_to(rows);
                if gold {
                    // One of the rows of the gold's items, where it has any.
                    let mut at = 0;
                    for k in 0..7 {
                        if byte(cx, form + OPEN[side] + k) != 0 {
                            at += 1;
                            if byte(cx, form + EXPANDED + k) != 0 {
                                at += read32(cx.st, form + COUNTS[side] + 4 * k);
                            }
                        }
                    }
                    let golds = read32(cx.st, form + COUNTS[side] + 4 * 7);
                    if byte(cx, form + OPEN[side] + 7) != 0 && golds > 0 {
                        row = at + 1 + cx.rng.randrange_to(golds);
                    }
                }
                first = cx.rng.choice(&[0, 0, row.min(1), row.min(3)]).max(row - 20);
                // Now and then under the last row.
                if cx.rng.random() < 0.05 {
                    row = rows + cx.rng.randrange_to(2);
                }
            }
            cx.st.write32(form + FIRST_ROWS[side], first);
            cx.ctx.first_results = [vec![time], asked(1)].concat();
            let x = if side == 1 { cx.rng.randrange(0x319, 0x3DF) } else { cx.rng.randrange(0x2C, 0xF2) };
            let y = 0xE4 + (row - first) * height + cx.rng.randrange_to(height);
            Click(x, y.min(0x266))
        }
        Aim::Box(id) => {
            let r = BOX_RECTS[id];
            // On the screen: the advisor's box ends past its right edge.
            let (x, y) = ((r[0] + cx.rng.randrange_to(r[2])).min(0x3FF), r[1] + cx.rng.randrange_to(r[3]));
            let mode = match id {
                // The table's boxes are of a deal being made, mostly.
                0..=2 => cx.rng.choice(&[2, 2, 2, 2, 1, 3]),
                7 => cx.rng.choice(&[2, 3, 3, 3, 1, 4]),
                _ => read32(cx.st, form + MODE),
            };
            cx.st.write32(form + MODE, mode);
            if id == 0 && cx.rng.random() < 0.7 {
                cx.st.write32(form + TABLE, 1);
            }
            if id == 7 && mode == 3 && cx.rng.random() < 0.7 {
                cx.st.write32(form + OUTCOME, 0);
            }
            cx.ctx.first_results = [vec![time], asked(before_box(x, y, mode) + 2)].concat();
            Click(x, y)
        }
        Aim::Offer(side) => {
            // An offer on the table of a deal being made: the other's on its left half, the player's on
            // its right.
            cx.st.write32(form + MODE, 2);
            cx.st.write32(form + TABLE, 1);
            let n = offers[side].len() as i64;
            let first = if n > 0 { cx.rng.randrange_to(n.min(3)) } else { 0 };
            cx.st.write32(form + OFFERS_FIRST[side], first);
            // The rows shown, or now and then one past the offers.
            let shown = (0x50 / height).min(n - first).max(1);
            // The first row half the time, where a treaty offered is.
            let any = cx.rng.randrange_to(shown);
            let row = if cx.rng.random() < 0.1 { shown } else { cx.rng.choice(&[0, any]) };
            let x = if side == 0 { cx.rng.randrange(0x13C, 0x206) } else { cx.rng.randrange(0x206, 0x2CF) };
            let y = (0x1CC + row * height + cx.rng.randrange_to(height)).min(0x21C);
            cx.ctx.first_results = [vec![time], asked(before_box(x, y, 2) + 2)].concat();
            Click(x, y)
        }
        Aim::Deal => {
            cx.st.write32(form + MODE, 2);
            cx.st.write32(form + TABLE, 2);
            if !person && cx.rng.random() < 0.3 {
                cx.st.write(form + MEETING, &[1]);
            }
            let total: i64 = deal_rows.iter().sum();
            let first = if total > 0 { cx.rng.randrange_to(total.min(3)) } else { 0 };
            cx.st.write32(form + DEALS_FIRST, first);
            let shown = (0x50 / height).min(total - first).max(1);
            let row = if cx.rng.random() < 0.1 { shown } else { cx.rng.randrange_to(shown) };
            let x = cx.rng.randrange(0x13C, 0x2CF);
            let y = (0x1CC + row * height + cx.rng.randrange_to(height)).min(0x21C);
            cx.ctx.first_results = [vec![time], asked(before_box(x, y, 2) + 2)].concat();
            Click(x, y)
        }
        Aim::Face => {
            let x = 0x31C + cx.rng.randrange(-2, face_width + 2);
            let y = 0x280 - 3 * face_height + cx.rng.randrange(-4, 3 * face_height + 8);
            cx.ctx.first_results = [vec![time], asked(1)].concat();
            Click(x, y)
        }
        Aim::Anywhere => Click(cx.rng.randrange_to(0x400), cx.rng.randrange_to(0x300)),
    };
    cx.ctx.set(click);
    Ok(form)
}

/// The two at war, and peace alone on the table, offered by both.
fn peace_alone(cx: &mut Cx, form: i64, me: i64, other: i64) -> R<()> {
    let players = cx.places["players"];
    for (a, b) in [(me, other), (other, me)] {
        cx.st.write(players + cq::PLAYER_SIZE * a + PLAYER_AT_WAR + b, &[1]);
    }
    let item_vtable = table(cx, &[(0, "thiscall1")])?;
    for side in 0..2 {
        let (head, tail, _) = deal_nodes(cx, item_vtable, &[(0, 0, 0)])?;
        cx.st.write(form + OFFERS[side] + 0x10 * other + 4, &words(&[1, head, tail]));
    }
    let items = read32(cx.st, form + ITEMS);
    cx.st.write(items + 4, &[1, 1, 1, 1]);
    cx.st.write(items + 8, &d(3));
    // Every other offer the table had is back in its list.
    for k in 0..11i64 {
        let at = read32(cx.st, form + ITEMS + 4 * k);
        let (mut ours, mut theirs) = (0, 0);
        for j in 0..diplomacy_screen::ITEM_COUNTS[k as usize].min(6) {
            let flags = read(cx, at + 12 * j + 4, 4);
            if !(k == 0 && j == 0) {
                cx.st.write(at + 12 * j + 8, &d(0));
                ours += i64::from(flags[0] != 0);
                theirs += i64::from(flags[2] != 0);
            }
        }
        cx.st.write32(form + COUNTS[1] + 4 * k, ours);
        cx.st.write32(form + COUNTS[0] + 4 * k, theirs);
    }
    Ok(())
}

fn side(cx: &mut Cx) -> (Pair, usize) {
    let pair = cx.ctx.get::<Pair>().expect("a diplomacy-click-player before it").clone();
    let side = cx.ctx.get::<Side>().expect("a diplomacy-click-player before it").0;
    (pair, side)
}

fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    match base {
        "diplomacy-click-form" => int(form(cx, edge, false)?),
        "diplomacy-click-x" => int(cx.ctx.get::<Click>().expect("a diplomacy-click-form before it").0),
        "diplomacy-click-y" => int(cx.ctx.get::<Click>().expect("a diplomacy-click-form before it").1),
        "diplomacy-click-player" => {
            form(cx, None, true)?;
            let side = edge_or_randrange(cx, edge, 2);
            cx.ctx.set(Side(side));
            let pair = cx.ctx.get::<Pair>().unwrap().clone();
            int(cx.places["players"] + cq::PLAYER_SIZE * pair.players[side])
        }
        "diplomacy-click-partner" => {
            let (pair, side) = side(cx);
            int(pair.players[1 - side])
        }
        "diplomacy-click-offer" => {
            // An offer of the player's to the partner, mostly one its hotseat deal holds.
            let (pair, side) = side(cx);
            let held = &pair.hotseat[side];
            let offer = if !held.is_empty() && cx.rng.random() < 0.8 {
                cx.rng.choice(held)
            } else {
                let kind = cx.rng.randrange_to(11);
                (kind, cx.rng.choice(&[0, 1, 2]) % diplomacy_screen::ITEM_COUNTS[kind as usize], cx.rng.choice(&[0, 10, 1000]))
            };
            cx.ctx.set(offer);
            int(offer.0)
        }
        "diplomacy-click-offer-item" => int(cx.ctx.get::<Item>().expect("a diplomacy-click-offer before it").1),
        "diplomacy-click-offer-amount" => int(cx.ctx.get::<Item>().expect("a diplomacy-click-offer before it").2),
        "diplomacy-click-deal-node" => {
            // A node of the player's deals with the partner, or none.
            let (pair, side) = side(cx);
            let nodes = &pair.deal_nodes[side];
            if edge == Some(0) || nodes.is_empty() || cx.rng.random() < 0.1 {
                return int(0);
            }
            int(cx.rng.choice(nodes))
        }
        "diplomacy-click-network" => {
            // The network object, whose count of connections (0x2060) decides that a message goes out to the
            // host, with the players' records of the machines: each a player's id, or none, and its
            // connection, the dword before the record, or none.
            let at = cx.places["mp_object"];
            cx.st.write(at + 0x2060, &d(cx.rng.randrange_to(5)));
            cx.st.write(at + 0x20, &d(cx.rng.randrange_to(3)));
            let records = cx.places["mp_player_records"];
            for slot in 1..9 {
                let record = records + MP_RECORD_SIZE * slot;
                let connection = cx.rng.choice(&[0, 0, 0x1234_5678]);
                cx.st.write32(record - 4, connection);
                cx.st.write32(record + MP_RECORD_PLAYER, cx.rng.choice(&[-1 & M32, 1, 2, 3]));
            }
            int(at)
        }
        "diplomacy-click-civ" => int(cx.rng.randrange(1, cq::PLAYERS)),
        "diplomacy-click-sprite" => {
            // A sprite as its cut leaves it: its size before and after, and where it draws from.
            let size = [cx.rng.randrange(1, 257), cx.rng.randrange(1, 257)];
            int(place_bytes(cx, &words(&[cx.places["sprite_vtable"], 0, 0, 0, size[0], size[1], size[0], size[1], 0, 0, 0]))?)
        }
        "diplomacy-click-game" => {
            // The game, a hotseat one or not.
            let game = cx.places["game"];
            cx.st.write(game + GAME_OFFLINE_MP, &[cx.rng.randrange_to(2) as u8]);
            int(game)
        }
        _ => panic!("diplomacy_click: no kind {base}"),
    }
}

pub fn module() -> Module {
    let guests = ["thiscall0", "thiscall1", "thiscall3", "window_run"];
    let kinds = vec![
        kind("diplomacy-click-form", (CHOICE_COUNT + 16) as i64, &guests).wide(),
        KindDecl::new("diplomacy-click-x", 1),
        KindDecl::new("diplomacy-click-y", 1),
        kind("diplomacy-click-player", 2, &guests).wide(),
        KindDecl::new("diplomacy-click-partner", 1),
        KindDecl::new("diplomacy-click-offer", 1),
        KindDecl::new("diplomacy-click-offer-item", 1),
        KindDecl::new("diplomacy-click-offer-amount", 1),
        KindDecl::new("diplomacy-click-deal-node", 1),
        KindDecl::new("diplomacy-click-network", 1),
        KindDecl::new("diplomacy-click-civ", 1),
        KindDecl::new("diplomacy-click-sprite", 1),
        KindDecl::new("diplomacy-click-game", 1),
    ];
    let mut m = common::module("diplomacy_click", kinds, |cx, k: &Kind, edge| {
        begin(cx, k);
        value(cx, k.base, edge)
    });
    m.reached_args = reached_args();
    m
}

fn signed(v: i64) -> i64 {
    v as u32 as i32 as i64
}

/// The arguments that real games reach and the golden master's sessions don't pass, each with what
/// passes it.
fn reached_args() -> Vec<ReachedArg> {
    const CLICK: &str = "window_route_left_up (0x00608b20) passes on the mouse's place on the 1024 by 768 screen, anywhere in the window that held the button, which the form fills, through window_left_up (0x00605a30) to slot 0x74";
    const PARTNER: &str = "its calls (0x0050ab7e, 0x0050abbb, 0x0050b1ac, 0x0050b313, 0x0050b341, 0x0050b39d, 0x0050b3da, all in 0x00507600) pass the screen's other party (its 0xe98) or the main screen's player (0x0051cac0), each a civilization's slot, 1 to 31, as g:screen_player's limit has the one and the screen's opening (0x00505f40), which leaves where the player chosen is the barbarians, the other";
    const NODE: &str = "its calls in 0x00507600 (0x0050ab7e, 0x0050abbb, 0x0050b39d, 0x0050b3da; 0x0050b1ac) pass what the call before returned, as often as the deal's head counts items, with no test between them: none once a list ends before its count, which the function tests for itself (0x0051ca04, 0x0051ca35)";
    const OFFER: &str = "its calls copy an item of a deal in force to a list of offers (0x0050b150 in the diplomacy screen's handler; 0x0043b3cd, 0x0043b44e, 0x00447ecf and 0x00447f56 of deals that end), which a deal's making keeps only of the kinds that last (diplomacy.cpp's item_lasts: 0, 1, 2, 5, 6 and 7): a treaty, a civilization, a resource of the scenario's or gold a turn, and its amount, gold's, which nothing bounds";
    let row = |function, input, test, why| ReachedArg { function, input, test, why };
    vec![
        row("diplomacy_form_handle_left_click", "s0", |v| (0..1024).contains(&signed(v)), CLICK),
        row("diplomacy_form_handle_left_click", "s1", |v| (0..768).contains(&signed(v)), CLICK),
        row("player_first_deal_node", "s0", |v| (1..32).contains(&v), PARTNER),
        row("player_next_deal_node", "s0", |v| (1..32).contains(&v), PARTNER),
        row("player_remove_deal_node", "s0", |v| (1..32).contains(&v), PARTNER),
        row("player_next_deal_node", "s1", |v| v == 0, NODE),
        row("player_remove_deal_node", "s1", |v| v == 0, NODE),
        row("triple_node_construct", "s0", |v| [0, 1, 2, 5, 6, 7].contains(&v), OFFER),
        row("triple_node_construct", "s1", |v| signed(v) >= 0, OFFER),
        row("triple_node_construct", "s2", |v| signed(v) >= 0, OFFER),
        row(
            "player_unit_value",
            "s0",
            |v| v == 0,
            "its calls pass a unit's id: that of an offer of the units' category (0x004412e5, 0x00441306, 0x004417d9, 0x004417e6 in player_consider_trade, the offer's item) or a unit's own (0x0043d2bb, 0x0043d2ca: its 0x20), and the first unit made has id 0, one past the last of -1 that the list's reset leaves (0x0056bc60; id_list.cpp's insert)",
        ),
    ]
}
