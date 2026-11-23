//! The advisors' screens (civ3/ui/advisors.cpp).
//!
//! - advisor-form: an advisor's form: its vtable's refresh (0x124) and slot 0x170 (which advisor it
//!   is, what the queue gives), its buttons' (show at 4 with 0, hide at 8, refresh at 0x124) at the
//!   places the screens read them, the bytes they test, the player the military advisor shows, and
//!   the foreign advisor's players and check boxes;
//! - advisor-words: what the advisors say (AdvisorWords): the foreign advisor's next word's kind on
//!   the diplomacy screen (one edge each), its words and counts;
//! - hotseat-humans: the game's human players of a hotseat or network game: every player in it,
//!   now and then with no resource traded yet;
//! - building-names: the scenario's buildings' names, NUL within their 32 bytes, as their reader leaves them;
//! - foreign-leader: a leader of those the foreign advisor's form compares, past the first, that is in
//!   the game and that the player has met, as its callers pass one (the pointer over it, the first spoken
//!   to), or -1 for one that rand picks;
//! - resource-index: a resource of the scenario's (GOOD records of the three types: bonus, luxury and
//!   strategic), by index;
//! - text-room: a text that a callee appends to, as its callers' buffers hold one: empty or a few words,
//!   with room for what is added (0x100 bytes);
//! - advisors-names: the advisors' form with its tabs' names (#ADVISORS) and the advisors' moods
//!   (#ADVISOR_MOODS), as the labels give them;
//! - advisor-line: a line of the script, as a condition's line starts: an advisor's name and a mood in
//!   either order, in any case, with spaces after them, one of them or neither, then the line's text;
//! - quip-advisor: the advisor whose quip is drawn (0 to 5), as the quip's test calls it directly, with
//!   the city the quip saw last, which it reads from its frame before it sets it: none, or a city of
//!   the world (city_turn's trader-screen) that an earlier quip left there.

use civ3_gen::args::{Kind, Val};
use civ3_gen::harness::ESP0;
use civ3_gen::state::Sparse;
use civ3_gen::templates::ESP_SHIFT;
use civ3_gen_checks::invariants;
use civ3_gen_controls::ui_parts::begin;
use civ3_gen_core::registry::{KindDecl, Module};
use civ3_gen_engine::common::{self, *};
use civ3_gen_stubs::consts::{ART_SIZE, TEXT_LEFT, TEXT_LINES, TEXT_LINE_AT};
use civ3_gen_stubs::files_stubs::FS_PTR;
use civ3_gen_stubs::marks::hall_of_fame::HOF_IMAGE;
use civ3_gen_units::city_queries::CityQuery;
use civ3_gen_units::{place as place_bytes, place_sparse, read32};
use civ3_gen_world::cx::Cx;
use civ3_gen_world::files::one_file;

const FORM_SIZE: usize = 0x28E00;

// The advisor's form last made, which a foreign-leader picks from.
struct AdvisorForm(i64);
// The buttons the screens show or hide.
const BUTTONS: [usize; 13] = [0x1800, 0x1ED4, 0x22E8, 0x3604, 0x38F0, 0x4D1C, 0x53F0, 0x59D0, 0x60A4, 0x6778, 0x6E4C, 0x7520, 0x81CC];
// Bytes the screens test.
const WORDS_SIZE: usize = 0x720;
const WORDS_KIND: usize = 0x104;
const WORDS_SAID: usize = 0x708;
const WORDS_LAST: [i64; 6] = [5, 6, 4, 1, 6, 3];
const SHOWN_PLAYER: usize = 0x35C4;
const MILITARY_ROWS: usize = 0x5B8;
const MILITARY_MAP: usize = 0x3600;
const CULTURE_SPRITES: usize = 0x5C3C;
const CULTURE_MAP: usize = 0x5C40;
const MODE: usize = 0x5D4;
const COMPARED: usize = 0x5D8;
const COMPARED_FLAGS: [usize; 2] = [0x5F8, 0x37F1];
const CHECK_BOXES: [(usize, usize); 2] = [(0x4698, 6), (0x6E10, 3)];
const CHECKED: usize = 0x600;
// The advisors' sections of the labels' file, and its name (labels_file's).
const LABEL_SECTIONS: [&str; 11] = [
    "TRADE_ADVISOR",
    "TRADE_ADVISOR_BUTTONS",
    "SOREN_ADVISOR",
    "SOREN_ADVISOR_BUTTONS",
    "CULTURE_ADVISOR",
    "CULTURE_ADVISOR_BUTTONS",
    "DOMESTIC_ADVISOR",
    "MILITARY_ADVISOR",
    "MILITARY_ADVISOR_BUTTONS",
    "FOREIGN_ADVISOR",
    "FOREIGN_ADVISOR_BUTTONS",
];
pub(crate) const LABELS_PATH: &[u8] = b"text\\Labels.txt";
const FLAGS: [usize; 6] = [0x22E5, 0x57C, 0x31C9, 0x37F0, 0x7C04, 0x28D35];

// The quip's frame's city, below its entry's esp: the hand-written code's (advisors.cpp's
// advisor_quip, city_at), and the original's, whose frame is 4 bytes deeper; both hold the same city.
const QUIP_CITY: [i64; 2] = [0x48, 0x4C];

// Lines of a quip's section of its text file, as the game's have them: a quip mostly after a '#',
// which the reading skips, some with the names it fills in, and an empty one now and then.
const QUIP_LINES: [&[u8]; 6] = [b"#Our people grow restless.", b"#$LEADER0 sends greetings.", b"#Good news from $CITY0!", b"The treasury is full.", b"#", b""];
const QUIP_HEADS: [&[u8]; 3] = [b"#advisor Domestic Angry", b"#advisor Military Happy", b"#advisor Science Sad"];

fn form(cx: &mut Cx) -> R<i64> {
    let mut data = Sparse::new(FORM_SIZE);
    // The labels' file (labels_file, text\Labels.txt) with the advisors' sections, which their screens
    // read their texts from, in the game's folder (make_args::SEARCH_FOLDERS), as the one file of a
    // file system of the file stubs (files_stubs::FS_PTR).
    let mut labels = Vec::new();
    for name in LABEL_SECTIONS {
        labels.extend_from_slice(format!("#{name}\r\n").as_bytes());
        for k in 0..0x38 {
            labels.extend_from_slice(format!("L{k}\r\n").as_bytes());
        }
    }
    let text = place_bytes(cx, &labels)?;
    let fs = place_bytes(cx, &one_file(LABELS_PATH, text, labels.len() as i64, true, false, false))?;
    cx.st.write(FS_PTR, &d(fs));
    // The players' contact with each other, which the military and foreign advisors list the players
    // by: both ways, as the game keeps it.
    if let Some(players) = cx.places.get("players").copied() {
        let m = invariants::contacts(cx.rng, &mut |_| 0, 0.75, invariants::PLAYERS);
        for (p, row) in m.iter().enumerate() {
            cx.st.write(players + invariants::PLAYER_SIZE * p as i64 + invariants::PLAYER_CONTACT, &words(row));
        }
    }
    data.put(0, &d(table(cx, &[(0x124, "thiscall0"), (0x170, "advisor_kind")])?));
    let button = table(cx, &[(0x4, "thiscall1"), (0x8, "thiscall0"), (0x124, "thiscall0")])?;
    for at in BUTTONS {
        data.put(at, &d(button));
    }
    for at in FLAGS {
        data.put(at, &[cx.rng.randrange_to(2) as u8]);
    }
    // The military advisor's list of rows (a std::vector of 0x1c-byte rows, each a text, two numbers and
    // a flag, which its show erases): empty, with its storage or none yet, or of a few rows of empty texts.
    let n = cx.rng.choice(&[0, 0, 1, 3]);
    let rows = if n == 0 && cx.rng.random() < 0.5 {
        0
    } else {
        let mut bytes = Vec::with_capacity(0x1C * (n as usize).max(1));
        for _ in 0..n.max(1) {
            bytes.extend_from_slice(&[0; 0x10]);
            let first = cx.rng.randrange(-1, 40);
            let second = cx.rng.randrange(-1, 40);
            bytes.extend_from_slice(&words(&[first, second]));
            bytes.extend_from_slice(&[cx.rng.randrange_to(2) as u8, 0, 0, 0]);
        }
        place_bytes(cx, &bytes)?
    };
    let (end, room) = if rows != 0 { (rows + 0x1C * n, rows + 0x1C * n.max(1)) } else { (0, 0) };
    data.put(MILITARY_ROWS, &words(&[0, rows, end, room]));
    // The foreign advisor's count of its words on leaders (0x3754), 0 to 2 as its next word's kind turns
    // it, and the strongest unit type it has seen of each player (0x3758), none from its reset, or the
    // first type, which every world has.
    data.put(0x3754, &d(cx.rng.randrange_to(3)));
    for k in 0..32 {
        let v = if cx.rng.random() < 0.8 { -1 } else { 0 };
        data.put(0x3758 + 4 * k, &d(v));
    }
    // The military advisor's map (0x3600), whose redraw of its tiles (0x00585b20) walks its tile buffer
    // (0x844): here none, which the redraw skips.
    data.put(MILITARY_MAP, &d(place_bytes(cx, &[0; 0x848])?));
    // And the culture advisor's (0x5c40), the same.
    data.put(CULTURE_MAP, &d(place_bytes(cx, &[0; 0x848])?));
    // The culture advisor's sprites of its button (0x5c3c, three of 0x2c bytes, their widths and heights
    // at 0x18), which its show gives the button.
    let mut sprites = Sparse::new(3 * 0x2C);
    for k in 0..3 {
        sprites.put(0x2C * k, &[0; 0x18]);
        sprites.put(0x2C * k + 0x18, &words(&[0xFD, 0x24]));
        sprites.put(0x2C * k + 0x20, &[0; 0xC]);
    }
    data.put(CULTURE_SPRITES, &d(place_sparse(cx, &sprites)?));
    // The picture that pcx_read's stub gives its art (marks::hall_of_fame::HOF_IMAGE): its width and height
    // (slots 0xd8 and 0xdc), of a size from ART_SIZE.
    let image = table(cx, &[(0xD8, "art_size"), (0xDC, "art_size")])?;
    let mut bytes = d(image).to_vec();
    bytes.resize(0x40, 0);
    let at = place_bytes(cx, &bytes)?;
    cx.st.write(HOF_IMAGE, &d(at));
    cx.st.write(ART_SIZE, &d(cx.rng.choice(&[22, 50, 100, 200])));
    // The player the military advisor shows, or none.
    data.put(SHOWN_PLAYER, &d(cx.rng.choice(&[-1, -1, 0, 1, 2, 5])));
    // The foreign advisor's mode, its players compared and their flags, and its check boxes: each a
    // virtual base whose vbtable's 4 and 8 give two windows of a button's slots inside it.
    data.put(MODE, &d(cx.rng.choice(&[0, 1, 2])));
    for k in 0..8 {
        data.put(COMPARED + 4 * k, &d(cx.rng.choice(&[-1, -1, 0, 1, 2, 3, 5])));
    }
    if cx.ctx.function == "foreign_advice_text" {
        // As its show lists them (foreign_advisor_show): the screen's player first, then others in the game
        // that it has met, of the world's players (the trader-screen's, 1 to 3), the rest none.
        let me = cx.ctx.screen_player.expect("a foreign advisor's form needs a trader-screen before it");
        let players = cx.places["players"];
        let bits = read32(cx.st, cx.places["game"] + 0x64);
        let mut others: Vec<i64> = (1..4)
            .filter(|p| {
                *p != me
                    && bits & (1 << p) != 0
                    && read32(cx.st, players + invariants::PLAYER_SIZE * me + invariants::PLAYER_CONTACT + 4 * p) & 1 != 0
            })
            .collect();
        cx.rng.shuffle(&mut others);
        for k in 0..8 {
            let p = if k == 0 { me } else { others.get(k - 1).copied().unwrap_or(-1) };
            data.put(COMPARED + 4 * k, &d(p));
        }
    }
    for at in COMPARED_FLAGS {
        for k in 0..8 {
            data.put(at + k, &[cx.rng.randrange_to(2) as u8]);
        }
    }
    // Whether each of its check boxes is checked: the six's, then the three's.
    for k in 0..9 {
        data.put(CHECKED + k, &[cx.rng.randrange_to(2) as u8]);
    }
    // The window at 8 is made by its slot 4, with four arguments.
    let vbtable = place_bytes(cx, &words(&[0, 0x10, 0x20]))?;
    let window = table(cx, &[(0x4, "thiscall4")])?;
    for (at, n) in CHECK_BOXES {
        for k in 0..n {
            let at = at + 0x694 * k;
            data.put(at, &d(vbtable));
            data.put(at + 0x10, &d(button));
            data.put(at + 0x20, &d(window));
        }
    }
    place_sparse(cx, &data)
}

// The advisors' form: its screens (0x574, by index, six and two that are empty places) and the one shown
// (0x2510), each screen a window whose slots the form's methods call.
const FORM_SCREENS: usize = 0x574;
const FORM_CURRENT: usize = 0x2510;

fn advisors_form(cx: &mut Cx) -> R<i64> {
    let mut data = Sparse::new(FORM_CURRENT + 0x10);
    data.put(0, &d(table(cx, &[(0x124, "thiscall0")])?));
    let screen = table(cx, &[(0x4, "thiscall1"), (0x8, "thiscall0"), (0x118, "thiscall0"), (0x124, "thiscall0"), (0x178, "thiscall0"), (0x17C, "thiscall0")])?;
    let shown = cx.rng.randrange_to(7);
    for k in 0..8 {
        // The form's constructor makes the six; one with no screen is the index 6's place.
        let there = k < 6 || cx.rng.random() < 0.3;
        let at = if there { place_bytes(cx, &[0; 0x280])? } else { 0 };
        if there {
            cx.st.write(at, &d(screen));
        }
        data.put(FORM_SCREENS + 4 * k, &d(at));
    }
    data.put(FORM_CURRENT, &d(shown));
    place_sparse(cx, &data)
}

// The labels' #ADVISORS (the six tabs' names and the word after them) and #ADVISOR_MOODS.
const ADVISOR_NAMES: [&[u8]; 7] = [b"Domestic", b"Trade", b"Military", b"Foreign", b"Cultural", b"Science", b"Advisor"];
const ADVISOR_MOODS: [&[u8]; 4] = [b"Happy", b"Angry", b"Sad", b"Surprised"];
const TAB_NAMES: usize = 0x594;
const MOOD_NAMES: usize = 0xCB0;

/// The advisors' form's tab and mood names at its global (`advisors`), as its reset reads them
/// from the labels' file, for the game popups' advisor directive, which advisors_evaluate reads
/// against them. A directive's title joins a tab's name and the word after them in a local of
/// 0x104 bytes (game_popup_read_directive, 0x0049f9a6 to 0x0049fa8f): with `long`, the names are
/// now and then as long as the labels' file may make them and the title still fits, 0x7f letters
/// each.
pub fn advisor_names_at_global(cx: &mut Cx, long: bool) {
    let at = cx.places["advisors"];
    for (k, name) in ADVISOR_NAMES.iter().enumerate() {
        let mut name = name.to_vec();
        if long && cx.rng.random() < 0.5 {
            while name.len() < 0x7F {
                name.extend_from_slice(b" Long");
            }
            name.truncate(0x7F);
        }
        cx.st.write(at + (TAB_NAMES + 0x104 * k) as i64, &[&name[..], &[0]].concat());
    }
    for (k, name) in ADVISOR_MOODS.iter().enumerate() {
        cx.st.write(at + (MOOD_NAMES + 0x104 * k) as i64, &[*name, &[0]].concat());
    }
}

fn advisors_names(cx: &mut Cx) -> R<i64> {
    let mut data = Sparse::new(0x10C0);
    for (k, name) in ADVISOR_NAMES.iter().enumerate() {
        data.put(TAB_NAMES + 0x104 * k, &[*name, &[0]].concat());
    }
    for (k, name) in ADVISOR_MOODS.iter().enumerate() {
        data.put(MOOD_NAMES + 0x104 * k, &[*name, &[0]].concat());
    }
    place_sparse(cx, &data)
}

fn advisor_line(cx: &mut Cx) -> R<i64> {
    let rng = &mut *cx.rng;
    let mut word = |words: &[&[u8]]| -> Vec<u8> {
        let w = rng.choice(words);
        let mut w = match rng.randrange_to(3) {
            0 => w.to_vec(),
            1 => w.to_ascii_uppercase(),
            _ => w.to_ascii_lowercase(),
        };
        w.extend_from_slice(rng.choice(&[&b" "[..], b"  ", b"\t ", b""]));
        w
    };
    let name = word(&ADVISOR_NAMES[..6]);
    let mood = word(&ADVISOR_MOODS);
    let mut line = match rng.randrange_to(6) {
        0 => [name, mood].concat(),
        1 => [mood, name].concat(),
        2 => name,
        3 => mood,
        4 => b"Advisor ".to_vec(),
        _ => Vec::new(),
    };
    line.extend_from_slice(rng.choice(&[&b"We must build more cities!"[..], b"", b"Happy"]));
    line.push(0);
    let at = place(cx, line.len() as i64)?;
    cx.st.write(at, &line);
    Ok(at)
}

fn advisor_words(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let mut data = Sparse::new(WORDS_SIZE);
    let kind = edge_or_randrange(cx, edge, 11);
    data.put(WORDS_KIND, &d(kind as i64));
    // Each advisor's count of the words it said, which its advice counts on and sets back to 0 past its
    // last (0x0042ce80): 0 up to that last.
    for (k, last) in WORDS_LAST.iter().enumerate() {
        data.put(WORDS_SAID + 4 * k, &d(cx.rng.randrange_to(last + 1)));
    }
    place_sparse(cx, &data)
}

/// The section the global text reader's stub reads (consts::TEXT_LINES): its lines and how many,
/// and the reader's line, which prefs_value points to in the game.
pub fn quip_lines(cx: &mut Cx) -> R<()> {
    let heads = cx.rng.randrange_to(4);
    let mut lines: Vec<&[u8]> = (0..heads).map(|_| cx.rng.choice(&QUIP_HEADS)).collect();
    let rest = cx.rng.randrange(1, 12);
    lines.extend((0..rest).map(|_| cx.rng.choice(&QUIP_LINES)));
    let data: Vec<u8> = lines.iter().flat_map(|l| [*l, &[0]].concat()).collect();
    let at = place(cx, data.len() as i64)?;
    cx.st.write(at, &data);
    cx.st.write(TEXT_LINES, &d(at));
    cx.st.write(TEXT_LEFT, &d(lines.len() as i64));
    let line = place(cx, 0x200)?;
    cx.st.write(line, &[0]);
    cx.st.write(TEXT_LINE_AT, &d(line));
    cx.st.write(cx.places["prefs_value"], &d(line));
    Ok(())
}

/// The list of a list-holder: its head and its node (the head for none).
#[derive(Clone, Copy)]
struct ListHead(i64, i64);

fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    match base {
        "advisor-form" => {
            let at = form(cx)?;
            cx.ctx.set(AdvisorForm(at));
            if cx.ctx.function == "foreign_advice_text" {
                // The script's section that the advisor's word reads (advisor_say_key).
                quip_lines(cx)?;
            }
            int(at)
        }
        "advisors-names" => int(advisors_names(cx)?),
        "text-room" => {
            let words: &[u8] = cx.rng.choice(&[&b""[..], b"Research: ", b"Bronze Working ("]);
            let mut bytes = words.to_vec();
            bytes.resize(0x100, 0);
            let at = place(cx, 0x100)?;
            cx.st.write(at, &bytes);
            int(at)
        }
        "rules-part" => {
            // A scenario's rules part (scenario.h, its 0x1c on): the default rules' kind (0 others, 1
            // conquests.biq's, 2 civ3F.bix's), that loaded last, a byte, and the rules' file of its own or none.
            let file: &[u8] = cx.rng.choice(&[&b""[..], b"", b"Mod.biq"]);
            let mut bytes = vec![cx.rng.randrange_to(3) as u8, cx.rng.randrange_to(3) as u8, cx.rng.randrange_to(2) as u8];
            bytes.extend_from_slice(file);
            bytes.resize(0x107, 0);
            let at = place(cx, 0x108)?;
            cx.st.write(at, &bytes);
            int(at)
        }
        "sort-indices" | "sort-values" => {
            // The arrays sort_by_values orders, room for the counts the tests sort (9 causes of
            // unhappiness, city_form_methods.cpp; the least map's 128 tiles, map_placement.cpp): indices 0
            // up, and values of a small span, some equal.
            let n = 128;
            let words: Vec<i64> = if base == "sort-indices" {
                (0..n).collect()
            } else {
                (0..n).map(|_| cx.rng.choice(&[-3, -1, 0, 0, 1, 2, 2, 5, 9, 30])).collect()
            };
            let at = place(cx, 4 * n)?;
            cx.st.write(at, &words.iter().flat_map(|w| d(*w)).collect::<Vec<u8>>());
            int(at)
        }
        "case-text" => {
            // A text whose case text_change_case changes, or text_spread spreads: the pronouns its callers'
            // pass (labels.txt's "his", "her", "he" and "she"), one already raised, none, and one of a byte
            // above 0x7f first. Its room is 0x104, as temp_str's.
            let words: &[u8] = cx.rng.choice(&[&b"his"[..], b"her", b"he", b"she", b"His", b"", b"\xe9t\xe9"]);
            let mut bytes = words.to_vec();
            bytes.resize(0x104, 0);
            let at = place(cx, 0x110)? + 8;
            cx.st.write(at - 8, &[0x2A; 8]);
            cx.st.write(at, &bytes);
            int(at)
        }
        "bits-surface" => {
            // A surface (surface_bits16's `this`) whose 0x4 is its jgl surface, or none: one whose slot bits16
            // (0x20) gives its pixels.
            let at = place(cx, 8)?;
            let jgl_surface = if cx.rng.random() < 0.3 {
                0
            } else {
                let s = place(cx, 4)?;
                write_table(cx, s, &[(0x20, "thiscall0")])?;
                s
            };
            cx.st.write(at + 4, &d(jgl_surface));
            int(at)
        }
        "animation-summary" => {
            // An animation's summary (its 0x4, animation_arrive's `this`): the animation's direction (1 to 8), its
            // place, the kind queued and where its move goes, as a unit's has them.
            let anim = place(cx, 0x30)?;
            let words = [
                0,
                0,
                cx.rng.randrange(1, 9),
                cx.rng.randrange_to(4),
                0,
                0,
                cx.rng.randrange(64, 4000),
                cx.rng.randrange(32, 2000),
                cx.rng.randrange(1, 9),
                cx.rng.randrange_to(20),
                cx.rng.randrange(64, 4000),
                cx.rng.randrange(32, 2000),
            ];
            cx.st.write(anim, &words.iter().flat_map(|w| d(*w)).collect::<Vec<u8>>());
            int(anim + 4)
        }
        "palette-animation" => {
            // An animation (animation_player_palette's `this`) whose art's palette for its kind (its info's 0x13c
            // table, the entry's 0x78) is a palette object with its jgl palette (0x4), as the art's load leaves it; and the players' colour schemes (players' 0x10f8, 0 to 30) of player_palettes, a table there, each a
            // palette object whose jgl palette (0x4) gives its entries (slot 0x10).
            let kinds = 4;
            let kind_now = cx.rng.randrange_to(kinds);
            let table = place(cx, 4 * kinds)?;
            for k in 0..kinds {
                let jgl_palette = place(cx, 4)?;
                write_table(cx, jgl_palette, &[(0x14, "thiscall3")])?;
                let palette = place(cx, 8)?;
                write_table(cx, palette, &[(0, "thiscall0")])?;
                cx.st.write(palette + 4, &d(jgl_palette));
                let art = place(cx, 0x7C)?;
                cx.st.write(art + 0x78, &d(palette));
                cx.st.write(table + 4 * k, &d(art));
            }
            let info = place(cx, 0x140)?;
            cx.st.write(info + 0x13C, &d(table));
            let anim = place(cx, 0x188)?;
            cx.st.write(anim + 0x24, &d(kind_now));
            cx.st.write(anim + 0xE4, &d(info));
            for k in 0..31 {
                let j = place(cx, 4)?;
                write_table(cx, j, &[(0x10, "thiscall3")])?;
                let scheme = place(cx, 8)?;
                cx.st.write(scheme + 4, &d(j));
                cx.st.write(cx.places["player_palettes"] + 4 * k, &d(scheme));
            }
            for p in 0..32 {
                let colour = cx.rng.randrange_to(31);
                cx.st.write(cx.places["players"] + 0x20E4 * p + 0x10F8, &d(colour));
            }
            int(anim)
        }
        "sound-slots" => {
            // An animation's art (animation_sounds_release's `this`): its 19 sounds at 0x138, none or a sound
            // whose slot 0 deletes it, of no mixer's channel (16) as one not playing.
            let at = place(cx, 0x184)?;
            for k in 0..19 {
                let sound = if cx.rng.random() < 0.5 {
                    0
                } else {
                    let s = place(cx, 0x60)?;
                    write_table(cx, s, &[(0, "thiscall1")])?;
                    cx.st.write(s + 0x3C, &d(16));
                    s
                };
                cx.st.write(at + 0x138 + 4 * k, &d(sound));
            }
            int(at)
        }
        "animator-moving" => {
            // The animator's list of units whose moves it animates (0x100c, 0x200 of them) and its count, from
            // none to full.
            let at = place(cx, 0x1810)?;
            let n = cx.rng.choice(&[0, 1, 7, 0x1FF, 0x200]);
            cx.st.write(at + 0x180C, &d(n));
            int(at)
        }
        "tile-effect" => {
            // A tile's effect (animator_remove_effect's, civ3/ui/animator.cpp): an allocation of 0x40 of its
            // own, its animation at 0xc.
            int(place(cx, 0x40)?)
        }
        "edge-screen" => {
            // The main screen as its edge scroll reads it (civ3/ui/main_screen_view.cpp): a window, at the
            // top of its tree or not shown in its parent (flags without 0x20), at some place, whose pointer
            // conversions cancel but for the host window's corner, and the tile in the middle of the map
            // (0x4e98, 0x4e9c), which the centring keeps on the map; and its scroll speed (0x4db8), 0 to 2,
            // which + and - step and the scroll's step (main_screen_tile_size) reads.
            let at = place(cx, 0x4EA0)?;
            let speed = cx.rng.randrange(0, 3);
            cx.st.write(at + 0x4DB8, &d(speed));
            let flags = cx.rng.choice(&[0, 0x8000, 0x40000]);
            cx.st.write(at + 0x9C, &d(flags));
            for (o, choices) in [(0x1AC, [0, 4]), (0x1B0, [0, 0x14]), (0x1BC, [0, 0x30]), (0x1C0, [0, 0x18])] {
                let v = cx.rng.choice(&choices);
                cx.st.write(at + o, &d(v));
            }
            let x = cx.rng.randrange(0, 362);
            let y = cx.rng.randrange(0, 362);
            cx.st.write(at + 0x4E98, &words(&[x, y]));
            // The host window's window: the main screen, which the map view's start makes it (0x004e2b3f).
            cx.st.write(cx.places["window_host"], &d(at));
            int(at)
        }
        "refresh-table" => {
            // A window's vtable at a global window (the main interface, main_gui), as input_tick refreshes it
            // (slot 0x124).
            int(table(cx, &[(0x124, "thiscall0")])?)
        }
        "perf-count" => {
            // A performance count (QueryPerformanceCounter's, 64 bits): a machine's, the low dword any,
            // the high one small.
            Ok(Val::Words(vec![cx.rng.getrandbits(32), cx.rng.choice(&[0, 0, 1, 2])]))
        }
        "closing-popup-or-null" => {
            // A popup that close_popups may reset (popup_running, mp_popup): none, or one whose flags
            // (0x1f80) close it for the network game (0x4000) or not.
            if cx.rng.random() < 0.25 {
                return int(0);
            }
            let at = place(cx, 0x26B4)?;
            let flags = cx.rng.choice(&[0, 0x4000, 0x4010]);
            cx.st.write(at + 0x1F80, &d(flags));
            int(at)
        }
        "progress-gui" => {
            // The main interface as its boxes' placing and its progress window's open read it: whether
            // the boxes are placed (0x583), and its progress window (0x138f0), a window whose vtable's open
            // (4) and resize (0xc, which its borders' setters call for a child window) are callbacks, of
            // a style a child's or not, at some place.
            let at = place(cx, 0x14058)?;
            let placed = cx.rng.choice(&[0u8, 1]);
            cx.st.write(at + 0x583, &[placed]);
            let progress = at + 0x138F0;
            write_table(cx, progress, &[(0x4, "thiscall1"), (0xC, "thiscall4")])?;
            let style = cx.rng.choice(&[0, 2, 0x12]);
            cx.st.write(progress + 0xA0, &d(style));
            let (x, y) = (cx.rng.randrange(0, 600), cx.rng.randrange(0, 500));
            cx.st.write(progress + 0x1BC, &words(&[x, y, x + 300, y + 60]));
            int(at)
        }
        "command-gui" => {
            // The main interface as its command buttons' making, reset and layout toggle read it: its
            // surface's jgl surface (0x278, for its colour key, or null), its layout (0x58c, 0 or 1, and
            // one of none), its second to fourth boxes (from 0x13ff8), the size of its picture 60 (at
            // 0x14b80), and its 42 buttons (from 0x16ce4, 0x6dc each), whose making (button_create) is a
            // stub: each with its vtable's close (8) and reset (0x170) callbacks and the interface its parent (0x130).
            let at = place(cx, 0x28B60)?;
            let jgl = if cx.rng.random() < 0.7 {
                let s = place(cx, 4)?;
                let vt = table(cx, &[(0xC0, "surface_color_key")])?;
                cx.st.write(s, &d(vt));
                s
            } else {
                0
            };
            cx.st.write(at + 0x278, &d(jgl));
            cx.st.write(at + 0x585, &[cx.rng.randrange_to(2) as u8]);
            let layout = if cx.ctx.function == "units_control_toggle" {
                cx.rng.choice(&[0, 1])
            } else {
                cx.rng.choice(&[0, 1, 0, 1, 2])
            };
            cx.st.write(at + 0x58C, &d(layout));
            cx.ctx.set(CommandGuiLayout(layout));
            for k in 1..4 {
                let (x, y) = (cx.rng.randrange(0, 800), cx.rng.randrange(0, 600));
                let (w, h) = (cx.rng.randrange(100, 300), cx.rng.randrange(60, 200));
                cx.st.write(at + 0x13FE8 + 0x10 * k, &words(&[x, y, x + w, y + h]));
            }
            let size = cx.rng.choice(&[32, 33, 40]);
            cx.st.write(at + 0x14B80 + 0x18, &words(&[size, size]));
            let vtable = table(cx, &[(0x8, "thiscall0"), (0x170, "thiscall0")])?;
            for i in 0..42 {
                let button = at + 0x16CE4 + 0x6DC * i;
                cx.st.write(button, &d(vtable));
                cx.st.write(button + 0x130, &d(at));
            }
            int(at)
        }
        "command-gui-toggle" => {
            // Both callers of units_control_toggle (0x0046a7d7, 0x004e0a16) pass units_control ^ 1.
            let layout = cx.ctx.get::<CommandGuiLayout>().expect("command-gui-toggle needs command-gui").0;
            int(layout ^ 1)
        }
        "palace-view" => {
            // The palace's view as its drawing of the parts to choose reads it: its palace (0x574), with
            // levels to build or none and some places built; its picture's size (0x312c); its surface
            // (0x3154), the drawing world's; the style shown (0x3410) and that style's parts: their count,
            // sprites (the drawing world's), places and the places each needs built first, of those
            // before it. The other styles' arrays are none.
            let at = place(cx, 0x3444)?;
            let palace = place(cx, 0xB0)?;
            let levels = cx.rng.choice(&[0, 1, 1, 2]);
            let built = cx.rng.getrandbits(32) & cx.rng.choice(&[0, 0xFF, 0xFFFF, 0xFFFF_FFFF]);
            cx.st.write(palace + 0xA8, &words(&[built, levels]));
            cx.st.write(at + 0x574, &d(palace));
            let (w, h) = *cx.rng.choice_ref(&[(1024, 768), (800, 600)]);
            cx.st.write(at + 0x312C, &words(&[w, h]));
            let surface = civ3_gen_engine::drawing::value_int(cx, "drawing-surface-live", None)?;
            let bytes = read(cx, surface, 0x2B8);
            cx.st.write(at + 0x3154, &bytes);
            let style = cx.rng.randrange(0, 5);
            let count = cx.rng.choice(&[0, 1, 5, 18, 24]);
            let sprites = place(cx, (0x2C * count).max(4))?;
            let places = place(cx, (8 * count).max(4))?;
            let needs = place(cx, (4 * count).max(4))?;
            for i in 0..count {
                let s = civ3_gen_engine::drawing::value_int(cx, "drawing-sprite", None)?;
                let bytes = read(cx, s, 0x2C);
                cx.st.write(sprites + 0x2C * i, &bytes);
                let (x, y) = (cx.rng.randrange(0, 900), cx.rng.randrange(0, 600));
                cx.st.write(places + 8 * i, &words(&[x, y]));
                let need = if i == 0 { 0 } else { cx.rng.getrandbits(32) & ((1i64 << i.min(31)) - 1) & cx.rng.choice(&[0, 0x3, 0xFFFF_FFFF]) };
                cx.st.write(needs + 4 * i, &d(need));
            }
            cx.st.write(at + 0x340C, &words(&[places, style]));
            for k in 0..5 {
                let mine = k == style;
                cx.st.write(at + 0x3140 + 4 * k, &d(if mine { sprites } else { 0 }));
                cx.st.write(at + 0x3414 + 4 * k, &d(if mine { count } else { 0 }));
                cx.st.write(at + 0x3428 + 4 * k, &d(if mine { needs } else { 0 }));
            }
            int(at)
        }
        "grid-object" => {
            // The map's renderer at map_renderer, as the Map menu's grid item calls its slot 0x110: its
            // vtable.
            let vtable = table(cx, &[(0x110, "thiscall0")])?;
            Ok(Val::Words(vec![vtable]))
        }
        "tech-picture-sprite" => {
            // The sprite of its caller's that a tech's large picture goes into (0x2c bytes, which its stubbed
            // copy writes), and the PediaIcons line that the found entry's next line read gives (the text
            // reader's stub: consts::TEXT_LINES), a picture's path, as each entry of the game's file has.
            let sprite = place(cx, 0x2C)?;
            let path = b"art\\civilopedia\\icons\\tech chooser\\x_large.pcx\0";
            let at = place(cx, path.len() as i64)?;
            cx.st.write(at, path);
            cx.st.write(TEXT_LINES, &d(at));
            cx.st.write(TEXT_LEFT, &d(1));
            let line = place(cx, 0x200)?;
            cx.st.write(line, &[0]);
            cx.st.write(TEXT_LINE_AT, &d(line));
            int(sprite)
        }
        "tint-view" | "tint-target" | "tint-tile" => {
            // The advisors' map view's tint of a land tile: the view (its picture at 0x1c), the target (its
            // picture at 0x4), pictures of 32 by 32 pixels whose slot 0x1c gives a pixel's address, and a
            // tile of the map world (its x and y, 16 bits each, the map's diagonal grid's) with its points
            // (a vector of pointers to (x, y) pairs) on the pictures.
            let parts = match cx.ctx.get::<TintParts>() {
                Some(p) => p.clone(),
                None => {
                    let vtable = table(cx, &[(0x1C, "image_pixel")])?;
                    let image = |cx: &mut Cx| -> R<i64> {
                        let at = place(cx, 0x10 + 32 * 32 * 2)?;
                        cx.st.write(at, &d(vtable));
                        let bytes = cx.rng.randbytes(32 * 32 * 2);
                        cx.st.write(at + 0x10, &bytes);
                        Ok(at)
                    };
                    let source = image(cx)?;
                    let view = place(cx, 0x20)?;
                    cx.st.write(view + 0x1C, &d(source));
                    let picture = image(cx)?;
                    let target = place(cx, 8)?;
                    cx.st.write(target + 4, &d(picture));
                    let n = cx.rng.choice(&[0, 1, 3, 6]);
                    let points = place(cx, (4 * n).max(4))?;
                    for k in 0..n {
                        let p = place(cx, 4)?;
                        let (x, y) = (cx.rng.randrange_to(32), cx.rng.randrange_to(32));
                        cx.st.write(p, &[x as u8, 0, y as u8, 0]);
                        cx.st.write(points + 4 * k, &d(p));
                    }
                    let tile = place(cx, 0x10)?;
                    let ty = cx.rng.randrange_to(8);
                    let tx = 2 * cx.rng.randrange_to(4) + (ty & 1);
                    cx.st.write(tile, &[tx as u8, 0, ty as u8, 0]);
                    cx.st.write(tile + 8, &words(&[points, points + 4 * n]));
                    let parts = TintParts(view, target, tile);
                    cx.ctx.set(parts.clone());
                    parts
                }
            };
            int(match base { "tint-view" => parts.0, "tint-target" => parts.1, _ => parts.2 })
        }
        "city-box-screen" | "city-box-x" | "city-box-y" => {
            // A point of the screen over a city's box (main_screen_city_box_at): the city list (city_list)
            // of one to four cities near the tile the tile's stub gives (ctx.point_tile, on the map
            // world), at most four tiles from it each way and some on it, each with its HUD drawn or not
            // and its three icons (city_draw_hud_icon's: an index of city_icon_sprites or -1, and its
            // place); and the point at one of the icons, at its edge or off it.
            let parts = match cx.ctx.get::<BoxParts>() {
                Some(p) => p.clone(),
                None => {
                    let list = cx.places["city_list"];
                    let (tx, ty) = (cx.rng.randrange(4, 16), cx.rng.randrange(4, 16));
                    cx.ctx.point_tile = tx | ty << 16;
                    let n = cx.rng.randrange(1, 5);
                    // The list's slots, 100 as the game's list grows by (a capacity of 100 to 400 in
                    // real games), those past the cities empty.
                    let slots = place(cx, 8 * 100)?;
                    cx.st.write(slots, &vec![0u8; 8 * 100]);
                    let (mut px, mut py) = (cx.rng.randrange_to(1024), cx.rng.randrange_to(768));
                    for k in 0..n {
                        let city = place(cx, 0x120)?;
                        let near = cx.rng.random() < 0.6;
                        let (dx, dy) = if near { (cx.rng.randrange(-3, 4), cx.rng.randrange(-3, 4)) } else { (cx.rng.randrange(-4, 5), cx.rng.randrange(-4, 5)) };
                        let (x, y) = (tx + dx, ty + dy);
                        cx.st.write(city + 0x24, &[x as u8, (x >> 8) as u8, y as u8, (y >> 8) as u8]);
                        let drawn = cx.rng.choice(&[0u8, 1, 1]);
                        cx.st.write(city + 0xA0, &[drawn]);
                        for i in 0..3 {
                            let kind = cx.rng.choice(&[-1, 0, 1, 2, 3, 5]);
                            let (left, top) = (cx.rng.randrange_to(1000), cx.rng.randrange_to(740));
                            cx.st.write(city + 0xF4 + 12 * i, &words(&[kind, left, top]));
                            if cx.rng.random() < 0.3 {
                                let edge = cx.rng.choice(&[0, 12, 25, 26]);
                                px = left + edge;
                                py = top + cx.rng.choice(&[0, 12, 25, 26]);
                            }
                        }
                        cx.st.write(slots + 8 * k, &words(&[0, city + 0x1C]));
                    }
                    cx.st.write(list + 4, &d(slots));
                    cx.st.write(list + 0x10, &words(&[n - 1, 100]));
                    let parts = BoxParts(place(cx, 4)?, px, py);
                    cx.ctx.set(parts.clone());
                    parts
                }
            };
            int(match base { "city-box-screen" => parts.0, "city-box-x" => parts.1, _ => parts.2 })
        }
        "labels-path" => {
            // The labels' file loaded last (loaded_labels_path, a global's bytes): none, the one the load
            // resolves (Text\labels.txt, which scenario_resolve's stub gives as is) in either case, or another.
            let text: &[u8] = cx.rng.choice(&[&b""[..], b"Text\\labels.txt", b"TEXT\\LABELS.TXT", b"Scenarios\\x\\Text\\labels.txt"]);
            // The labels' array's allocation, which only running out of memory fails.
            cx.ctx.allocations_hold = true;
            let mut bytes = text.to_vec();
            bytes.resize(0x104, 0);
            Ok(Val::Words(bytes.chunks(4).map(|w| i64::from(u32::from_le_bytes([w[0], w[1], w[2], w[3]]))).collect()))
        }
        "list-holder" => {
            // An object whose 0x4 is a std::list's head (ptr_list_begin's `this`), its 0x8 its size: the head's
            // next and previous its node, or itself for an empty list.
            let head = place(cx, 0xC)?;
            let empty = cx.rng.random() < 0.3;
            let node = if empty { head } else { place(cx, 0xC)? };
            cx.st.write(head, &[d(node), d(node)].concat());
            if !empty {
                cx.st.write(node, &[d(head), d(head), d(cx.rng.getrandbits(32))].concat());
            }
            let at = place(cx, 0xC)?;
            cx.st.write(at + 4, &[d(head), d(if empty { 0 } else { 1 })].concat());
            cx.ctx.set(ListHead(head, node));
            int(at)
        }
        "list-node" => {
            // A node of the list before it (its head, or its node), where ptr_list_insert's callers insert.
            let ListHead(head, node) = *cx.ctx.get::<ListHead>().expect("a list-node needs a list-holder before it");
            int(if cx.rng.random() < 0.5 { head } else { node })
        }
        "resource-index" => {
            // GOOD records of 0x5c bytes, each its type (0x3c) one of the three.
            let n = cx.rng.randrange(1, 9);
            let mut data = Sparse::new(0x5C * n as usize);
            for k in 0..n as usize {
                data.put(0x5C * k + 0x3C, &d(cx.rng.randrange_to(3)));
            }
            let at = place_sparse(cx, &data)?;
            cx.st.write(cx.places["scenario_goods"], &d(at));
            cx.st.write(cx.places["scenario_good_count"], &d(n));
            int(match edge {
                Some(_) => n - 1,
                None => cx.rng.randrange_to(n),
            })
        }
        "building-index" => {
            // BLDG records of 0x110 bytes, each its characteristics (0xf0) a file's dword, which the reader
            // takes unchecked, with the wonders' bits (4 and 8) neither, either or both.
            let n = cx.rng.randrange(1, 9);
            let mut data = Sparse::new(0x110 * n as usize);
            for k in 0..n as usize {
                let traits = cx.rng.getrandbits(32) & !0xC | cx.rng.choice(&[0, 4, 8, 0xC]);
                data.put(0x110 * k + 0xF0, &d(traits));
            }
            let at = place_sparse(cx, &data)?;
            cx.st.write(cx.places["scenario_buildings"], &d(at));
            cx.st.write(cx.places["scenario_building_count"], &d(n));
            int(match edge {
                Some(_) => n - 1,
                None => cx.rng.randrange_to(n),
            })
        }
        "foreign-leader" => {
            let form = cx.ctx.get::<AdvisorForm>().expect("a foreign-leader needs an advisor-form before it").0;
            let me = cx.ctx.screen_player.expect("a foreign-leader needs a trader-screen before it");
            let players = cx.places["players"];
            let bits = read32(cx.st, cx.places["game"] + 0x64);
            let leaders: Vec<i64> = (1..8)
                .filter(|k| {
                    let p = read32(cx.st, form + COMPARED as i64 + 4 * k);
                    p != -1
                        && (0..32).contains(&p)
                        && bits & (1 << p) != 0
                        && read32(cx.st, players + invariants::PLAYER_SIZE * me + invariants::PLAYER_CONTACT + 4 * p) & 1 != 0
                })
                .collect();
            int(if edge == Some(0) || leaders.is_empty() || cx.rng.random() < 0.3 { -1 } else { cx.rng.choice(&leaders) })
        }
        "advisor-line" => int(advisor_line(cx)?),
        "advisors-form" => int(advisors_form(cx)?),
        "advisor-words" => {
            // The players' military units (player.h, 0x190), which the foreign advisor's words weigh against
            // each other: a game's few to many.
            for p in 0..32 {
                let v = cx.rng.choice(&[0, 1, 4, 12, 40, 150]);
                cx.st.write(cx.places["players"] + invariants::PLAYER_SIZE * p + 0x190, &d(v));
            }
            if matches!(cx.ctx.function.as_str(), "foreign_advisor_word" | "advisor_say" | "advisor_say_key" | "domestic_advisor_advice" | "trade_advisor_advice" | "culture_advisor_advice" | "science_advisor_advice" | "military_advisor_advice") {
                // Give the text-reader stub real section lines, so its inlined parsing and condition
                // handling can run.
                quip_lines(cx)?;
            }
            int(advisor_words(cx, edge)?)
        }
        // A game of several people, a hotseat or network game's: every player in it played by a person
        // (the game's human players, as its set-up gives them), as the trade advisor's word on an embargo
        // needs (two others played by people); a global's kind gives its dword.
        "hotseat-humans" => {
            let bits = read32(cx.st, cx.places["game"] + 0x68);
            // Now and then a game where no one trades a resource yet: the players' trades (0x1614, a byte
            // per good and player) all clear.
            if cx.rng.random() < 0.5 {
                let goods = read32(cx.st, cx.places["scenario_good_count"]);
                for k in 0..32 {
                    let at = cx.places["players"] + invariants::PLAYER_SIZE * k + 0x1614;
                    if let Some(trades) = cx.st.read_word32(at).filter(|t| *t != 0) {
                        cx.st.write(trades, &vec![0u8; (0x60 * goods) as usize]);
                    }
                }
            }
            // Any but the barbarians (player 0), whom no person plays.
            int(if cx.rng.random() < 0.75 { bits & !1 } else { read32(cx.st, cx.places["game"] + 0x64) })
        }
        // The scenario's buildings' names as the BLDG reader leaves them (a name of 32 bytes, its NUL in
        // them), which the cultural advisor's words copy into the game's temporary text; the kind is
        // scenario_buildings', the records' pointer as it was.
        "building-names" => {
            let n = read32(cx.st, cx.places["scenario_building_count"]);
            let at = read32(cx.st, cx.places["scenario_buildings"]);
            for b in 0..n {
                let name: &[u8] = cx.rng.choice(&[&b"Temple"[..], b"Colosseum", b"The Great Library", b""]);
                let mut bytes = name.to_vec();
                bytes.resize(32, 0);
                cx.st.write(at + 0x110 * b + 0x44, &bytes);
            }
            int(at)
        }
        "quip-advisor" => {
            let q = cx.ctx.get::<CityQuery>().expect("a quip-advisor needs a trader-screen before it").clone();
            let city = if cx.rng.random() < 0.4 { 0 } else { cx.rng.choice(&q.cities) };
            for below in QUIP_CITY {
                cx.st.write(ESP0 - ESP_SHIFT - below, &d(city));
            }
            let advisor = match edge {
                Some(e) => (e % 6) as i64,
                None => cx.rng.randrange_to(6),
            };
            if advisor == 2 && q.n != 0 {
                // A scenario's nuclear-weapons wonder, which the military advisor has a quip for (BLDG's wonder
                // flag 0x100).
                let building = q.buildings_at;
                let flags = read32(cx.st, building + 0xF8);
                cx.st.write(building + 0xF8, &d(flags | 0x100));
                let flags = read32(cx.st, building + 0xF0);
                cx.st.write(building + 0xF0, &d(flags & !8 | 4));
            }
            quip_lines(cx)?;
            int(advisor)
        }
        _ => panic!("advisors: no kind {base}"),
    }
}

// The parts of the advisors' map view's tint ("tint-view"), which its three kinds share.
#[derive(Clone)]
struct TintParts(i64, i64, i64);

#[derive(Clone)]
struct CommandGuiLayout(i64);

// The screen, x and y of the city box's test ("city-box-screen"), which its three kinds share.
#[derive(Clone)]
struct BoxParts(i64, i64, i64);

pub fn module() -> Module {
    let kinds = vec![
        kind("advisor-form", 1, &["thiscall0", "thiscall1", "thiscall4", "advisor_kind", "art_size"]).wide(),
        kind("advisors-form", 1, &["thiscall0", "thiscall1"]),
        KindDecl::new("advisor-words", 11),
        KindDecl::new("quip-advisor", 48),
        KindDecl::new("hotseat-humans", 1),
        KindDecl::new("building-names", 1),
        KindDecl::new("advisors-names", 1),
        KindDecl::new("text-room", 1),
        KindDecl::new("resource-index", 1),
        KindDecl::new("case-text", 1),
        KindDecl::new("rules-part", 1),
        KindDecl::new("sort-indices", 1),
        KindDecl::new("sort-values", 1),
        KindDecl::new("list-holder", 1),
        KindDecl::new("labels-path", 1),
        KindDecl::new("list-node", 1),
        kind("sound-slots", 1, &["thiscall1"]),
        kind("palette-animation", 1, &["thiscall0", "thiscall3"]),
        KindDecl::new("animation-summary", 1),
        KindDecl::new("animator-moving", 1),
        KindDecl::new("tile-effect", 1),
        KindDecl::new("edge-screen", 1),
        kind("refresh-table", 1, &["thiscall0"]),
        KindDecl::new("perf-count", 1),
        KindDecl::new("closing-popup-or-null", 1),
        kind("progress-gui", 1, &["thiscall1", "thiscall4"]).wide(),
        kind("command-gui", 1, &["thiscall0", "surface_color_key"]).wide(),
        KindDecl::new("command-gui-toggle", 1),
        KindDecl::new("palace-view", 1),
        kind("grid-object", 1, &["thiscall0"]),
        KindDecl::new("tech-picture-sprite", 1),
        kind("tint-view", 1, &["image_pixel"]),
        kind("tint-target", 1, &["image_pixel"]),
        kind("tint-tile", 1, &["image_pixel"]),
        KindDecl::new("city-box-screen", 1),
        KindDecl::new("city-box-x", 1),
        KindDecl::new("city-box-y", 1),
        kind("bits-surface", 1, &["thiscall0"]),
        KindDecl::new("building-index", 1),
        KindDecl::new("foreign-leader", 1),
        KindDecl::new("advisor-line", 1),
    ];
    common::module("advisors", kinds, |cx, k: &Kind, edge| {
        begin(cx, k);
        value(cx, k.base, edge)
    })
}
