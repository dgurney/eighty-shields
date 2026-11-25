//! The victory status screen (civ3/ui/victory_status.cpp, victory_status_draw.cpp, histograph.cpp).
//!
//! - victory-status: the global victory_status as its set-up leaves it (victory_status_set_up): its
//!   vtable's slots, its surface, fonts, two backgrounds' sizes, its page, the graph's axis and the
//!   span of the history it covers, the ranking's scroll, its scroll bar, close button and pickers;
//!   over the history's turns and the players' values it shows (their scores and parts, victory
//!   points by source, culture, the cities they lost), the game's victories and the scenario's
//!   alliances. The first page's drawing has a city world (city_queries) under it, as do the
//!   functions of its rows.
//! - victory-status-picker: its pages' picker, or now and then the other, which nothing makes.
//! - victory-status-key, -character, -button, -bar-id, -position, -wheel, -x, -y: what its slots
//!   are called with: the keys and characters its key slots test, ids of its buttons, a scroll
//!   bar's position, the wheel's notches.
//! - victory-status-row, -line, -left, -top: its rows' y (a dword the rows add to), the text's
//!   height and the background's place, as the first page's drawing passes them.
//! - victory-status-values, victory-status-out: the leaders' 37 values (the players' in the game,
//!   then the alliances', 0) and an output dword.
//! - histograph-*: the graph's and its rows' arguments, as the drawing (0x00545ab1) and the
//!   replay's screen (0x0058e2c4, 0x0058e80e, 0x0058fe6a) pass them: the span, the surface, the
//!   place and size, plain or not, a turn of the history and the next one's key, the weights; and
//!   two entries of the ranking (histograph-pair), which qsort compares.
//! - kings-player: a player of a units' world (unit_queries), whose kings count.

use civ3_gen::args::{Kind, Val};
use civ3_gen::harness::GenError;
use civ3_gen::state::Sparse;
use civ3_gen_checks::invariants;
use civ3_gen_controls::engine_choice_draw::surface_bytes;
use civ3_gen_controls::ui_parts::{begin, font_with};
use civ3_gen_core::registry::{Hook, KindDecl, Module, Phase};
use civ3_gen_engine::common::{self, *};
use civ3_gen_engine::drawing;
use civ3_gen_cities::city_turn;
use civ3_gen_units::city_queries as cq;
use civ3_gen_units::unit_queries as uq;
use civ3_gen_units::{place as place_bytes, place_sparse, read32};
use civ3_gen_world::cx::Cx;

const SIZE: usize = 0x8A18;
const SURFACE: usize = 0x274;
const FONTS: usize = 0x574;
const STATUS_ART: usize = 0x588;
const HISTOGRAPH_ART: usize = 0x5B4;
const SPRITE_SIZE: usize = 0x2C;
const SPRITE_WIDTH: usize = 0x18;
const AXIS: usize = 0x5E0;
/// Its page (VictoryStatus::page), which the replay screen's picker sets as the histograph's measure.
pub const PAGE: usize = 0x5E4;
const RANGE: usize = 0x5E8;
const KEY_AFTER: usize = 0x5F0;
const SCROLL: usize = 0x5F4;
const SCROLL_BAR: usize = 0x5F8;
// The scroll bar's range (scroll_bar.h's minimum and maximum).
const BAR_RANGE: usize = 0x580;
const BAR_POSITION: usize = 0x58C;
const CLOSE_BUTTON: usize = 0x19B8;
const TURN_SCORES: usize = 0x208C;
const GAME_OVER: usize = 0x208D;
const PICKERS: usize = 0x2090;
const PICKER_SIZE: usize = 0x34C4;
// A picker's (picker.h): its flags, its choice, its drop list's vbptr, form and part, the rows'
// count, and the victory status's own fields after it.
const PICKER_FLAGS: usize = 0x5;
const PICKER_CHOSEN: usize = 0x1C;
const DROP_VBPTR: i64 = 0x2DBC;
const DROP_FORM: i64 = DROP_VBPTR + 0x64;
const DROP_PART: i64 = DROP_VBPTR + 0x5DC;
const PICKER_SCREEN: usize = 0x34BC;
const PICKER_WHICH: usize = 0x34C0;

// The history (score.h): its players' bits and its turns, each a HistoryTurn.
const HISTORY_TURN_COUNT: i64 = 0x1C;
const HISTORY_PLAYERS: i64 = 0x20;
const HISTORY_FIRST: i64 = 0x24;
const HISTORY_LAST: i64 = 0x28;
const TURN_SIZE: usize = 0x28;
const TURN_NEXT: i64 = 4;
const TURN_TURN: i64 = 8;
const TURN_YEAR: i64 = 0xC;

// A city's name and its culture of each player (city.h).
const CITY_NAME: i64 = 0x1E0;
const CITY_CULTURE: i64 = 0x140;

// The players' fields (player.h) that the screen reads.
const PLAYER_SIZE: i64 = invariants::PLAYER_SIZE;
const PLAYER_ID: i64 = 0x1C;
const PLAYER_RACE: i64 = 0x20;
const PLAYER_SCORE: i64 = 0x4C;
const PLAYER_FUTURE_TECHS: i64 = 0x104;
const PLAYER_SCORE_PARTS: i64 = 0x11B8;
const PLAYER_VICTORY_POINTS: i64 = 0x11CC;
const PLAYER_CITIES_LOST: i64 = 0x15B4;
const PLAYER_POINT_SOURCES: i64 = 0x15B8;
const PLAYER_SPACESHIP_PARTS: i64 = 0x15FC;
const PLAYER_CULTURE_TOTAL: i64 = 0x181C + 0x20;
// The game's (game.h).
const GAME_FLAGS: i64 = 0x24;
const GAME_DEBUG_BITS: i64 = 0x28;
const GAME_DIFFICULTY: i64 = 0x2C;
const GAME_END_KIND: i64 = 0x48;
const GAME_TURN: i64 = 0x54;
const GAME_PLAYER_BITS: i64 = 0x68;
const GAME_VICTORY_POINT_LIMIT: i64 = 0x268;
const GAME_TURN_LIMIT: i64 = 0x26C;
const GAME_CONDITIONS: i64 = 0x340;
// The scenario's GAME record (biq/game_rules.h): its playable civilizations and their alliances.
const SETUP_PLAYABLE: i64 = 0x8;
const SETUP_ALLIANCES: i64 = 0xC;
const SETUP_PLAYABLE_COUNT: i64 = 0x10;
const SETUP_ALLIANCE_NAMES: i64 = 0x1504;

// The victories and losses of Game::flags (victory_status_text.h).
const VICTORIES: [i64; 6] = [0x1, 0x2, 0x4, 0x8, 0x10, 0x10000];
const LOSSES: [i64; 3] = [0x400, 0x800, 0x1000];
const POINT_GAMES: [i64; 3] = [0x2000, 0x4000, 0x20000];

// The entries of the leaders' counts: the 32 players', then the alliances' (32 to 36), whose ids
// the leaders' loop (0x005441d1), the domination's and the culture's read where a player's id is,
// past the players: bytes of saved_search_folder (the file dialogs' last folder, 0x00a94b20, its
// bytes 0x14 to 0x17) and four dwords of the governor (0x00a95910, its 0x1308, 0x33ec, 0x54d0
// and 0x75b4), which hold what those set: any dword.
const ENTRIES: i64 = 37;

// The graph's places and sizes, the drawing's (0x00545a9a) and the replay's (0x0058e29d).
const DRAW_GRAPH: [i64; 4] = [0x8E, 0x5F, 0x25B, 0x23B];
const REPLAY_GRAPH: [i64; 4] = [0xA6, 0x1D4, 0x140, 0xD0];

/// The functions that draw the first page or its rows, which read a city world's cities, units and map.
const CITY_READERS: &[&str] = &["victory_status_draw", "victory_status_draw_domination", "victory_status_draw_culture"];

/// The world of the state, made once.
struct Made {
    screen: i64,
    turns: Vec<i64>,
    years: bool,
}

/// Who calls the graph: the drawing, or the replay's screen (plain, at the surface's origin).
struct Caller {
    replay: bool,
    surface: i64,
}

/// The fraction of a row that is the next turn's, the second weight; the first is the rest.
struct Weights {
    next: f32,
    given: usize,
}

/// The players the world puts in the game: the barbarians and some of the others; the screen
/// player among them.
fn players_in_game(cx: &mut Cx) -> (i64, Vec<i64>) {
    // The graph's own tests take up to 24: a bound of the tester's, not the game's, whose reference stops at its
    // block limit (engine's MAX_BLOCKS) before it draws 571 rows of each of 31 civilizations' two turns. The
    // drawing's tests, which have the graph too, reach all 31.
    let most = if cx.ctx.function == "histograph_draw_graph" { 25 } else { 32 };
    // 0x00542dcd only creates the scrollbar with more than 16 listed players.
    let many = cx.rng.random() < 0.3 || cx.ctx.function == "victory_status_scroll_dragged";
    let n = if many { cx.rng.randrange(17, most) } else { cx.rng.randrange(2, 9) };
    let mut ids: Vec<i64> = (1..32).collect();
    // A random choice of n of the 31.
    for k in 0..ids.len() {
        let j = cx.rng.randrange(k as i64, ids.len() as i64) as usize;
        ids.swap(k, j);
    }
    let mut chosen: Vec<i64> = ids[..n as usize].to_vec();
    chosen.sort_unstable();
    let bits = chosen.iter().fold(1i64, |b, p| b | 1 << p);
    (bits, chosen)
}

/// The players' fields that the screen reads, of every player: what a game's turns leave in them.
fn player_values(cx: &mut Cx, parts: i64) -> R<()> {
    let players = cx.places["players"];
    for p in 0..32 {
        let at = players + PLAYER_SIZE * p;
        // The score that the turns average (player.h's score, a float of the averages).
        let score = cx.rng.choice(&[0.0f32, 1.5, 47.25, 127.0, 455.9, 1203.5]);
        cx.st.write(at + PLAYER_SCORE, &score.to_le_bytes());
        for k in 0..4 {
            let v = cx.rng.choice(&[0.0f32, 0.25, 3.5, 12.75, 81.0]);
            cx.st.write(at + PLAYER_SCORE_PARTS + 4 * k, &v.to_le_bytes());
        }
        for k in 0..4 {
            cx.st.write32(at + PLAYER_VICTORY_POINTS + 4 * k, cx.rng.choice(&[0, 0, 3, 40, 250]));
            cx.st.write32(at + PLAYER_POINT_SOURCES + 4 * k, cx.rng.choice(&[0, 0, 5, 60]));
        }
        cx.st.write32(at + PLAYER_CITIES_LOST, cx.rng.choice(&[0, 0, 1, 4]));
        // Its future techs, which the turn's score adds (score::turn_score) and no branch here reads: none, as
        // the record of real games has.
        cx.st.write32(at + PLAYER_FUTURE_TECHS, 0);
        cx.st.write32(at + PLAYER_CULTURE_TOTAL, cx.rng.choice(&[0, 10, 900, 12000]));
        // Its spaceship's parts, a count of each of the scenario's (player.h).
        let mut counts = Vec::new();
        for _ in 0..parts.max(1) {
            counts.extend_from_slice(&(cx.rng.choice(&[0, 0, 1, 2]) as i16).to_le_bytes());
        }
        let at_parts = place_bytes(cx, &counts)?;
        cx.st.write32(at + PLAYER_SPACESHIP_PARTS, at_parts);
    }
    stray_ids(cx);
    Ok(())
}

/// The dwords that the counts' loops read as the alliances' entries' ids (ENTRIES): any dword.
fn stray_ids(cx: &mut Cx) {
    let players = cx.places["players"];
    for k in 32..ENTRIES {
        let any = cx.rng.getrandbits(32);
        let v = cx.rng.choice(&[0, 0, 1, 0x5C3A, 0x7365_7661, any]);
        cx.st.write32(players + PLAYER_SIZE * k + PLAYER_ID, v);
    }
}

/// The game's victories (most of them, as a standard game's), its losses now and then, and the games of
/// victory points; its limits and conditions; the scenario's spaceship parts.
fn game_values(cx: &mut Cx) -> R<i64> {
    let game = cx.places["game"];
    let mut flags = 0;
    for v in VICTORIES {
        if cx.rng.random() < 0.7 {
            flags |= v;
        }
    }
    for v in LOSSES {
        if cx.rng.random() < 0.15 {
            flags |= v;
        }
    }
    if cx.rng.random() < 0.25 {
        flags |= cx.rng.choice(&POINT_GAMES);
    }
    cx.st.write32(game + GAME_FLAGS, flags);
    cx.st.write32(game + GAME_DIFFICULTY, cx.rng.randrange_to(6));
    // The debug bits (the debug mode's; 4 shows every civilization outside a network game, 8 and 4 the
    // network's own clear).
    cx.st.write32(game + GAME_DEBUG_BITS, cx.rng.choice(&[0, 0, 0, 1, 4, 5, 0xC]));
    cx.st.write32(game + GAME_TURN, cx.rng.randrange_to(541));
    let end = cx.rng.choice(&[-1, -1, -1, 0, 5]);
    // MainScreen's retire command sets end_retirement (0x004e0292).
    let end = if cx.ctx.function == "victory_status_scroll_dragged" { 6 } else { end };
    cx.st.write32(game + GAME_END_KIND, end);
    cx.st.write32(game + GAME_VICTORY_POINT_LIMIT, cx.rng.choice(&[50000, 1000, 10000]));
    cx.st.write32(game + GAME_TURN_LIMIT, cx.rng.choice(&[540, 200]));
    for k in 0..11 {
        cx.st.write32(game + GAME_CONDITIONS + 4 * k, cx.rng.choice(&[0, 0, 1, 10, 66, 20000]));
    }
    // The spaceship's parts (the RULE's count of SPACESHIP_PARTS, ten in the rules) and the count of each
    // its race needs.
    let parts = cx.rng.choice(&[0, 10, 10, 3]);
    let needed: Vec<i64> = (0..parts.max(1)).map(|_| cx.rng.randrange(1, 4)).collect();
    let at = place_bytes(cx, &words(&needed))?;
    cx.st.write32(cx.places["scenario_spaceship_parts"], at);
    cx.st.write32(cx.places["scenario_spaceship_part_count"], parts);
    Ok(parts)
}

/// The scenario's GAME record's playable civilizations and alliances, of the players' races: none (no
/// alliances), or each race's alliance 0 to 4, now and then; and whether the alliances win together.
fn alliances(cx: &mut Cx) -> R<()> {
    let setup = cx.places["game_setup"];
    let players = cx.places["players"];
    let allied = cx.rng.random() < 0.35;
    if !allied {
        cx.st.write32(setup + SETUP_PLAYABLE_COUNT, 0);
        cx.st.write32(cx.places["game_setup_alliance_victory_type"], 0);
        return Ok(());
    }
    // The civilizations' races (the barbarians', 0, is no playable one).
    let mut races: Vec<i64> = (1..32).map(|p| read32(cx.st, players + PLAYER_SIZE * p + PLAYER_RACE)).collect();
    races.sort_unstable();
    races.dedup();
    let alliance: Vec<i64> = races.iter().map(|_| cx.rng.choice(&[0, 1, 1, 2, 3, 4])).collect();
    let at_races = place_bytes(cx, &words(&races))?;
    let at_alliances = place_bytes(cx, &words(&alliance))?;
    cx.st.write32(setup + SETUP_PLAYABLE, at_races);
    cx.st.write32(setup + SETUP_ALLIANCES, at_alliances);
    cx.st.write32(setup + SETUP_PLAYABLE_COUNT, races.len() as i64);
    cx.st.write32(cx.places["game_setup_alliance_victory_type"], cx.rng.choice(&[0, 1, 1]));
    for a in 0..5 {
        let name = format!("Alliance {a}\0");
        cx.st.write(setup + SETUP_ALLIANCE_NAMES + 0x100 * a, name.as_bytes());
    }
    Ok(())
}

/// The history's turns, from the first the game recorded: each its turn and year (increasing), and
/// its entries' players (those the history counts) with their power, score, culture and victory
/// points. The history counts the players it has seen; the barbarians mostly not.
fn history(cx: &mut Cx, bits: i64) -> R<Vec<i64>> {
    let h = cx.places["history"];
    let counted = if cx.rng.random() < 0.8 { bits & !1 } else { bits };
    let n = cx.rng.randrange(1, 9);
    let first_turn = cx.rng.choice(&[0, 0, 12]);
    // Its years: the date's, but 1 for the year 0 (score.h), so that turns a year apart from -2 or 0 have two
    // of the year 1.
    let mut year = cx.rng.choice(&[-4000, -3950, 1850, -2, 0]);
    let entries: Vec<i64> = (0..32).filter(|p| counted & 1 << p != 0).collect();
    let mut turns = Vec::new();
    for k in 0..n {
        let count = entries.len() as i64;
        let mut arrays = Vec::new();
        for a in 0..5 {
            let v: Vec<i64> = if a == 0 { entries.clone() } else { (0..count).map(|_| cx.rng.choice(&[0, 0, 7, 120, 3000])).collect() };
            arrays.push(place_bytes(cx, &words(&v))?);
        }
        let mut t = Sparse::new(TURN_SIZE);
        t.put(0, &d(cx.places["history_turn_vtable"]));
        t.put(TURN_TURN as usize, &words(&[first_turn + k, if year == 0 { 1 } else { year }, count]));
        t.put(0x14, &words(&arrays));
        turns.push(place_sparse(cx, &t)?);
        year += if year > -10 && year < 10 { 1 } else { cx.rng.choice(&[50, 25, 1, 20]) };
    }
    for k in 0..turns.len() {
        let next = turns.get(k + 1).copied().unwrap_or(0);
        cx.st.write32(turns[k] + TURN_NEXT, next);
    }
    cx.st.write32(h + HISTORY_TURN_COUNT, n);
    cx.st.write32(h + HISTORY_PLAYERS, counted);
    cx.st.write32(h + HISTORY_FIRST, turns[0]);
    cx.st.write32(h + HISTORY_LAST, *turns.last().unwrap());
    Ok(turns)
}

/// A light world of players: their ids, races and contacts both ways, the screen player among those in
/// the game (one of the first four, whose cities a city world makes).
fn players(cx: &mut Cx, bits: i64, chosen: &[i64], city_world: bool) -> R<i64> {
    uq::player_ids(cx);
    let players = cx.places["players"];
    // A city world keeps the races its units' world gave the first four (unit_queries::players), and the
    // others' are of its scenario's civilizations.
    let civs = if city_world { cx.st.read_word32(cx.places["scenario_civilization_count"]).unwrap_or(9).max(2) } else { 9 };
    for p in if city_world { 4 } else { 0 }..32 {
        let race = if p == 0 { 0 } else { cx.rng.randrange(1, civs) };
        cx.st.write32(players + PLAYER_SIZE * p + PLAYER_RACE, race);
    }
    let m = invariants::contacts(cx.rng, &mut |_| 0, 0.6, invariants::PLAYERS);
    let rows: Vec<usize> = (0..invariants::PLAYERS).collect();
    for (p, row) in m.iter().enumerate() {
        cx.st.write(players + PLAYER_SIZE * p as i64 + invariants::PLAYER_CONTACT, &words(row));
    }
    invariants::toward(cx.st, players, invariants::PLAYER_CONTACT, &m, &rows, 4);
    // The screen player, now and then out of the game, as the end of a game it lost shows the screen.
    let sp = cx.rng.choice(chosen);
    let bits = if cx.rng.random() < 0.1 { bits & !(1 << sp) } else { bits };
    cx.st.write32(cx.places["game"] + GAME_PLAYER_BITS, bits);
    cx.st.write32(cx.places["screen_player"], sp);
    Ok(sp)
}

/// The screen as the set-up leaves it, over its world.
fn screen(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    if let Some(m) = cx.ctx.get::<Made>() {
        return Ok(m.screen);
    }
    let a = cx.places["victory_status"];
    let city_world = CITY_READERS.contains(&cx.ctx.function.as_str());
    let (bits, chosen) = if city_world {
        // The city world's players (the first four, whose cities and units it makes) and now and then more.
        let mut bits = 0xF;
        let share = if cx.rng.random() < 0.3 { 0.75 } else { 0.1 };
        for p in 4..32 {
            if cx.rng.random() < share {
                bits |= 1 << p;
            }
        }
        (bits, vec![1, 2, 3])
    } else {
        players_in_game(cx)
    };
    // The history keeps counting a player who has left the game.
    players(cx, bits, &chosen, city_world)?;
    let parts = game_values(cx)?;
    player_values(cx, parts)?;
    alliances(cx)?;
    let turns = history(cx, bits)?;
    // The GAME section's time scale, which the graph's dates are set by (date_set_turn).
    civ3_gen_rules::dates::timescale(cx.rng, cx.st, cx.places, None);
    let point_games = read32(cx.st, cx.places["game"] + GAME_FLAGS) & 0x26000 != 0;

    let mut data = Sparse::new(SIZE);
    // Its vtable: its modal loop keeps a function key now and then where it is shown (victory_status_run).
    let run = if cx.ctx.function == "victory_status_show" { "victory_status_run" } else { "window_run" };
    data.put(0, &d(table(cx, &[(0x4, "thiscall1"), (0x8, "thiscall0"), (0x110, run), (0x124, "thiscall0")])?));
    data.put(SURFACE, &surface_bytes(cx, None)?);
    for k in 0..5 {
        data.put(FONTS + 4 * k, &d(font_with(cx, false)?));
    }
    // The backgrounds, the screen's size where their files were read (else none: a missing file leaves the
    // sprite's 0s).
    for at in [STATUS_ART, HISTOGRAPH_ART] {
        let mut sprite = vec![0u8; SPRITE_SIZE];
        sprite[..4].copy_from_slice(&d(cx.places["sprite_vtable"]));
        let (w, h) = *cx.rng.choice_ref(&[(1024, 768), (1024, 768), (0, 0)]);
        sprite[SPRITE_WIDTH..SPRITE_WIDTH + 8].copy_from_slice(&words(&[w, h]));
        data.put(at, &sprite);
    }
    // The page (the picker's pages: the victory points' only in their games) and the graph's axis, which only
    // its M key turns to years (in a game counted in years).
    let pages = if point_games { 5 } else { 4 };
    let page = edge.map_or_else(|| cx.rng.randrange_to(pages), |e| (e as i64) % pages);
    // 0x0054597f closes the scrollbar on the status page.
    let page = if cx.ctx.function == "victory_status_scroll_dragged" { page.max(1) } else { page };
    data.put(PAGE, &d(page));
    let years = cx.rng.random() < 0.25;
    if years {
        cx.st.write32(cx.places["game_setup_time_unit"], 0);
    } else {
        cx.st.write32(cx.places["game_setup_time_unit"], cx.rng.choice(&[0, 0, 1]));
    }
    data.put(AXIS, &d(i64::from(years)));
    let field = if years { TURN_YEAR } else { TURN_TURN };
    let from = read32(cx.st, turns[0] + field);
    let to = read32(cx.st, turns[turns.len() - 1] + field);
    data.put(RANGE, &words(&[from, to]));
    data.put(KEY_AFTER, &d(0));
    // The ranking's scroll, within the bar's range where the set-up made the bar.
    let listed = (1..32).filter(|p| bits & 1 << p != 0).count() as i64;
    let scrolls = listed > 16;
    cx.st.write(cx.places["victory_status_scrolls"], &[u8::from(scrolls)]);
    let scroll = if scrolls { cx.rng.randrange_to(listed - 15) } else { 0 };
    data.put(SCROLL, &d(scroll));
    let bar = table(cx, &[(0x4, "thiscall1"), (0x8, "thiscall0"), (0x124, "thiscall0")])?;
    data.put(SCROLL_BAR, &d(bar));
    data.put(SCROLL_BAR + BAR_RANGE, &words(&[0, if scrolls { listed - 16 } else { 0 }]));
    let button = table(cx, &[(0x4, "thiscall1"), (0x8, "thiscall0")])?;
    data.put(CLOSE_BUTTON, &d(button));
    data.put(TURN_SCORES, &[u8::from(cx.rng.random() < 0.3)]);
    // After retirement the setup counts every civilization in the history
    // even when the screen's player has not met it (0x00542d97).
    let game_over = cx.rng.random() < 0.2 || cx.ctx.function == "victory_status_scroll_dragged";
    data.put(GAME_OVER, &[u8::from(game_over)]);
    // Its pickers, each as the constructor made it (its drop list's vbtable placing the list's form and part),
    // the first as the set-up made it.
    let vbtable = place_bytes(cx, &words(&[-4, DROP_FORM - DROP_VBPTR, DROP_PART - DROP_VBPTR]))?;
    let form = table(cx, &[(4, "thiscall1"), (8, "thiscall0")])?;
    for k in 0..2 {
        let at = PICKERS + PICKER_SIZE * k;
        data.put(at, &d(cx.places["victory_status_picker_vtable"]));
        data.put(at + PICKER_FLAGS, &[0]);
        data.put(at + DROP_VBPTR as usize, &d(vbtable));
        data.put(at + DROP_FORM as usize, &d(form));
        data.put(at + PICKER_CHOSEN, &d(if k == 0 { page } else { -1 }));
        data.put(at + PICKER_SCREEN, &d(if k == 0 { a } else { 0 }));
        data.put(at + PICKER_WHICH, &d(0));
    }
    cx.st.write_sparse(a, &data);
    cx.st.write32(cx.places["screen_width"], 1024);
    cx.st.write32(cx.places["screen_height"], 768);
    // The backgrounds that the set-up reads (pcx_read's stub's picture, front_end::picture).
    if matches!(cx.ctx.function.as_str(), "victory_status_set_up" | "victory_status_show") {
        crate::front_end::picture(cx)?;
    }
    cx.ctx.set(Made { screen: a, turns, years });
    Ok(a)
}

/// The graph's caller, chosen once: the drawing mostly, else the replay's screen, whose surface is its
/// own.
fn caller(cx: &mut Cx) -> R<(bool, i64)> {
    if let Some(c) = cx.ctx.get::<Caller>() {
        return Ok((c.replay, c.surface));
    }
    let a = screen(cx, None)?;
    let replay = cx.rng.random() < 0.3;
    let surface = if replay {
        let bytes = surface_bytes(cx, None)?;
        place_bytes(cx, &bytes)?
    } else {
        a + SURFACE as i64
    };
    cx.ctx.set(Caller { replay, surface });
    Ok((replay, surface))
}

/// The graph's place and size of the caller: x, y, width, rows.
fn geometry(cx: &mut Cx) -> R<[i64; 4]> {
    Ok(if caller(cx)?.0 { REPLAY_GRAPH } else { DRAW_GRAPH })
}

/// A turn's key by the screen's axis: its turn, or its year.
fn key(cx: &mut Cx, turn: i64) -> i64 {
    let years = cx.ctx.get::<Made>().unwrap().years;
    read32(cx.st, turn + if years { TURN_YEAR } else { TURN_TURN }) as i32 as i64
}

/// The graph's span: the drawing's, the screen's range (the history's first turn to its last, as the
/// show sets it, or converted by the axis's key); the replay's, from 0 to the number of the log's turn
/// shown, or to 0 where that is not past 0 (0x0058e2aa; replay_screen_draw's, civ3/ui/replay_screen_draw.cpp),
/// whatever the axis.
fn span_end(cx: &mut Cx, to: bool) -> R<i64> {
    let a = screen(cx, None)?;
    let replay = caller(cx)?.0;
    let turns = cx.ctx.get::<Made>().unwrap().turns.clone();
    if !replay {
        return Ok(read32(cx.st, a + RANGE as i64 + if to { 4 } else { 0 }) as i32 as i64);
    }
    if !to {
        return Ok(0);
    }
    let t = cx.rng.choice(&turns);
    Ok((read32(cx.st, t + TURN_TURN) as i32 as i64).max(0))
}

/// A turn of the history for a row: the one it starts in.
fn row_turn(cx: &mut Cx) -> R<i64> {
    screen(cx, None)?;
    let turns = cx.ctx.get::<Made>().unwrap().turns.clone();
    let t = cx.rng.choice(&turns);
    cx.ctx.set(RowTurn(t));
    Ok(t)
}

struct RowTurn(i64);

/// The row's key of the next turn (the graph's): the next turn's key by the axis, or the turn's own
/// where it is the last.
fn next_key(cx: &mut Cx) -> R<i64> {
    let t = match cx.ctx.get::<RowTurn>() {
        Some(t) => t.0,
        None => row_turn(cx)?,
    };
    let next = read32(cx.st, t + TURN_NEXT);
    Ok(if next != 0 { key(cx, next) } else { key(cx, t) })
}

/// The row's weights: the turn's share and the next turn's, the place's fraction between them (the
/// graph's 1 - fraction and fraction, each a float), 1 and 0 for the last turn.
fn weight(cx: &mut Cx) -> R<i64> {
    let t = match cx.ctx.get::<RowTurn>() {
        Some(t) => t.0,
        None => row_turn(cx)?,
    };
    if cx.ctx.get::<Weights>().is_none() {
        let last = read32(cx.st, t + TURN_NEXT) == 0;
        let next = if last { 0.0 } else { cx.rng.choice(&[0.0f32, 0.25, 0.5, 0.75, 0.1, 1.0 / 3.0, 0.999]) };
        cx.ctx.set(Weights { next, given: 0 });
    }
    let w = cx.ctx.get::<Weights>().unwrap();
    let (next, given) = (w.next, w.given);
    cx.ctx.set(Weights { next, given: given + 1 });
    let v = if given == 0 { 1.0f32 - next } else { next };
    Ok(i64::from(v.to_bits()))
}

/// Two entries of the ranking, as its qsort passes them: in its array of (civilization, value),
/// whose values are scores averaged or summed, real scores or victory points, often equal.
fn pair(cx: &mut Cx) -> R<i64> {
    let player = cx.rng.randrange_to(32);
    let value = cx.rng.choice(&[0.0f32, 0.0, 1.5, 3.0, 47.25, 455.9, 1203.5, 2406.0]);
    let mut bytes = d(player).to_vec();
    bytes.extend_from_slice(&value.to_le_bytes());
    place_bytes(cx, &bytes)
}

/// The leaders' values: each player's in the game, 0 for the others and the alliances' entries, as the
/// first page fills them (0x005445ff and after).
fn values(cx: &mut Cx) -> R<i64> {
    screen(cx, None)?;
    let bits = read32(cx.st, cx.places["game"] + GAME_PLAYER_BITS);
    let first = cx.rng.randrange_to(2);
    let v: Vec<i64> = (0..ENTRIES)
        .map(|p| if p >= first && p < 32 && bits & 1 << p != 0 { cx.rng.choice(&[0, 0, 1, 3, 12, 250, 1800]) } else { 0 })
        .collect();
    place_bytes(cx, &words(&v))
}

/// A player of a units' world, of whose units some are kings (UnitType::king among the types'
/// abilities, unit_queries::unit_types).
fn kings_player(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    uq::make_world(cx, edge.map(|e| e % 2))?;
    let p = cx.rng.choice(&[0, 1, 2, 3, 3, 31]);
    Ok(cx.places["players"] + PLAYER_SIZE * p)
}

fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    match base {
        "victory-status" => int(screen(cx, edge)?),
        "victory-status-picker" => {
            let a = screen(cx, None)?;
            let k = edge.unwrap_or_else(|| usize::from(cx.rng.random() < 0.1));
            // The axis's picker as its choice would leave it, were it made: its which and screen.
            if k == 1 {
                let at = a + (PICKERS + PICKER_SIZE) as i64;
                cx.st.write32(at + PICKER_WHICH as i64, 1);
                cx.st.write32(at + PICKER_SCREEN as i64, a);
                cx.st.write32(at + PICKER_CHOSEN as i64, cx.rng.randrange_to(2));
            }
            int(a + (PICKERS + PICKER_SIZE * k) as i64)
        }
        "victory-status-key" => int(wrapped_or_choice(cx, edge, &[0xD, 0x1B, 0x70, 0x76, 0x77, 0x7A, 0x7B, 0x41, 0x20, 0x26])),
        "victory-status-character" => int(wrapped_or_choice(cx, edge, &[b'M' as i64, b'm' as i64, b'S' as i64, b's' as i64, b't' as i64, b'T' as i64, 0, 0x41])),
        "victory-status-button" => int(edge_or_choice(cx, edge, &[0x1F, 0, 1])),
        "victory-status-bar-id" => int(0),
        "victory-status-position" => {
            let a = screen(cx, None)?;
            let most = read32(cx.st, a + (SCROLL_BAR + BAR_RANGE + 4) as i64);
            let before = read32(cx.st, a + SCROLL as i64);
            // 0x0060d6d9 only notifies the parent when the position changed.
            let next = cx.rng.randrange_to(most);
            let next = next + i64::from(next >= before);
            // The thumb's position is already clamped and stored at 0x0060d541.
            cx.st.write32(a + (SCROLL_BAR + BAR_POSITION) as i64, next);
            int(next)
        }
        // The wheel message carries ticks of 120. The JGL procedure
        // sign-extends its delta at 0x1003ca74 before forwarding it.
        "victory-status-wheel" => int(edge_or_choice(cx, edge, &[120, -120, 0, 360, -240])),
        "victory-status-x" | "victory-status-y" => int(cx.rng.randrange_to(768)),
        // The first page's row (a dword of its frame, from below the header, 0x0054459e), the text font's
        // height (surface_line_height's, 0x00544393) and the background's place (the screen's middle less
        // the art's, the art missing or the screen wider).
        "victory-status-row" => {
            let y = cx.rng.randrange(0x82, 0x220);
            int(place_bytes(cx, &d(y))?)
        }
        "victory-status-line" => int(cx.rng.randrange(8, 31)),
        "victory-status-left" => int(edge_or_choice(cx, edge, &[0, 0, 0x80, 0x120, 0x200])),
        "victory-status-top" => int(edge_or_choice(cx, edge, &[0, 0, 0x80, 0xD8, 0x180])),
        "victory-status-values" => int(values(cx)?),
        "victory-status-out" => {
            let v = cx.rng.getrandbits(32);
            int(place_bytes(cx, &d(v))?)
        }
        "histograph-from" => int(span_end(cx, false)?),
        "histograph-to" => int(span_end(cx, true)?),
        "histograph-surface" => int(caller(cx)?.1),
        // The graph's x and y, and a row's: the background's place (0 for the replay's) and the row's.
        "histograph-x" => int(geometry(cx)?[0]),
        "histograph-y" => {
            let [_, y, _, rows] = geometry(cx)?;
            if cx.ctx.function == "histograph_draw_row" {
                int(y + cx.rng.randrange_to(rows))
            } else {
                int(y)
            }
        }
        "histograph-width" => int(geometry(cx)?[2]),
        "histograph-rows" => int(geometry(cx)?[3]),
        "histograph-plain" => int(i64::from(caller(cx)?.0)),
        "histograph-turn" => int(row_turn(cx)?),
        "histograph-next-key" => int(next_key(cx)?),
        "histograph-weight" => int(weight(cx)?),
        "histograph-pair" => int(pair(cx)?),
        "kings-player" => int(kings_player(cx, edge)?),
        _ => panic!("victory_status: no kind {base}"),
    }
}

fn city_world(p: &mut Phase) -> Result<(), GenError> {
    let cx = &mut *p.cx;
    if cx.ctx.get::<cq::CityQuery>().is_none() {
        cq::make_world(cx, None, true)?;
    }
    // What the first page and the turn's score (the histograph's side, score::turn_score) read of each city
    // that the world leaves: its name, its culture of each player (city.h's culture, which city_update_culture
    // adds to) and its citizens, as a city has one at least (city_turn::citizens), their count its size.
    let mut cities = civ3_gen_units::finds::list_items(cx, "city_list");
    let more: Vec<i64> = cx.ctx.get::<cq::CityQuery>().map(|q| q.cities.clone()).unwrap_or_default();
    for c in more {
        if !cities.contains(&c) {
            cities.push(c);
        }
    }
    for city in cities {
        let name: &[u8] = cx.rng.choice(&[&b"Rome"[..], b"Oz", b"Tenochtitlan on the La", b"Athens"]);
        let mut bytes = name.to_vec();
        bytes.resize(24, 0);
        cx.st.write(city + CITY_NAME, &bytes);
        for k in 0..32 {
            let v = cx.rng.choice(&[0, 5, 10, 99, 100, 1500, 20000]);
            cx.st.write32(city + CITY_CULTURE + 4 * k, v);
        }
        if !cx.st.contains_write(city + city_turn::CITY_CITIZENS + 4) {
            let data = city_turn::citizens(cx, 4, city)?;
            cx.st.write(city + city_turn::CITY_CITIZENS, &data);
            cx.st.write32(city + cq::CITY_CITIZENS, (city_turn::last_citizen(&data) + 1).max(1));
        }
    }
    Ok(())
}

pub fn module() -> Module {
    let names = common::distinct(&[&["thiscall0", "thiscall1", "window_run", "jgl_is_rgb565", "art_size", "victory_status_run"][..], drawing::GUEST_NAMES].concat());
    let guests = &names[..];
    let kinds = vec![
        kind("victory-status", 5, guests).wide(),
        kind("victory-status-picker", 2, guests).wide(),
        KindDecl::new("victory-status-key", 10),
        KindDecl::new("victory-status-character", 8),
        KindDecl::new("victory-status-button", 3),
        KindDecl::new("victory-status-bar-id", 1),
        kind("victory-status-position", 1, guests).wide(),
        KindDecl::new("victory-status-wheel", 5),
        KindDecl::new("victory-status-x", 1),
        KindDecl::new("victory-status-y", 1),
        KindDecl::new("victory-status-row", 1),
        KindDecl::new("victory-status-line", 1),
        KindDecl::new("victory-status-left", 5),
        KindDecl::new("victory-status-top", 5),
        kind("victory-status-values", 1, guests).wide(),
        KindDecl::new("victory-status-out", 1),
        kind("histograph-from", 1, guests).wide(),
        kind("histograph-to", 1, guests).wide(),
        kind("histograph-surface", 1, guests).wide(),
        kind("histograph-x", 1, guests).wide(),
        kind("histograph-y", 1, guests).wide(),
        kind("histograph-width", 1, guests).wide(),
        kind("histograph-rows", 1, guests).wide(),
        kind("histograph-plain", 1, guests).wide(),
        kind("histograph-turn", 1, guests).wide(),
        kind("histograph-next-key", 1, guests).wide(),
        kind("histograph-weight", 1, guests).wide(),
        KindDecl::new("histograph-pair", 1),
        kind("kings-player", 2, guests).wide(),
    ];
    let mut m = common::module("victory_status", kinds, |cx, k: &Kind, edge| {
        begin(cx, k);
        value(cx, k.base, edge)
    });
    m.hooks = vec![Hook {
        slot: "city_world",
        when: |name, _| CITY_READERS.contains(&name),
        run: city_world,
    }];
    m
}
