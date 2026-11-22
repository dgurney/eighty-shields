//! The diplomacy screen's drawing and its answer to the mouse (civ3/ui/diplomacy_draw.cpp,
//! diplomacy_table.cpp, diplomacy_mouse.cpp).
//!
//! - diplomacy-shown: the screen (diplomacy_screen's diplomacy-form) as it is while it shows: its
//!   drawing's slot (0x58) and its surface's jgl surface (whose slot 0xc0 gives its colour), or none
//!   yet; what the mouse was over at its last move (a choice's row, the table's rows, a box, an
//!   expression) and the first rows shown of the table; the advisor's words and their shade; what the
//!   other says and the moods' names; the player's choices, messages of the player's with the lines
//!   each takes, nine lines at most; its 16 boxes, as its start-up makes them; the game's turn; the
//!   two parties' deals in force, on each one's list a head for each deal (its items' count and the
//!   turn it binds until) and then its items; and jgl, whose IsRGB565 answers 0.
//! - diplomacy-text: the text an item's words are added to: empty, or the turns a deal binds for.
//! - diplomacy-item-kind, diplomacy-item-id: a deal's item: its kind, one of the 11 categories, and one
//!   of the items the screen's list of that kind holds (gold's two; a player for an alliance, an
//!   embargo and a contact).
//! - diplomacy-colours: a player with its colours, whose palette gives an entry's three bytes.
//! - diplomacy-mouse-x, diplomacy-mouse-y: where the mouse is: over a list of what can be traded, the
//!   player's choices, the table, a box, the expressions, or elsewhere; and for the mouse's move what
//!   earlier code left where its frame has the locals it reads unset (docs/re/departures.md, "The
//!   diplomacy screen's feedback over its lists").

use civ3_gen::args::{Kind, Val};
use civ3_gen::harness::ESP0;
use civ3_gen::state::{Placed, Sparse};
use civ3_gen::templates::ESP_SHIFT;
use civ3_gen_checks::invariants;
use civ3_gen_controls::ui_parts::begin;
use civ3_gen_core::registry::{KindDecl, Module};
use civ3_gen_engine::common::{self, *};
use civ3_gen_stubs::answers;
use civ3_gen_stubs::guest::{g, l, Guest};
use civ3_gen_stubs::tables::Contribution;
use civ3_gen_units::{place as place_bytes, place_sparse, read32};
use civ3_gen_world::cx::Cx;

use crate::diplomacy_screen;
use crate::ui::snapshot;

const OTHER: i64 = 0xE98;
const OUTCOME: i64 = 0xEAC;
const MODE: i64 = 0xED8;
const HOVERED_CHOICE: i64 = 0xEB0;
const HOVERED_OFFERS: [i64; 2] = [0xEBC, 0xEC0];
const FIRST_OFFERS: [i64; 2] = [0xECC, 0xED0];
const FIRST_DEAL: i64 = 0xED4;
const ADVICE_SHADE: i64 = 0xEE0;
const ADVICE_FADES: i64 = 0xEE8;
const HOVERED_BOX: i64 = 0xEF8;
const BOOK_CURSOR: i64 = 0xF7C;
const CHOICES: i64 = 0x1380;
const THEIR_MESSAGE: i64 = 0x1390;
const MOODS: i64 = 0x13CC;
const BOXES: i64 = 0x13E0;
const EXPRESSION: i64 = 0x2068;
const SURFACE_JGL: i64 = 0x278;
const DRAW_SLOT: i64 = 0x58;
const ADVISOR_WORDS: i64 = 4;
const PLAYER_COLOUR: i64 = 0x10F8;
const PLAYER_DEALS: i64 = 0x161C;
const GAME_TURN: i64 = 0x54;
const PALETTES: i64 = 32;
const KINDS: i64 = 11;
// The items of each kind that the screen's lists hold here (diplomacy_screen's form: six of each
// at most), and gold's two.
const ITEMS: [i64; 11] = [3, 6, 6, 2, 6, 6, 6, 2, 6, 6, 6];
// The boxes by id, as the screen's start-up makes them (diplomacy_form_init): x, y, width, height.
const BOX_RECTS: [[i64; 4]; 16] = [
    [0x16E, 0x2D1, 0x61, 0x18],
    [0x1CF, 0x2D1, 0x61, 0x18],
    [0x230, 0x2D1, 0x61, 0x18],
    [0x2E7, 0x236, 0x1A, 0x18],
    [0x2E7, 0x24E, 0x1A, 0x18],
    [0x105, 0x236, 0x1A, 0x18],
    [0x105, 0x24E, 0x1A, 0x18],
    [0x13C, 0x1CC, 0x192, 0x50],
    [0x119, 0x1DC, 0x1A, 0x18],
    [0x119, 0x1F4, 0x1A, 0x18],
    [0x2D6, 0x1DC, 0x1A, 0x18],
    [0x2D6, 0x1F4, 0x1A, 0x18],
    [0x352, 0, 0xB6, 0x6B],
    [0x32F, 0x6C, 0xC1, 0x5C],
    [0x220, 0x294, 0x55, 0x18],
    [0x27A, 0x294, 0x55, 0x18],
];
// What the player can say (C3X's DM_USER_ACCEPT to DM_USER_EXIT).
const OUR_MESSAGES: (i64, i64) = (0x35, 0x4D);
// What the AI says (0 to 0x34).
const THEIR_MESSAGES: i64 = 0x35;
const MOOD_NAMES: [&[u8]; 5] = [b"Gracious\0", b"Polite\0", b"Cautious\0", b"Annoyed\0", b"Furious\0"];
// The mouse's move's locals that its lists' search sets, below its entry's esp: the category, the
// list's side and whether the Civilopedia has an entry.
const STALE_CATEGORY: i64 = 0x28;
const STALE_SIDE: i64 = 0x20;
const STALE_ENTRY: i64 = 0x2D;

/// The kind drawn, for diplomacy-item-id.
struct ItemKind(i64);
#[derive(Clone, Copy)]
struct ItemId(i64);

/// The names an item of a list of records or objects has, which its name copies: a resource's, a tech's,
/// a city's, or a unit's own (or none), its type's and its nation's.
fn item_names(cx: &mut Cx, kind: i64, id: i64) {
    let word = |cx: &mut Cx, a: i64| cx.st.read_word32(a);
    let base = |cx: &mut Cx, global: &str| cx.places.get(global).copied().and_then(|g| cx.st.read_word32(g));
    // An object of an id list (IdList::object), where the world has one.
    let object = |cx: &mut Cx, list: &str| -> Option<i64> {
        let at = cx.places[list];
        let slots = word(cx, at + 4).filter(|s| *s != 0)?;
        if id > word(cx, at + 0x10)? {
            return None;
        }
        word(cx, slots + 8 * id + 4).filter(|i| *i != 0).map(|i| i - 0x1C)
    };
    match kind {
        5 | 6 => {
            if let Some(r) = base(cx, "scenario_goods") {
                cx.st.write(r + 0x5C * id + 4, b"Iron\0");
            }
        }
        8 => {
            if let Some(t) = base(cx, "scenario_techs") {
                cx.st.write(t + 0x74 * id + 4, b"Writing\0");
            }
        }
        9 => {
            if let Some(city) = object(cx, "city_list") {
                cx.st.write(city + 0x1E0, b"Thebes\0");
            }
        }
        _ => {
            if let Some(unit) = object(cx, "unit_list") {
                let own: &[u8] = cx.rng.choice(&[&b"\0"[..], &b"Hannibal\0"[..]]);
                cx.st.write(unit + 0x74, own);
                if let (Some(types), Some(t)) = (base(cx, "scenario_unit_types"), word(cx, unit + 0x40)) {
                    cx.st.write(types + 0x138 * t + 8, b"Warrior\0");
                }
                // Its race, which the world's units lack: one of the world's civilizations, as a unit's owner's
                // (unit.h, 0x38).
                let race = match word(cx, unit + 0x38) {
                    Some(r) => r,
                    None => {
                        let n = base(cx, "scenario_civilization_count").map_or(1, |n| n.max(1));
                        let r = cx.rng.randrange_to(n);
                        cx.st.write32(unit + 0x38, r);
                        r
                    }
                };
                if let Some(civs) = base(cx, "scenario_civilizations") {
                    cx.st.write(civs + 0x974 * race + 0x9C, b"Rome\0");
                }
            }
        }
    }
}
/// Where the pointer is, for diplomacy-mouse-y.
struct Pointer(i64);

/// A palette's entry (jgl's palette's slot 0x20, with the entry's index): its three bytes, which the
/// object holds a pointer to here.
fn callbacks() -> Vec<(String, Guest)> {
    vec![(
        "palette_entry".to_owned(),
        g(1, l(&["mov eax, dword ptr [ecx+4]", "ret 4"])).this().returns(answers::pointer("the entry's three bytes", false)),
    )]
}

/// jgl, whose IsRGB565 (slot 0xb4) answers 0, as every jgl surface is RGB555
/// (jgl/include/jgl/surface.h, SurfaceFormat).
fn jgl(cx: &mut Cx) -> R<()> {
    let slots = table(cx, &[(0xB4, "jgl_is_rgb565")])?;
    let object = place_bytes(cx, &d(slots))?;
    cx.st.write(cx.places["jgl"], &d(object));
    Ok(())
}

/// A list's nodes (0x18 bytes: a deleting destructor, three words, the next and the previous): the
/// list's count, first and last.
fn chain(cx: &mut Cx, items: &[[i64; 3]]) -> R<[i64; 3]> {
    let vtable = table(cx, &[(0, "thiscall1")])?;
    let mut places = Vec::with_capacity(items.len());
    for _ in items {
        places.push(place(cx, 0x18)?);
    }
    for (k, item) in items.iter().enumerate() {
        let next = places.get(k + 1).copied().unwrap_or(0);
        let prev = if k != 0 { places[k - 1] } else { 0 };
        cx.st.write(places[k], &words(&[vtable, item[0], item[1], item[2], next, prev]));
    }
    Ok([items.len() as i64, places.first().copied().unwrap_or(0), places.last().copied().unwrap_or(0)])
}

/// One of a kind's items that the screen's lists hold.
fn item_of(cx: &mut Cx, kind: i64) -> i64 {
    cx.rng.randrange_to(ITEMS[kind as usize])
}

/// A deal's item: a kind, one of its items, and an amount (gold's).
fn deal_item(cx: &mut Cx) -> [i64; 3] {
    let kind = cx.rng.randrange_to(KINDS);
    [kind, item_of(cx, kind), cx.rng.choice(&[0, 10, 250])]
}

fn shown(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let at = diplomacy_screen::form(cx, edge)?;
    shown_at(cx, edge, at)
}

/// The shown screen's parts of the form at `at`.
fn shown_at(cx: &mut Cx, edge: Option<usize>, at: i64) -> R<i64> {
    let me = cx.ctx.screen_player.expect("a diplomacy-shown needs a trader-screen before it");
    let other = read32(cx.st, at + OTHER);
    let vtable = read32(cx.st, at);
    cx.st.write32(vtable + DRAW_SLOT, entry(cx, "thiscall0"));
    // Its surface's jgl surface, which gives the colour the screen is cleared to, or none yet.
    let jgl_surface = if cx.rng.random() < 0.8 {
        let slots = table(cx, &[(0xC0, "surface_color_key")])?;
        place_bytes(cx, &d(slots))?
    } else {
        0
    };
    cx.st.write32(at + SURFACE_JGL, jgl_surface);
    jgl(cx)?;
    // Trading more often than the other modes, as most of what the screen draws and the mouse
    // finds is the trade's.
    if edge.is_none() && cx.rng.random() < 0.5 {
        cx.st.write32(at + MODE, 2);
    }
    // What came of the talk: nothing yet, or one of the handler's five (0x0050700c to 0x0050704b),
    // the third a deal made, whose table says what was given.
    cx.st.write32(at + OUTCOME, cx.rng.choice(&[0, 0, 1, 2, 3, 3, 4, 5]));
    // What the mouse was over, as its last move left it.
    cx.st.write32(at + HOVERED_CHOICE, cx.rng.choice(&[-1, -1, 0, 5, 7, 8]));
    for field in HOVERED_OFFERS {
        cx.st.write32(at + field, cx.rng.choice(&[-1, -1, 0, 1, 2]));
    }
    for field in FIRST_OFFERS {
        cx.st.write32(at + field, cx.rng.choice(&[0, 0, 0, 1]));
    }
    cx.st.write32(at + FIRST_DEAL, cx.rng.choice(&[0, 0, 0, 1, 2]));
    let hovered_box = match cx.rng.randrange_to(3) {
        0 => cx.rng.randrange_to(16),
        _ => -1,
    };
    cx.st.write32(at + HOVERED_BOX, hovered_box);
    cx.st.write(at + BOOK_CURSOR, &[cx.rng.randrange_to(2) as u8]);
    cx.st.write32(at + EXPRESSION, cx.rng.randrange_to(3));
    cx.st.write32(at + EXPRESSION + 4, cx.rng.choice(&[-1, -1, 0, 1, 2]));
    // The advisor's words, and their shade while they fade in.
    cx.st.write32(at + ADVICE_SHADE, cx.rng.choice(&[0, 0x40, 0xFF]));
    cx.st.write(at + ADVICE_FADES, &[cx.rng.randrange_to(2) as u8]);
    let words_at = cx.places["advisor_words"] + ADVISOR_WORDS;
    let advice: &[u8] = cx.rng.choice(&[&b"\0"[..], &b"They are stronger than we are.\0"[..]]);
    cx.st.write(words_at, advice);
    // What the other says, and the moods' names.
    cx.st.write(at + THEIR_MESSAGE, &words(&[cx.rng.randrange_to(THEIR_MESSAGES), cx.rng.choice(&[0, 1, 2])]));
    let mut moods = Vec::with_capacity(MOOD_NAMES.len());
    for name in MOOD_NAMES {
        moods.push(place_bytes(cx, name)?);
    }
    cx.st.write(at + MOODS, &words(&moods));
    // The player's choices, nine lines at most, as the screen's reset gives them by its mode: some of
    // the player's messages, then what leaves the trade (0x3e), or war (0x4c) now and then and the
    // talk's end (0x4d); none in no mode.
    let mode = read32(cx.st, at + MODE);
    let mut messages = Vec::new();
    if (1..=4).contains(&mode) {
        for _ in 0..cx.rng.randrange_to(4) {
            messages.push(cx.rng.randrange(OUR_MESSAGES.0, OUR_MESSAGES.1 - 1));
        }
        if mode == 2 {
            messages.push(0x3E);
        } else {
            if cx.rng.random() < 0.4 {
                messages.push(0x4C);
            }
            messages.push(0x4D);
        }
    }
    let mut left = 9;
    let mut choices = Vec::new();
    for message in messages {
        let lines = cx.rng.choice(&[1, 1, 2]).min(left);
        left -= lines;
        choices.push([message, cx.rng.choice(&[0, 0, 3]), lines]);
    }
    let list = chain(cx, &choices)?;
    cx.st.write(at + CHOICES + 4, &words(&list));
    // The boxes.
    let entry_vtable = cx.places["region_entry_vtable"];
    let mut entries = Sparse::new(0x20 * BOX_RECTS.len());
    for (k, [x, y, w, h]) in BOX_RECTS.iter().enumerate() {
        entries.put(0x20 * k, &words(&[entry_vtable, *x, *y, x + w, y + h, 0, k as i64, 0]));
    }
    let entries_at = place_sparse(cx, &entries)?;
    let mut boxes = Sparse::new(0x60);
    boxes.put(0, &d(cx.places["region_map_vtable"]));
    boxes.put(0x50, &words(&[entries_at, 20, BOX_RECTS.len() as i64]));
    cx.st.write_sparse(at + BOXES, &boxes);
    // The game's turn, where the world leaves it unset.
    let game = cx.places["game"];
    let turn = match snapshot(cx).read(cx.st, game + GAME_TURN, 4) {
        Some(b) => i32::from_le_bytes(b.try_into().unwrap()) as i64,
        None => {
            let turn = cx.rng.choice(&[0, 5, 100]);
            cx.st.write32(game + GAME_TURN, turn);
            turn
        }
    };
    // The two parties' deals in force: of each deal a head on both lists (its items' count, and the
    // turn it binds until) and its items, some bound yet and some not.
    let deals = cx.rng.choice(&[0, 0, 1, 2, 3]);
    let (mut theirs, mut ours) = (Vec::new(), Vec::new());
    for _ in 0..deals {
        let until = turn + cx.rng.choice(&[-1, 0, 3, 20, 40]);
        for side in [&mut theirs, &mut ours] {
            let count = cx.rng.choice(&[0, 1, 1, 2, 3]);
            side.push([0, count, until]);
            for _ in 0..count {
                side.push(deal_item(cx));
            }
        }
    }
    let players = cx.places["players"];
    for (holder, with, nodes) in [(other, me, &theirs), (me, other, &ours)] {
        let list = chain(cx, nodes)?;
        cx.st.write(players + invariants::PLAYER_SIZE * holder + PLAYER_DEALS + 0x10 * with + 4, &words(&list));
    }
    Ok(at)
}

fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    match base {
        "diplomacy-shown" => int(shown(cx, edge)?),
        // The shown screen as the global it is (diplomacy_form), which a network game's received messages
        // draw: its bytes written here, so that the shown parts go over them.
        "diplomacy-shown-global" => {
            let at = cx.places["diplomacy_form"];
            let data = diplomacy_screen::form_data(cx, edge, at)?;
            cx.st.write_sparse(at, &data);
            shown_at(cx, edge, at)?;
            return Ok(Val::Bytes(civ3_gen::state::Sparse::new(0)));
        }
        "diplomacy-text" => {
            let text: &[u8] = cx.rng.choice(&[&b"\0"[..], &b"(12) \0"[..]]);
            let a = place(cx, 0x100)?;
            cx.st.write(a, text);
            int(a)
        }
        // The item's label, its first word: -1 in the lists of the resources, the techs, the cities and the
        // units (diplomacy_form_load_tables and the art's load, 0x00504d47, set them so), else the name of
        // its line in Text\diplomacy.txt that the art's load reads.
        "diplomacy-item-label" => {
            let kind = cx.ctx.get::<ItemKind>().expect("a diplomacy-item-label needs a diplomacy-item-kind before it").0;
            if matches!(kind, 5 | 6 | 8 | 9 | 10) {
                if cx.ctx.function == "diplomacy_form_print_tradable_item_name" {
                    let id = cx.ctx.get::<ItemId>().expect("an item's label needs its id before it").0;
                    item_names(cx, kind, id);
                }
                return int(civ3_gen::state::M32);
            }
            let name: &[u8] = cx.rng.choice(&[&b"Peace Treaty\0"[..], &b"Alliance\0"[..], &b"World Map\0"[..], &b"\0"[..]]);
            int(place_bytes(cx, name)?)
        }
        "diplomacy-item-kind" => {
            let kind = edge_or_randrange(cx, edge, KINDS) as i64;
            cx.ctx.set(ItemKind(kind));
            int(kind)
        }
        "diplomacy-item-id" => {
            let kind = cx.ctx.get::<ItemKind>().expect("a diplomacy-item-id needs a diplomacy-item-kind before it").0;
            let mut id = match edge {
                Some(e) => e as i64 % ITEMS[kind as usize],
                None => item_of(cx, kind),
            };
            // The name reads a resource's or a tech's record by its id: the lists hold one item per record
            // (diplomacy_form_load_tables), so an id of the world's.
            if cx.ctx.function == "diplomacy_form_print_tradable_item_name" && matches!(kind, 5 | 6 | 8) {
                let count = if kind == 8 { "scenario_tech_count" } else { "scenario_good_count" };
                let n = cx.st.read_word32(cx.places[count]).unwrap_or(1).max(1);
                id %= n;
            }
            cx.ctx.set(ItemId(id));
            int(id)
        }
        "diplomacy-colours" => {
            // The colours' palettes: each its jgl palette at 4, whose slot 0x20 gives an entry.
            let slots = table(cx, &[(0x20, "palette_entry")])?;
            let mut palettes = Vec::with_capacity(PALETTES as usize);
            for _ in 0..PALETTES {
                let rgb: Vec<u8> = (0..3).map(|_| cx.rng.choice(&[0, 1, 0x7F, 0x80, 0xFF])).collect();
                let entry = place_bytes(cx, &rgb)?;
                let jgl_palette = place_bytes(cx, &words(&[slots, entry]))?;
                palettes.push(place_bytes(cx, &words(&[0, jgl_palette]))?);
            }
            cx.st.write(cx.places["player_palettes"], &words(&palettes));
            jgl(cx)?;
            let mut player = Sparse::new(invariants::PLAYER_SIZE as usize);
            let colour = edge_or_randrange(cx, edge, PALETTES) as i64;
            player.put(PLAYER_COLOUR as usize, &d(colour));
            let at = place_sparse(cx, &player)?;
            if colour == PALETTES - 1 {
                reached_bytes(cx, at + PLAYER_COLOUR, Placed("last-colour"), 4);
            }
            int(at)
        }
        "diplomacy-mouse-x" => {
            let (x, y) = match edge_or_randrange(cx, edge, 8) {
                // A list of what can be traded: ours, or theirs.
                0 => (0x320, 0xE4 + cx.rng.randrange_to(0x140)),
                1 => (0x30, 0xE4 + cx.rng.randrange_to(0x140)),
                // The player's choices.
                2 => (0x140, cx.rng.randrange(0x15E, 0x300)),
                // The table: their offers, both sides', ours.
                3 => (cx.rng.choice(&[0x140, 0x205, 0x2C0]), cx.rng.randrange(0x1CC, 0x21D)),
                // A box.
                4 | 5 => {
                    let [x, y, _, _] = cx.rng.choice(&BOX_RECTS);
                    (x + 2, y + 2)
                }
                // The expressions.
                6 => (0x31C + cx.rng.choice(&[0, 5, 19, 20]), cx.rng.randrange(0x240, 0x288)),
                _ => cx.rng.choice(&[(0, 0), (0x400, 0x300), (0x319, 0x2A0), (0x12F, 0x1F0)]),
            };
            cx.ctx.set(Pointer(y));
            // What the stack holds where the move's frame has the locals its lists' search sets,
            // which the original reads though the search did not run: a category or none, a side,
            // and the entry's flag.
            let category = cx.rng.choice(&[0, 3, 5, 10, 11, -1]);
            cx.st.write(ESP0 - ESP_SHIFT - STALE_CATEGORY, &d(category));
            cx.st.write(ESP0 - ESP_SHIFT - STALE_SIDE, &d(cx.rng.choice(&[1, 2])));
            cx.st.write(ESP0 - ESP_SHIFT - STALE_ENTRY, &[cx.rng.randrange_to(2) as u8]);
            int(x)
        }
        "diplomacy-mouse-y" => int(cx.ctx.get::<Pointer>().expect("a diplomacy-mouse-y needs a diplomacy-mouse-x before it").0),
        _ => panic!("diplomacy_draw: no kind {base}"),
    }
}

pub fn module() -> Module {
    let kinds = vec![
        kind("diplomacy-shown", 5, &["thiscall0", "thiscall1", "thiscall3", "surface_color_key", "jgl_is_rgb565"]).wide(),
        kind("diplomacy-shown-global", 5, &["thiscall0", "thiscall1", "thiscall3", "surface_color_key", "jgl_is_rgb565", "art_size"]).wide(),
        KindDecl::new("diplomacy-text", 1),
        KindDecl::new("diplomacy-item-kind", KINDS),
        KindDecl::new("diplomacy-item-id", 6),
        KindDecl::new("diplomacy-item-label", 1),
        kind("diplomacy-colours", 4, &["palette_entry", "jgl_is_rgb565"]).wide(),
        KindDecl::new("diplomacy-mouse-x", 8),
        KindDecl::new("diplomacy-mouse-y", 1),
    ];
    let mut m = common::module("diplomacy_draw", kinds, |cx, k: &Kind, edge| {
        begin(cx, k);
        value(cx, k.base, edge)
    });
    m.stubs = Some(|| Contribution { module: "ui.diplomacy_draw", callbacks: callbacks(), ..Contribution::default() });
    m
}
