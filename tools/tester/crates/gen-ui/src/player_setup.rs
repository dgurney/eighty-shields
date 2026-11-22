//! The player setup screen's world (civ3/ui/player_setup.cpp): the scenario's civilizations and leaders,
//! the map's players and the other players' civilizations, made once a state and read by the kinds.
//!
//! - setup-civ-count, setup-map-civs: the scenario's civilizations (as many as a scenario file of the
//!   install has RACE records, random the last) and the map's players (2 to 31).
//! - setup-leader-count, setup-human, setup-leader-list: the scenario's LEAD records (none, one, a few or
//!   nine), the human's index among them (-1 for none) and the records: whether each is a human's and its
//!   civilization (-3 none, as the reader's reset leaves it, -2 random, or a RACE index).
//! - setup-civilizations: the RACE records, each with its vtable's trait test (slot 0) and name getters (8 to
//!   0x18), its names and its leader's gender.
//! - setup-difficulty-count, setup-difficulties: the scenario's DIFF records, as many as a scenario file of
//!   the install has, each a real one.
//! - setup-entered-names: the custom leader popup's five fields as the player left them (entered_text's
//!   first five texts, 0x1000 apart): the name, the formal name, the noun, the adjective and the title,
//!   each the one the screen showed or another.
//! - setup-limit-entry: a limit's entry as the player typed it (entered_text's first text): a number, "0",
//!   a negative one, or text that is none.
//! - setup-civ-limit: player_setup_draw_leader_title's limit, the scenario's civilizations' count, which
//!   both its callers pass (0x005826d1, 0x00584cb3).
//! - setup-civs: the other players' civilizations, 31 dwords: all -1 before the screen lists them
//!   (game_set_up's fill, 0x0054e1ba, for player_setup_list_civs), else as the lists leave them (0 none,
//!   the count random, or a civilization).
//! - setup-custom-leader: the custom leader that game_set_up passes, 0xb8 bytes of its names.
//! - setup-new-game: the new game's settings that the screen reads: its difficulty, rules, and the players'
//!   civilizations of the last game (factions, final_civs), as conquests.ini's keys give them.
//! - setup-game-rules: the scenario's GAME section as the screen reads it: whether it has its own rules
//!   and victory conditions, its rules and its 13 victory conditions.
//! - player-setup-memory, player-setup-picker-memory: the screen's and a picker's place before their
//!   constructors (game_set_up's stack, 0x0054e2b5; the screen's iterator, 0x00581490).
//! - player-setup-surface: the screen at its surface (0x274).

use civ3_gen::args::{Kind, Val};
use civ3_gen::harness::M32;
use civ3_gen::state::{Placed, Sparse, Where};
use civ3_gen_checks::ranges;
use civ3_gen_checks::real_biq;
use civ3_gen::harness::SLOT_POPUP_CHOICES;
use civ3_gen_controls::ui_parts::begin;
use civ3_gen_stubs::consts::{POPUP_CHOICES_AT, POPUP_CHOICES_LIST};
use civ3_gen_stubs::guest::{g, rl, Guest};
use civ3_gen_stubs::tables::Contribution;
use civ3_gen_core::registry::{KindDecl, Module};
use civ3_gen_engine::common::{self, *};
use civ3_gen_units::{place as place_bytes, place_sparse};
use civ3_gen_world::cx::Cx;

/// The world of one state.
#[derive(Clone)]
pub struct SetupWorld {
    pub count: i64,
    pub difficulties: i64,
    pub map: i64,
    pub human: i64,
    /// Each LEAD record's human flag and civilization.
    pub leaders: Vec<(i64, i64)>,
    /// The other players' civilizations.
    pub civs: Vec<i64>,
}

const LEAD_SIZE: usize = 0x6C;
const RACE_SIZE: usize = 0x974;
/// The functions whose players are as game_set_up leaves them before the lists: none chosen.
const LISTING: &[&str] = &["player_setup_list_civs"];
/// The functions that the scenario's leaders shape, which run only where it has a human's.
// The network game's takes of the scenario's leaders, their civilizations and the human leader's
// difficulty, which every caller calls only where the scenario has leaders and a human's (the setup's
// handler at 0x00490d15 and 0x00490ee9, the setup screen at 0x00484eea, 0x00485021, 0x00485132,
// 0x004851f8 and 0x00485726).
const LED: &[&str] = &["player_setup_count_civs", "player_setup_make_civ_list", "mp_records_take_leaders",
    "mp_session_take_leader_civs", "mp_setup_take_difficulty"];
/// The reached mark of a leader's civilization of any of the scenario's, none (-3) or random (-2).
const NO_CIV: Placed = Placed("leader-civilization");

pub fn world(cx: &mut Cx) -> SetupWorld {
    if let Some(w) = cx.ctx.get::<SetupWorld>() {
        return w.clone();
    }
    let mut counts: Vec<i64> = real_biq::counts("RACE").to_vec();
    counts.sort_unstable();
    counts.dedup();
    if counts.is_empty() {
        counts.push(32);
    }
    let count = cx.rng.choice(&counts);
    let mut difficulties: Vec<i64> = real_biq::counts("DIFF").iter().copied().filter(|n| *n > 0).collect();
    if difficulties.is_empty() {
        difficulties.push(8);
    }
    let difficulties = cx.rng.choice(&difficulties);
    // A scenario's leaders are its players, one each (the screen reads the one after the human's for
    // each other player, 0x00585842, unchecked against their count); some scenarios have none. The lists
    // that a scenario's leaders shape run only where one is the human's (player_setup_load_art).
    let led = LED.contains(&cx.ctx.function.as_str());
    let n = if led { *cx.rng.choice_ref(&[3usize, 9]) } else { *cx.rng.choice_ref(&[0usize, 3, 9]) };
    let map = if n > 0 { n as i64 } else { cx.rng.choice(&[2, 4, 8, 9, 16, 31]) };
    // The first human's (read_leaders makes the first record human where none is: -1 only without them).
    let human = if n == 0 { -1 } else { cx.rng.randrange_to(n as i64) };
    let leaders: Vec<(i64, i64)> = (0..n)
        .map(|k| {
            let k = k as i64;
            let is_human = i64::from(k == human || (k > human && cx.rng.random() < 0.3));
            let civ = match cx.rng.randrange_to(5) {
                0 => -3,
                1 => -2,
                _ => cx.rng.randrange(1, count),
            };
            (is_human, civ)
        })
        .collect();
    let listing = LISTING.contains(&cx.ctx.function.as_str());
    let civs: Vec<i64> = (0..31)
        .map(|_| {
            if listing {
                -1
            } else {
                match cx.rng.randrange_to(4) {
                    0 => 0,
                    1 => count,
                    _ => cx.rng.randrange(1, count),
                }
            }
        })
        .collect();
    let w = SetupWorld { count, difficulties, map, human, leaders, civs };
    cx.ctx.set(w.clone());
    w
}

/// Victory conditions as the screen holds them (its 0x2e30, the GAME section's 0x7c to 0xac, the victory
/// point limit to the gold for a capture): a scenario's GAME record's, which its reader takes unchecked
/// (biq_game_setup_read, 0x005e26e0: only the start date is clamped), mostly the values the install's
/// scenarios hold and now and then any; or a person's, which the limits popup clamps to its table's
/// range under the default rules (player_setup_input.cpp, limits).
pub fn victory(cx: &mut Cx) -> Vec<i64> {
    const TYPED: [(i64, i64); 13] = [
        (1000, 1000000),
        (1, 10),
        (2000, 50000),
        (5000, 500000),
        (15, 100),
        (15, 100),
        (0, 100),
        (0, 100),
        (0, 100),
        (0, 1000),
        (0, 100),
        (0, 10000),
        (0, 10000),
    ];
    let real = [
        cx.rng.choice(&[0, 20000, 50000]),
        cx.rng.randrange(1, 11),
        cx.rng.choice(&[20000, 100000]),
        cx.rng.choice(&[100000, 200000]),
        cx.rng.choice(&[0, 66]),
        cx.rng.choice(&[0, 66]),
        cx.rng.randrange_to(26),
        cx.rng.randrange(5, 11),
        cx.rng.randrange_to(6),
        100,
        cx.rng.randrange_to(31),
        cx.rng.choice(&[0, 1000]),
        cx.rng.choice(&[0, 100]),
    ];
    real.iter()
        .zip(TYPED)
        .map(|(&v, (lo, hi))| match cx.rng.randrange_to(10) {
            0 => cx.rng.randrange(lo, hi + 1),
            1 => cx.rng.randrange(i32::MIN as i64, i32::MAX as i64 + 1),
            _ => v,
        })
        .collect()
}

fn value(cx: &mut Cx, k: &Kind, edge: Option<usize>) -> R<Val> {
    let w = world(cx);
    match k.base {
        "setup-civ-count" => int(w.count),
        "setup-map-civs" => int(w.map),
        "setup-leader-count" => int(w.leaders.len() as i64),
        "setup-human" => int(w.human & M32),
        "setup-leader-list" => {
            if w.leaders.is_empty() {
                return int(0);
            }
            let mut data = Sparse::new(LEAD_SIZE * w.leaders.len());
            for (j, (human, civ)) in w.leaders.iter().enumerate() {
                // Whether it has its own name, the name and the gender (player_setup_load_art's).
                data.put(LEAD_SIZE * j + 4, &d(cx.rng.randrange_to(2)));
                data.put(LEAD_SIZE * j + 0xC, b"Abraham Lincoln\0");
                data.put(LEAD_SIZE * j + 0x38, &d(cx.rng.randrange_to(2)));
                data.put(LEAD_SIZE * j + 0x40, &d(cx.rng.choice(&[-2, 0, 3])));
                data.put(LEAD_SIZE * j + 8, &d(*human));
                data.put(LEAD_SIZE * j + 0x58, &d(*civ & M32));
            }
            let at = place_sparse(cx, &data)?;
            for j in 0..w.leaders.len() {
                ranges::reached(cx.st, Where::Address(at + (LEAD_SIZE * j) as i64 + 0x58), NO_CIV, 4);
            }
            int(at)
        }
        "setup-civilizations" => {
            let slots: &[(i64, &str)] = &[(0, "thiscall1"), (8, "civilization_adjective"), (0xC, "civilization_name"),
                (0x10, "civilization_leader_name"), (0x14, "civilization_leader_title"), (0x18, "civilization_noun")];
            let vtable = table(cx, slots)?;
            let mut data = Sparse::new(RACE_SIZE * w.count as usize);
            for j in 0..w.count as usize {
                let at = RACE_SIZE * j;
                data.put(at, &d(vtable));
                data.put(at + 0x1C, b"Lincoln\0");
                data.put(at + 0x3C, b"President\0");
                data.put(at + 0x74, b"American\0");
                data.put(at + 0x9C, b"Civ\0");
                data.put(at + 0xC4, b"Americans\0");
                data.put(at + 0x910, &d(cx.rng.randrange_to(2)));
            }
            int(place_sparse(cx, &data)?)
        }
        "setup-difficulty-count" => int(w.difficulties),
        "setup-difficulties" => {
            let real = real_biq::first_file_records("DIFF");
            let mut data = Vec::new();
            for j in 0..w.difficulties as usize {
                data.extend(if real.is_empty() { vec![0; 0x7C] } else { real_biq::memory("DIFF", &real[j % real.len()]) });
            }
            int(place_bytes(cx, &data)?)
        }
        "setup-civ-limit" => int(w.count),
        "setup-entered-names" => {
            let mut data = Sparse::new(0x5000);
            let shown: [&[u8]; 5] = [b"Leader\0", b"Republic\0", b"Noun\0", b"Adj\0", b"Chief\0"];
            let other: [&[u8]; 5] = [b"Lincoln\0", b"Civ\0", b"Americans\0", b"American\0", b"President\0"];
            for k in 0..5 {
                let text: &[u8] = match cx.rng.randrange_to(3) {
                    0 => shown[k],
                    1 => other[k],
                    _ => b"Someone\0",
                };
                data.put(0x1000 * k, text);
            }
            Ok(Val::Bytes(data))
        }
        "setup-limit-entry" => {
            let mut data = Sparse::new(0x10);
            let text: &[u8] = cx.rng.choice_ref(&[&b"0\0"[..], b"00\0", b"7\0", b"150\0", b"5000\0", b"2000000\0", b"-3\0", b"abc\0", b"\0"]);
            data.put(0, text);
            Ok(Val::Bytes(data))
        }
        "setup-civs" => int(place_bytes(cx, &words(&w.civs))?),
        "setup-custom-leader" => {
            let mut leader = Sparse::new(0xB8);
            leader.put(0, b"Leader\0");
            leader.put(0x60, b"Noun\0");
            leader.put(0xB0, &d(cx.rng.randrange_to(2)));
            int(place_sparse(cx, &leader)?)
        }
        "setup-new-game" => {
            let mut data = Sparse::new(0x260);
            data.put(0x8, &d(cx.rng.randrange_to(8)));
            data.put(0xC, &d(cx.rng.randrange_to(0x80000)));
            let civ = |cx: &mut Cx| match cx.rng.randrange_to(5) {
                0 => -1,
                1 => 0,
                2 => w.count,
                _ => cx.rng.randrange(1, w.count),
            };
            let factions: Vec<i64> = (0..31).map(|_| civ(cx)).collect();
            let finals: Vec<i64> = (0..31).map(|_| civ(cx)).collect();
            data.put(0x10, &words(&factions));
            data.put(0x1E4, &words(&finals));
            Ok(Val::Bytes(data))
        }
        "setup-game-rules" => {
            let mut data = Sparse::new(0xB0);
            let e = edge_or_randrange(cx, edge, 4) as i64;
            data.put(0, &words(&[e & 1, e >> 1]));
            data.put(0x14, &d(cx.rng.randrange_to(438794)));
            let victory = victory(cx);
            data.put(0x7C, &words(&victory));
            Ok(Val::Bytes(data))
        }
        "player-setup-memory" => int(place(cx, 0x6CA34)?),
        "player-setup-picker-memory" => int(place(cx, 0x34D8)?),
        _ => unreachable!("player_setup has no kind {}", k.base),
    }
}

/// The game popup's script (slot 0x170) of the limits' popup, END_GAME_LIMITS: its 14 choices, 0 to 13, a
/// limit each (the command's switch, 0x00584118), and its closing (-1, its Cancel or Escape) as often as
/// half of them, so that the popup's loop, which shows it until it is closed, ends; as popup_show's stub
/// answers from what a popup's list was given.
fn callbacks() -> Vec<(String, Guest)> {
    let answers: Vec<i64> = (0..14).chain(std::iter::repeat(-1).take(7)).collect();
    let mut lines = vec![
        format!("lea eax, [ecx+{POPUP_CHOICES_AT:#x}]"),
        format!("mov dword ptr [{POPUP_CHOICES_LIST:#x}], eax"),
        format!("mov dword ptr [{SLOT_POPUP_CHOICES:#x}], {}", answers.len()),
    ];
    for (k, v) in answers.iter().enumerate() {
        lines.push(format!("mov dword ptr [{:#x}], {v}", SLOT_POPUP_CHOICES + 4 + 4 * k as i64));
    }
    lines.push("ret 24".to_owned());
    let lines: Vec<&str> = lines.iter().map(String::as_str).collect();
    vec![("limits_script".to_owned(), g(6, rl(&lines)).this())]
}

pub fn module() -> Module {
    let kinds = vec![
        KindDecl::new("setup-civ-count", 1),
        KindDecl::new("setup-map-civs", 1),
        KindDecl::new("setup-leader-count", 1),
        KindDecl::new("setup-human", 1),
        kind("setup-leader-list", 1, &[]).wide(),
        kind("setup-civilizations", 1, &["thiscall1", "civilization_adjective", "civilization_name",
            "civilization_leader_name", "civilization_leader_title", "civilization_noun"]).wide(),
        KindDecl::new("setup-difficulty-count", 1),
        KindDecl::new("setup-difficulties", 1).wide(),
        KindDecl::new("setup-civ-limit", 1),
        KindDecl::new("setup-entered-names", 1),
        KindDecl::new("setup-limit-entry", 1),
        KindDecl::new("setup-civs", 1),
        KindDecl::new("setup-custom-leader", 1),
        KindDecl::new("setup-new-game", 1),
        KindDecl::new("setup-game-rules", 4),
        KindDecl::new("player-setup-memory", 1).wide(),
        KindDecl::new("player-setup-picker-memory", 1).wide(),
    ];
    let mut m = common::module("player_setup", kinds, |cx, k: &Kind, edge| {
        begin(cx, k);
        value(cx, k, edge)
    });
    m.stubs = Some(|| Contribution { module: "ui.player_setup", callbacks: callbacks(), ..Contribution::default() });
    m
}
