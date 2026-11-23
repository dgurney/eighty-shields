//! The state constraint that sets up an override's
//! arguments, globals and thread fields, with the process around them. The
//! statements' order decides the draws and the writes (`registry::SLOTS`).

use crate::kinds::*;
use crate::registry::{Hook, Loop, Phase, Registry, ValueFn, SLOTS};
use crate::reached;
use civ3_gen::args::{Kind, Val, Where};
use civ3_gen::harness::*;
use civ3_gen::layout::{Layout, DATA_END, WIDE_ROOM};
use civ3_gen::random::Random;
use civ3_gen::state::{Sparse, State};
use civ3_gen::templates as t;
use civ3_gen::values;
use civ3_gen_checks::ranges::{self, Record};
use civ3_gen_checks::invariants;
use civ3_gen_checks::memory::with_memory;
use civ3_gen_stubs::consts::*;
use civ3_gen_stubs::marks;
use civ3_gen_world::cx::{Ctx, Cx, Guests, Places};
use civ3_gen_world::{cities, files, formats, objects, players, world};
use std::collections::HashSet;
use std::sync::Arc;

pub const HEAP_SIZE: i64 = 0x2000;
const HEAP_HEADER: i64 = 8;
const STRINGS: [&str; 3] = ["string", "string-or-null", "text-or-null"];
const FNV: i64 = 0x811C9DC5;

// The functions whose outcome depends on what the heap held before their
// allocations, or the stack below their caller's frame, in the game as in the
// tester, whose stale bytes are the state's rather than the fill's:
// compress_file's implode reads past its input in the work buffer operator new
// gives it (up to 0x204 bytes, at the input's end); a BLDG and a RACE record
// whose format reads as 0 (a record cut short) have the old flavour bits ORed
// into flavours, which neither the new building record nor the reader's
// civilization on the stack sets (scenario_read_buildings); map_grow_region's
// regions of the tiles around one at the edge of a map that does not wrap are
// the words at the end of its frame that its last look left, in the same call
// or an earlier one (civ3/game/map_terrain.cpp); unit_ai_captive_home's second
// pass compares the path length an earlier search left there, which the
// rewrite does not read (docs/re/departures.md, "The captive's victory
// location"); the menu unit items'
// constructor copies a byte of its frame it never writes into the list's
// allocator and its items' padding (stack-reads.toml's 0x004e8778), bytes
// that nothing reads. The network game's sends of the files it transfers compress each
// (mp_send_save_file, mp_send_rules_file, mp_send_scenario_file), as compress_file's.
const STALE_HEAP: [&str; 5] = ["compress_file", "scenario_read_buildings", "mp_send_save_file", "mp_send_rules_file", "mp_send_scenario_file"];
const STALE_STACK: [&str; 5] = ["scenario_read_civilizations", "map_grow_region", "unit_ai_captive_home", "menu_unit_items_construct", "game_popup_center_on_city"];
const STALE_STACK_SIZE: i64 = 0x4000;
// Functions that add 1 to a tally of players[-1], before the players' array,
// where a unit's or citizen's race is one no player plays (0x00539d60 gives
// -1): the 32 dwords there, one per owner, are another global's, which the
// state holds (the tally's offset in a player, and a row's size); and every test that copies a unit's despawn
// (DESPAWN_COPY), which counts the loss of a unit of a race no player plays there, or the citizens' removal
// (POPULATION_COPY: a city's razing, a citizen's loss to starvation or a draft).
const STALE_BELOW_PLAYERS: [&str; 2] = ["city_remove_population", "unit_despawn"];
const PLAYER_TALLY: i64 = 0x1F4;
const TALLY_ROW: i64 = 0x4C;
// A flag's unit is made at the capital of players[-1], before the players' array, where the flag's race is one no
// player plays (race_player gives -1: unit_life.cpp's despawn of a flag taken home, unit_move.cpp's flag_home): its id,
// count of cities and capital, which decide whether and where it makes one (unit_finds.cpp's spawn_at_capital), are
// interface sounds' fields (the 27th's properties[5] and loop, the 30th's type: engine/audio.h's SoundProxy), which
// every game holds as their constructor leaves them and their loads keep (sound_wave_construct, audio.cpp:373: 0, 0
// and a wave's 1; audio_policy.cpp's interface_sound_load opens each with no flags, so none loops). Every state holds
// them where nothing else wrote them (stale_below_players).
const STALE_PLAYER_FIELDS: [(i64, i64); 3] = [(0x1C, 0), (0x194, 1), (0x2C, 0)];
// Functions that compare a culture total of players[-1] (its culture's at 0x183c), where a citizen's race
// is one no player plays (0x00539d60 gives -1): the dword there is another global's (cursor_sprites'), which
// the state holds; and every test that copies the assimilation (ASSIMILATE_COPY: a city's upkeep).
const STALE_CULTURE_BELOW_PLAYERS: [&str; 1] = ["citizen_assimilate"];
const PLAYER_CULTURE_TOTAL: i64 = 0x183C;
/// The main screen's functions that read the selected unit's world (the
/// commands' world, unit_commands::make_world) though no input names a unit,
/// and the helpers of its commands, whose unit (command-actor) is one of it.
pub const COMMAND_WORLDS: &[&str] = &[
    "mp_send_unit_command",
    "mp_run_game",
    "mp_key_down",
    "player_upgrade_all_units",
    "main_screen_unit_at",
    "main_screen_perform_action",
    "main_screen_open_right_click_menu",
    "main_screen_key_down",
    "main_screen_issue_command",
    "main_screen_upgrade_all_units",
    "player_upgrade_all",
    "main_gui_button_press",
    "main_gui_set_up_command_buttons",
    "main_screen_load",
    "main_screen_build_barricade",
    "main_screen_build_airfield",
    "main_screen_build_outpost",
    "main_screen_build_radar_tower",
    "main_screen_irrigate",
    "main_screen_automate",
    "main_screen_join_city",
    "main_screen_bombing",
    "main_screen_recon",
    "main_screen_precision_strike",
    "main_screen_intercept",
    "main_screen_rebase",
    "main_screen_sentry_wait",
    "main_screen_auto_bombard",
    "main_screen_road_to_tile",
    "main_screen_railroad_to_tile",
    "main_screen_auto_trade_routes",
    "main_screen_auto_irrigate",
    "main_screen_auto_clear_forest",
    "main_screen_auto_clear_swamp",
    "main_screen_auto_clear_pollution",
    "main_screen_auto_city_actions",
    "main_screen_auto_save_city_tiles",
    "main_screen_auto_save_tiles",
    "main_screen_auto_air_bombard",
    "main_screen_auto_precision_strike",
    "main_screen_go_to_city",
    "main_screen_rename_unit",
    "main_screen_auto_city_jobs",
    "main_screen_set_mode",
    "main_screen_set_mode_range",
    "main_screen_mode_cursor",
    "main_screen_fortify",
    "main_screen_confirm_disband",
    "main_screen_confirm_sacrifice",
    "main_screen_confirm_upgrade",
    "main_screen_found_city",
    "main_screen_unit_on_screen",
    "main_screen_skip_units",
    "main_screen_end_human_turn",
    "main_screen_player_sits_out",
    "main_screen_mode_reset",
    "main_screen_mode_target",
    "main_screen_mode_path",
    "main_screen_unit_action",
    "main_screen_unit_target",
    "main_screen_create_unit",
    "main_screen_join",
    "main_screen_join_air",
    "main_screen_redraw_explored_tile",
    "main_screen_end_mode",
    "main_screen_wheel",
    "main_screen_zoom_key",
    "main_screen_bracket_key",
    "main_screen_group_move",
    "main_screen_m_key",
    "main_screen_debug_start",
    "main_screen_watches_unit_at",
    "main_screen_hides_unit",
    "main_screen_job_to_tile",
    "main_screen_production_menu",
    "main_screen_disorder_report",
    "mp_show_deferred_popup",
    "main_screen_other_unit",
    "main_screen_name_unit",
    "menu_unit_item_construct",
    "menu_unit_item_write_text",
    "menu_unit_item_before",
    "menu_unit_item_assign",
    "menu_units_before",
    "unit_is_military_leader",
    "menu_unit_items_destroy",
    "menu_unit_items_erase",
    "menu_unit_items_resize",
    "main_screen_left_released",
    "main_screen_left_down",
    "main_screen_left_up",
    "main_screen_right_up",
    "main_screen_mouse_move",
    "main_screen_left_double_click",
    "main_screen_hold_timer",
    "main_screen_click_timer",
    "main_screen_wake_transported",
    "main_screen_wake_all",
    "main_screen_fortify_all",
    "main_screen_abandon_city",
    "main_screen_goto_path",
    "main_screen_choose_player",
    "main_screen_clean_map_popup",
    "main_screen_cities_popup",
    "main_screen_go_to_city_popup",
    "main_screen_draw_goto_path",
    "main_screen_draw_goto_marker",
    // The network game's handlers of received messages of units and cities
    // (gen-ui's net_received.rs), which take the world's objects.
    "mp_receive_unit_status",
    "mp_receive_abandon_city",
    "mp_receive_wake_transported",
    "mp_receive_queue_add",
    "mp_receive_landmass_rally",
    "mp_receive_unit_set_state",
    "mp_receive_go_to",
    "mp_receive_unit_target",
    "mp_receive_join",
    "mp_receive_nuke",
    "mp_receive_air_bombard",
    "mp_receive_unit",
    "mp_receive_unit_command",
    "mp_receive_unit_wake",
    "mp_receive_unit_order",
    "mp_receive_rebase",
    "mp_receive_attack",
    "mp_receive_city_owner",
    "mp_receive_specialist_type",
    "mp_receive_pillage",
    "mp_receive_unit_experience",
    "mp_receive_step",
    "mp_handle_message",
];
// The search path's folders as the game sets them at its start, where a state
// leaves them unwritten: no scenario's folder, the expansion's folder, which is
// the working directory the game runs in (so its paths are as relative ones:
// empty), and the original game's, the one above it, each ending in its separator
// where it has one, as the search appends a name to it (civ3/engine/files.cpp,
// search_path_find), in buffers of 0x100 bytes of the loader's zeros that a copy
// wrote into.
const SEARCH_FOLDERS: [(&str, &[u8]); 3] = [("search_path_folder", b""), ("search_path_base", b""), ("search_path_last", b"..\\")];
const GAME_RANDOM: i64 = 0x5C;

/// `then(rng, layout, state, index, world)`: the rest of a state (the text
/// test's case). The world is None without `files`.
pub type Then = Arc<dyn Fn(&mut Random, &mut Layout, &mut State, i64, Option<&mut files::World>) -> GenResult + Send + Sync>;

/// make_args' arguments.
pub struct Spec {
    pub args: Vec<(Where, Kind)>,
    pub thread: bool,
    pub recorded: bool,
    pub guests: Arc<Guests>,
    pub files: bool,
    pub places: Arc<Places>,
    pub heap_size: i64,
    pub then: Option<Then>,
    pub pointed: Vec<(i64, Snip)>,
    pub wide: bool,
    pub failures: bool,
    pub rec: Option<&'static Record>,
    /// The hand-written function checked against real games, "" for none.
    pub name: String,
    pub inputs: Vec<Option<String>>,
    /// The size the record holds each input's values at (ranges::input_sizes).
    pub input_sizes: Vec<u32>,
}

impl Spec {
    pub fn new(args: Vec<(Where, Kind)>, places: Arc<Places>) -> Spec {
        Spec {
            args,
            thread: false,
            recorded: false,
            guests: Arc::default(),
            files: false,
            places,
            heap_size: HEAP_SIZE,
            then: None,
            pointed: Vec::new(),
            wide: false,
            failures: true,
            rec: None,
            name: String::new(),
            inputs: Vec::new(),
            input_sizes: Vec::new(),
        }
    }
}

/// What the second pass does with an argument, resolved once per test.
#[derive(Clone)]
enum Pass {
    Edges(Arc<[i64]>),
    Combined(i64),
    /// The record's values past 1, each with its low byte.
    Bool(Vec<i64>),
    /// The values real games pass beside the kind's.
    OneOf(Vec<i64>),
    WorldPlayer(i64),
    World(i64),
    IdList(i64),
    Game,
    History(i64),
    TradeNet,
    Continent,
    TradeCity(i64),
    Count(i64),
    Table,
    Onexit(i64),
    Format,
    Cfltcvt,
    Vtable,
    Dword,
    Nothing,
}

/// A slot's calls of its modules' makers for this test, in the slot's order.
struct Plan {
    calls: Vec<(usize, ValueFn)>,
    hooks: Vec<fn(&mut Phase) -> GenResult>,
}

struct Made {
    s: Spec,
    enumerated: i64,
    negative: HashSet<&'static str>,
    screen_phase: bool,
    passes: Vec<Pass>,
    plans: Vec<Plan>,
    bases: Vec<&'static str>,
    any_string: bool,
    unit_kinds: HashSet<&'static str>,
    reached_inputs: Vec<(String, &'static str)>,
    reached_args: Vec<(usize, String, &'static civ3_recomp::reached::Mark)>,
    cfltcvt_guests: Vec<Snip>,
    list_name: Vec<Option<&'static str>>,
    numeric_fns: Arc<NumericFns>,
    invariant_places: invariants::Places,
    /// None without a record of real games, or for a test of no hand-written
    /// function.
    plan: Option<ranges::Plan>,
}

/// The module crates' numeric kinds' makers.
pub struct NumericFns {
    pub by_base: Vec<(&'static str, fn(&mut Random, &str) -> i64)>,
}

/// `numeric`: a random value of a numeric kind.
pub fn numeric(rng: &mut Random, k: &Kind, fns: &NumericFns) -> i64 {
    match k.base {
        "int32" | "random-state" => rng.getrandbits(32),
        "index" => rng.randrange_to(0x800),
        "neighbor-index" => {
            if rng.random() < 0.9 {
                rng.randrange_to(0x800)
            } else {
                rng.getrandbits(31) | 0x80000000
            }
        }
        "list-id" => {
            if rng.random() < 0.9 {
                rng.randrange(-2, objects::ID_LIST_SLOTS + 2) & M32
            } else {
                rng.getrandbits(32)
            }
        }
        "records" => rng.randrange_to(k.n + 1),
        "enum" => rng.randrange_to(k.n),
        "span" | "player-id" => rng.randint(k.values[0], k.values[1]) & M32,
        "char" => {
            // A byte of a text, unsigned or sign-extended (CHAR_EDGES).
            let r = rng.random();
            if r < 0.8 { rng.randrange_to(0x100) } else { rng.randrange(0xFFFFFF80, 1 << 32) }
        }
        "limit" => {
            let r = rng.random();
            if r < 0.4 {
                rng.randrange(1, 100)
            } else if r < 0.8 {
                rng.randrange(1, 0x10000)
            } else if r < 0.85 {
                rng.randrange(0x10000, 0x40000)
            } else {
                rng.choice(&LIMIT_EDGES)
            }
        }
        "elements" | "last-element" => {
            if rng.random() < 0.3 {
                rng.randrange_to(10)
            } else {
                rng.randrange(10, 160)
            }
        }
        "element-size" => {
            if rng.random() < 0.7 {
                rng.choice(&[1, 2, 4, 8, 12, 16])
            } else {
                rng.randrange(1, 0x40)
            }
        }
        "double" => {
            let r = rng.random();
            if r < 0.15 {
                return rng.choice(double_edges());
            }
            if r < 0.3 {
                // Around the integer limits, whole or with a fraction: the
                // operands are drawn left to right.
                let m = 1.0 + rng.random();
                let e = rng.randrange(29, 66) as i32;
                let v = civ3_gen::util::ldexp(m, e as i64) * rng.choice(&[1.0, -1.0]);
                return v.to_bits() as i64;
            }
            if r < 0.4 {
                return rng.getrandbits_u64(64) as i64;
            }
            let special = rng.choice(&[None, Some(values::Special::Class), Some(values::Special::Range)]);
            values::rand_double(rng, special).to_bits() as i64
        }
        "rounding" => rng.randrange_to(4),
        base => {
            if objects::file_numeric_edges(base).is_some() {
                return objects::file_numeric(rng, base);
            }
            if base == "write-count" {
                return formats::numeric(rng);
            }
            let f = fns.by_base.iter().find(|(b, _)| *b == base).unwrap_or_else(|| panic!("no numeric kind {base}"));
            (f.1)(rng, base)
        }
    }
}

fn round24(p: i64) -> i64 {
    // p rounded to 24 significant bits, to nearest even, as the x87 rounds a
    // product with its precision control at 24 bits.
    let n = (64 - p.leading_zeros() as i32) - 24;
    if n <= 0 {
        return p;
    }
    let (q, r) = (p >> n, p & ((1 << n) - 1));
    let half = 1i64 << (n - 1);
    (q + (r > half || r == half && q & 1 != 0) as i64) << n
}

/// A generator's state whose next step's 15 bits b make b * limit / 32768 one
/// that 24-bit precision rounds up past an integer (random_int's draw then one
/// more than in double precision), or `state` where the limit has none.
fn rounding_state(rng: &mut Random, limit: i64, state: i64) -> i64 {
    let low = limit & 0xFFFF;
    // The values are the same for a limit each time: no list for a draw from.
    let mut count = 0usize;
    let mut bits = [0i64; 0x8000];
    for b in 1..0x8000 {
        if round24(b * low) >> 15 != (b * low) >> 15 {
            bits[count] = b;
            count += 1;
        }
    }
    if count == 0 {
        return state;
    }
    // The state after the step is any with those 15 bits; the one before it by
    // the step's inverse.
    let top = rng.getrandbits(1) << 31;
    let mid = rng.choice(&bits[..count]) << 16;
    let after = top | mid | rng.getrandbits(16);
    let inv = random_inverse();
    ((after - RANDOM_INCREMENT) & M32).wrapping_mul(inv) & M32
}

fn random_inverse() -> i64 {
    let mut x = RANDOM_MULTIPLIER as u32;
    for _ in 0..5 {
        x = x.wrapping_mul(2u32.wrapping_sub((RANDOM_MULTIPLIER as u32).wrapping_mul(x)));
    }
    x as i64
}

fn le_words(words: &[i64]) -> Vec<u8> {
    let mut out = Vec::with_capacity(4 * words.len());
    for w in words {
        out.extend_from_slice(&(*w as u32).to_le_bytes());
    }
    out
}

/// make_args: the indexed constraint, and how many of its states are edge states.
pub fn make_args(reg: &'static Registry, s: Spec) -> (IndexedCon, i64) {
    let args = &s.args;
    let bases: Vec<&'static str> = args.iter().map(|(_, k)| k.base).collect();
    // Every combination of the numeric kinds' edge values, up to 128 of them
    // (any one kind's all), or with the x87 state's control word up to as many as
    // the edge states of a map.
    let edge_lists: Vec<Option<Arc<[i64]>>> = args.iter().map(|(_, k)| edges(reg, k).map(Arc::from)).collect();
    let edge_count = |j: usize| -> i64 {
        let k = &args[j].1;
        if k.base == "one-of" {
            return k.values.len() as i64;
        }
        match &edge_lists[j] {
            Some(e) => e.len() as i64,
            None if k.base == "bool" => 2,
            None => combined(reg, k.base).unwrap_or(0),
        }
    };
    let (mut enumerated, mut most) = (1i128, 128i128);
    for j in 0..args.len() {
        let c = edge_count(j) as i128;
        if c != 0 {
            enumerated *= c;
            most = most.max(c);
        }
    }
    if args.iter().any(|(w, _)| matches!(w, Where::Reg("st0" | "cw"))) {
        most = most.max(enumerated.min(MAP_STATES_MAX as i128));
    }
    if bases.iter().any(|b| combined(reg, b).is_some()) {
        most = most.max(MAP_STATES_MAX as i128);
    }
    let mut enumerated = enumerated.min(most) as i64;
    for b in &bases {
        if let Some(e) = edge_turns(b) {
            enumerated = enumerated.max(e * 2);
        }
    }
    if s.thread {
        enumerated = enumerated.max(THREAD_STATES);
    }
    if s.recorded {
        enumerated = enumerated.max(RESULT_EDGES.len() as i64);
    }
    let count_of = |b: &str| bases.iter().filter(|x| **x == b).count();
    if count_of("element") != 0 && count_of("elements") + count_of("last-element") == 0 {
        enumerated = enumerated
            .max(ELEMENTS_EDGES.len() as i64 * ELEMENT_SIZE_EDGES.len() as i64)
            .max(edge_turns("element").unwrap().pow(count_of("element") as u32));
    }
    if count_of("callback-or-null") != 0 {
        enumerated = enumerated.max(2 * RESULT_EDGES.len() as i64);
    }

    let size = |j: usize| s.input_sizes.get(j).copied().unwrap_or(4);
    // The kinds of the inputs real games pass negative values to this function
    // (-1 for none).
    let mut negative = HashSet::new();
    for (j, (w, (_, k))) in s.inputs.iter().zip(args.iter()).enumerate() {
        if let Some(w) = w {
            if ranges::recorded_outside(s.rec, &s.name, Some(w.as_str()), size(j), &[]).iter().any(|v| *v < 0) {
                negative.insert(k.base);
            }
        }
    }
    // A phase player that is the screen player (its global's kind) is a
    // civilization's: the barbarians are no one's on the screen.
    let screen_phase = s
        .inputs
        .iter()
        .zip(args.iter())
        .any(|(w, (_, k))| w.as_deref() == Some("g:screen_player") && matches!(k.base, "phase-id" | "phase-map-id"));

    let input = |j: usize| s.inputs.get(j).and_then(|w| w.as_deref());
    let passes = args
        .iter()
        .enumerate()
        .map(|(j, (_, k))| {
            if let Some(e) = &edge_lists[j] {
                return Pass::Edges(e.clone());
            }
            let turns = edge_turns(k.base).unwrap_or(0);
            let is_map = matches!(k.base, "map" | "map-world");
            match combined(reg, k.base) {
                Some(c) if !is_map => return Pass::Combined(c),
                _ => {}
            }
            if is_map {
                return Pass::Nothing;
            }
            match k.base {
                "bool" => Pass::Bool(ranges::recorded_outside(s.rec, &s.name, input(j), size(j), &[0, 1]).iter().map(|h| h & M32).collect()),
                "one-of" => Pass::OneOf(ranges::recorded_outside(s.rec, &s.name, input(j), size(j), &k.values)),
                "world-player" => Pass::WorldPlayer(turns),
                "id-list" => Pass::IdList(turns),
                "game" => Pass::Game,
                "history" => Pass::History(turns),
                "trade-net" => Pass::TradeNet,
                "continent" => Pass::Continent,
                "trade-city" => Pass::TradeCity(turns),
                "count" => Pass::Count(turns),
                "table" => Pass::Table,
                "onexit" => Pass::Onexit(turns),
                "cfltcvt-table" => Pass::Cfltcvt,
                "vtable" => Pass::Vtable,
                b if world_turns(b).is_some() => Pass::World(world_turns(b).unwrap()),
                b if format_turns(b).is_some() => Pass::Format,
                b if is_dword_kind(b) => Pass::Dword,
                _ => Pass::Nothing,
            }
        })
        .collect();

    let plans = SLOTS
        .iter()
        .map(|slot| {
            let mods: Vec<usize> = reg.modules.iter().enumerate().filter(|(_, m)| m.value.is_some() && m.slot.unwrap_or(m.name) == *slot).map(|(k, _)| k).collect();
            let has = |m: usize, b: &str| reg.kinds.get(b).is_some_and(|(k, _)| *k == m);
            let mut calls = Vec::new();
            if mods.len() > 1 {
                if let Some(Loop::Order(order)) = reg.modules[mods[0]].looping {
                    // `UI_ORDER`: one order across its modules' crates, each kind made by
                    // its own module.
                    for base in order {
                        for (j, b) in bases.iter().enumerate().filter(|(_, b)| *b == base) {
                            if let Some(m) = mods.iter().find(|m| has(**m, b)) {
                                calls.push((j, reg.modules[*m].value.unwrap()));
                            }
                        }
                    }
                } else {
                    // tile_rules' and dates', and the ini file's and the dialogs':
                    // one loop over the arguments.
                    for (j, b) in bases.iter().enumerate() {
                        if let Some(m) = mods.iter().find(|m| has(**m, b)) {
                            calls.push((j, reg.modules[*m].value.unwrap()));
                        }
                    }
                }
            }
            if mods.len() == 1 {
                let m = &reg.modules[mods[0]];
                let f = m.value.unwrap();
                match m.looping.unwrap_or(Loop::First(&[])) {
                    Loop::First(first) => {
                        let mut order: Vec<usize> = (0..bases.len()).collect();
                        // sorted is stable: those of `first` first, each side in
                        // the arguments' order.
                        order.sort_by_key(|j| !first.contains(&bases[*j]));
                        calls.extend(order.into_iter().filter(|j| has(mods[0], bases[*j])).map(|j| (j, f)));
                    }
                    Loop::Order(order) => {
                        for base in order {
                            calls.extend(bases.iter().enumerate().filter(|(_, b)| *b == base).map(|(j, _)| (j, f)));
                        }
                    }
                    Loop::None => {}
                }
            }
            let hooks: Vec<Hook> = reg.modules.iter().flat_map(|m| m.hooks.iter()).filter(|h| h.slot == *slot && (h.when)(&s.name, &bases)).copied().collect();
            Plan { calls, hooks: hooks.iter().map(|h| h.run).collect() }
        })
        .collect();

    // The kinds that make a unit's world first, which the zone of control's
    // kinds make otherwise (unit_queries::zoc).
    let mut unit_kinds: HashSet<&'static str> = bases.iter().copied().collect();
    if unit_kinds.contains("strike-order-unit") || unit_kinds.contains("credit-unit") || unit_kinds.contains("moves-animator")
        || unit_kinds.contains("frame-animator")
    {
        unit_kinds.insert("move-unit");
    }
    if unit_kinds.contains("main-gui") || COMMAND_WORLDS.contains(&s.name.as_str()) {
        unit_kinds.insert("command-unit");
    }
    let reached_inputs = s.inputs.iter().flatten().filter_map(|w| reached::input(w).map(|why| (w.clone(), why))).collect();
    let mut reached_args = Vec::new();
    for (j, (w, (_, k))) in s.inputs.iter().zip(args.iter()).enumerate() {
        let Some(w) = w else { continue };
        reached_args.extend(reached::kind(k.base).into_iter().chain(reached::arg(&s.name, w)).map(|mark| (j, w.clone(), mark)));
    }
    let cfltcvt_guests = if bases.contains(&"cfltcvt-table") {
        objects::CFLTCVT_TABLE.iter().map(|n| s.guests[&format!("copy:{n}")].clone()).collect()
    } else {
        Vec::new()
    };
    // The list by id a global's slots are, by that global's name.
    let list_name = args
        .iter()
        .map(|(w, k)| {
            if !matches!(k.base, "id-slots") {
                return None;
            }
            let Where::Global(at) = w else { return None };
            objects::ID_LIST_OWNERS.iter().map(|(n, _)| *n).chain(["tile_units"]).find(|n| s.places.get(*n).is_some_and(|p| p + 4 == *at))
        })
        .collect();
    let numeric_fns = Arc::new(NumericFns {
        by_base: reg.numeric.iter().filter_map(|(b, (m, _))| reg.modules[*m].numeric_fn.map(|f| (*b, f))).collect(),
    });
    let any_string = bases.iter().any(|b| STRINGS.contains(b));
    let invariant_places = invariants::Places::new(&s.places);
    let plan = s.rec.filter(|_| !s.name.is_empty()).map(|rec| ranges::Plan::new(rec, &s.name, &s.inputs, &s.input_sizes, &s.args));
    let made = Arc::new(Made {
        invariant_places,
        plan,
        enumerated,
        negative,
        screen_phase,
        passes,
        plans,
        bases,
        any_string,
        unit_kinds,
        reached_inputs,
        reached_args,
        cfltcvt_guests,
        list_name,
        numeric_fns,
        s,
    });
    let f: IndexedCon = Arc::new(move |rng, st, index| state(&made, rng, st, index as i64));
    (f, enumerated)
}

fn state(m: &Made, rng: &mut Random, st: &mut State, index: i64) -> GenResult {
    let s = &m.s;
    let args = &s.args;
    let places: &Places = &s.places;
    let edge = index < m.enumerated;
    // The state's own writes, after the image's globals.
    let own = st.writes_len();
    let mut lay_ = Layout::new(s.files, s.wide);
    let lay = &mut lay_;
    // What one kind tells those after it.
    let mut ctx_ = Ctx::default();
    ctx_.function.clone_from(&s.name);
    ctx_.negative_kinds.clone_from(&m.negative);
    ctx_.civ_world = m.screen_phase;
    let ctx = &mut ctx_;
    // No script's lines for the text reader's stub, unless a kind sets them.
    st.write(TEXT_LINES, &[0; 4]);
    st.write(UNITS_COUNTED, &[0; 4]);
    // Nor the text buffer's mark (marks::ui::TEXT_BUFFER_MARK), unless a kind sets it:
    // its stub reads it.
    st.write(marks::ui::TEXT_BUFFER_MARK, &[0; 4]);
    // Nor a scenario map's search of races (race_player's stub), unless its kind
    // sets the mark; and units or territory of someone's on the map
    // (occupier_at's stub), unless a capture's world says otherwise.
    st.write(marks::map_scenario::RACE_SEARCH_AT, &[0; 4]);
    st.write(NO_OCCUPIERS, &[0; 4]);
    st.write(marks::unit_queries::BATTLE_PREFS_MARK, &[0; 4]);
    // The heap first, while the region has room for it in one piece, and a
    // parent's handles, which can take a fifth of the region. A wide test's heap
    // larger than half the data region takes the BIG region after the wide
    // placements' two rooms; others keep theirs in the data region, as they were
    // made for.
    let heap = if s.thread && s.wide && s.heap_size > DATA_SIZE / 2 {
        let size = HEAP_HEADER + s.heap_size;
        let at = BIG + 2 * WIDE_ROOM;
        assert!(at + size <= BIG + BIG_SIZE, "wide heap {size:#x} overflows BIG");
        lay.push_span((at, at + size));
        at + HEAP_HEADER
    } else if s.thread {
        lay.place(rng, HEAP_HEADER + s.heap_size, 0)? + HEAP_HEADER
    } else {
        0
    };
    // Before its first block, a heap block's header, whose last byte is no blank
    // (alloc() keeps the byte before each later block so): the trim of an empty
    // string reads the byte before it (string_trim_end).
    if heap != 0 {
        st.write(heap - HEAP_HEADER, &[0; HEAP_HEADER as usize]);
    }
    let name = s.name.as_str();
    if heap != 0 && STALE_HEAP.contains(&name) {
        let bytes = rng.randbytes(s.heap_size as usize);
        st.write(heap, &bytes);
    }
    if STALE_STACK.contains(&name) {
        let bytes = rng.randbytes(STALE_STACK_SIZE as usize);
        st.write(ESP0 - t::ESP_SHIFT - STALE_STACK_SIZE, &bytes);
    }
    if STALE_BELOW_PLAYERS.contains(&name)
        || s.guests.contains_key(civ3_gen_stubs::marks::unit_move::DESPAWN_COPY)
        || s.guests.contains_key(civ3_gen_stubs::marks::unit_move::POPULATION_COPY)
    {
        if let Some(players_at) = places.get("players") {
            for k in 0..32 {
                let bytes = rng.randbytes(4);
                st.write(players_at - invariants::PLAYER_SIZE + PLAYER_TALLY + TALLY_ROW * k, &bytes);
            }
        }
    }
    if STALE_CULTURE_BELOW_PLAYERS.contains(&name) || s.guests.contains_key(civ3_gen_stubs::marks::unit_move::ASSIMILATE_COPY) {
        if let Some(players_at) = places.get("players") {
            let bytes = rng.randbytes(4);
            st.write(players_at - invariants::PLAYER_SIZE + PLAYER_CULTURE_TOTAL, &bytes);
        }
    }
    // A heap larger than the suite's takes the room of the world's large files
    // (the DCL's work buffers), but in a wide test, whose files have room of
    // their own.
    let mut world_ = if s.files {
        Some(files::make_world(rng, lay, st, places, true, s.wide || s.heap_size <= HEAP_SIZE, s.wide)?)
    } else {
        None
    };
    if s.thread && world_.is_none() {
        st.write(civ3_gen_stubs::files_stubs::FS_PTR, &[0; 4]);
    }
    let mut vals: Vec<Val> = vec![Val::None; args.len()];
    let mut first: Vec<u8> = Vec::new();
    let mut have_string = false;
    // The first string's argument, and whether it ends at the region's end.
    let mut first_slot: Option<usize> = None;
    // Strings first: the other kinds depend on them.
    if m.any_string {
        for (j, (_, k)) in args.iter().enumerate() {
            if !STRINGS.contains(&k.base) {
                continue;
            }
            let e = index % 32;
            if matches!(k.base, "string-or-null" | "text-or-null") && if edge { e == 1 } else { rng.random() < 0.125 } {
                vals[j] = Val::Int(0);
                continue;
            }
            let n = objects::length(rng);
            let mut text = objects::text(rng, if k.base != "text-or-null" { n } else { n.min(0x100) });
            let at_end = if edge { e >= 16 } else { rng.random() < 0.2 };
            let start_al = if edge { e % 4 } else { rng.randrange_to(4) };
            let a = if at_end {
                // The terminator in the last dword of the region, at every alignment.
                let nul = DATA_END - 1 - if edge { 3 - (e / 4) % 4 } else { rng.randrange_to(4) };
                while (nul - text.len() as i64).rem_euclid(4) != start_al {
                    text.push(rng.choice(b"xyz"));
                }
                lay.place_at(rng, text.len() as i64 + 1, start_al, Some(nul + 1))?
            } else {
                if edge {
                    while (start_al + text.len() as i64) % 4 != (e / 4) % 4 {
                        text.push(rng.choice(b"xyz"));
                    }
                }
                lay.place(rng, text.len() as i64 + 1, start_al)?
            };
            let out = st.reserve(a, text.len() + 1);
            out[..text.len()].copy_from_slice(&text);
            out[text.len()] = 0;
            if !have_string {
                have_string = true;
                first_slot = Some(j);
                first = text;
            }
            vals[j] = Val::Int(a);
        }
    }
    let n_first = first.len() as i64;
    let mut digit = index;
    // The edge case of each map kind, or None.
    let mut picks: Vec<Option<usize>> = vec![None; args.len()];
    // The bools', one-of's and a world's player's edge cases, from a hash of the
    // index rather than its digits, which the other kinds take from the lowest
    // up, so that they meet each other kind's edge cases wherever they are among
    // the arguments.
    let mut apart = ((index * 0x9E3779B1) & M32) >> 4;
    // A map's edge cases first: its coordinates' are around its size, and the
    // other kinds' digits come after theirs.
    for (j, b) in m.bases.iter().enumerate() {
        if matches!(*b, "map" | "map-world") {
            let c = combined(civ3_gen_registry(), b).unwrap();
            picks[j] = edge.then(|| (digit % c) as usize);
            digit /= c;
        }
    }
    let guests: &Guests = &s.guests;
    for (j, (_, k)) in args.iter().enumerate() {
        match &m.passes[j] {
            Pass::Edges(e) => {
                if edge {
                    vals[j] = Val::Int(e[(digit % e.len() as i64) as usize]);
                    digit /= e.len() as i64;
                } else {
                    vals[j] = Val::Int(numeric(rng, k, &m.numeric_fns));
                }
            }
            Pass::Combined(c) => {
                picks[j] = edge.then(|| (digit % c) as usize);
                digit /= c;
            }
            Pass::Bool(high) => {
                // Now and then with the high bytes set, which the code ignores,
                // where real games' callers leave them so (the record's values
                // past 1), one they pass with that low byte.
                let v = if edge { apart & 1 } else { rng.randrange_to(2) };
                apart >>= 1;
                let high: Vec<i64> = high.iter().copied().filter(|h| h & 0xFF == v).collect();
                vals[j] = Val::Int(if !high.is_empty() && rng.random() < 0.25 { rng.choice(&high) } else { v });
            }
            Pass::OneOf(other) => {
                let c = k.values.len() as i64;
                vals[j] = Val::Int(objects::one_of(rng, k, edge.then(|| (apart % c) as usize), other));
                apart /= c;
            }
            Pass::WorldPlayer(turns) => {
                let a = lay.place(rng, world::PLAYER.size, 0)?;
                let obj = world::player_object(rng, edge.then(|| (apart % turns) as usize));
                st.write_sparse(a, &obj);
                vals[j] = Val::Int(a);
                st.objects.push(("player", a));
                apart /= turns;
            }
            Pass::World(turns) => {
                // The game's writers' streams are the game's thread's, whose data
                // block (errno's) and allocations the C runtime made at startup
                // or makes unchecked.
                if k.base == "write-stream" {
                    ctx.allocations_hold = true;
                }
                // WMAP's reader allocates the map's resources' counts for the count it reads,
                // unchecked (world_map_read, civ3/game/biq/map_records.cpp).
                if k.base == "section-file" && k.text == "section-file:world_map" {
                    ctx.allocations_hold = true;
                }
                let w = world_.as_mut().unwrap_or_else(|| panic!("a {} argument needs the stdio world", k.base));
                vals[j] = objects::world_value(rng, lay, st, w, k.base, edge.then(|| (index % turns) as usize))?;
            }
            Pass::IdList(turns) => {
                vals[j] = Val::Int(objects::id_list_object(rng, lay, st, edge.then(|| (apart % turns) as usize))?);
                apart /= turns;
            }
            Pass::Game => vals[j] = Val::Int(objects::game_object(rng, lay, st)?),
            Pass::History(turns) => {
                vals[j] = Val::Int(objects::history_object(rng, lay, st, edge.then(|| (apart % turns) as usize))?);
                apart /= turns;
            }
            Pass::TradeNet => vals[j] = Val::Int(objects::trade_net_object(rng, lay, st, places)?),
            Pass::Continent => vals[j] = Val::Int(objects::continent_object(rng, lay, st)?),
            Pass::TradeCity(turns) => {
                let e = if edge { apart % turns } else { rng.choices_weighted(&[0i64, 1, 2], &[6.0, 1.0, 1.0], 1)[0] };
                apart /= turns;
                let v = if e == 1 {
                    0
                } else if e == 2 && !ctx.trade_city.is_empty() {
                    ctx.trade_city[0]
                } else {
                    objects::trade_city_object(rng, lay, st)?
                };
                vals[j] = Val::Int(v);
                ctx.trade_city.push(v);
            }
            Pass::Count(turns) => {
                let e = if edge { index % turns } else { rng.randrange_to(*turns) };
                let v = match e {
                    0 => 0,
                    1 => 1,
                    2 => n_first - 1,
                    3 => n_first,
                    4 => n_first + 1,
                    5 => n_first + rng.randrange(2, 17),
                    6 => rng.randrange_to(2 * n_first + 9),
                    _ => n_first + rng.randrange(17, 201),
                }
                .max(0);
                vals[j] = Val::Int(v);
                if let Some(slot) = first_slot {
                    if k.reads && n_first + 1 < v {
                        // The buffer the string is in has that many bytes: the game's
                        // code reads no further than its buffer, whose bytes past the
                        // terminator hold what it held before (an earlier text's).
                        let a = lay.place(rng, v, vals[slot].int() % 4)?;
                        let rest = objects::text(rng, v - n_first - 1);
                        let out = st.reserve(a, (n_first + 1) as usize + rest.len());
                        out[..first.len()].copy_from_slice(&first);
                        out[first.len()] = 0;
                        out[first.len() + 1..].copy_from_slice(&rest);
                        vals[slot] = Val::Int(a);
                    }
                }
            }
            Pass::Table => {
                let entry = k.entry.as_deref().unwrap();
                let mut words = Vec::with_capacity(k.n as usize);
                for _ in 0..k.n {
                    let null = rng.random() < 0.5;
                    words.push(objects::dword(rng, st, lay, entry, guests, null, None)?);
                }
                vals[j] = Val::Words(words);
            }
            Pass::Onexit(turns) => {
                let n = if edge { ONEXIT_EDGES[(index % turns) as usize] } else { rng.randrange_to(48) };
                let begin = objects::function_table(rng, lay, st, guests, n)?;
                vals[j] = Val::Words(vec![begin + 4 * n, begin]);
            }
            Pass::Format => {
                vals[j] = formats::value(rng, lay, st, k.base, edge.then_some(index), ctx)?;
            }
            Pass::Cfltcvt => vals[j] = Val::Words(m.cfltcvt_guests.iter().map(|g| g.entry()).collect()),
            Pass::Vtable => vals[j] = Val::Words(objects::vtable_words(rng, k, guests)),
            Pass::Dword => {
                // The edge states call a callback with each first result, then
                // pass null.
                let null = if k.base == "callback-or-null" {
                    if edge { index / RESULT_EDGES.len() as i64 % 2 == 1 } else { rng.random() < 0.25 }
                } else if edge {
                    index % 2 == 1
                } else {
                    rng.random() < 0.25
                };
                vals[j] = Val::Int(objects::dword(rng, st, lay, k, guests, null, m.list_name[j])?);
            }
            Pass::Nothing => {}
        }
    }

    macro_rules! slot {
        ($name:literal) => {{
            const AT: usize = slot_index($name);
            let plan = &m.plans[AT];
            if !plan.calls.is_empty() || !plan.hooks.is_empty() {
                for (j, f) in &plan.calls {
                    let mut cx = Cx { rng: &mut *rng, lay: &mut *lay, st: &mut *st, ctx: &mut *ctx, world: world_.as_mut(), places, guests };
                    vals[*j] = f(&mut cx, &args[*j].1, picks[*j])?;
                    // A world's value, for the kinds of later slots that take its objects.
                    if args[*j].0 == Where::World {
                        ctx.world_args.push((args[*j].1.base, vals[*j].clone()));
                    }
                }
                for h in &plan.hooks {
                    let mut cx = Cx { rng: &mut *rng, lay: &mut *lay, st: &mut *st, ctx: &mut *ctx, world: world_.as_mut(), places, guests };
                    h(&mut Phase { cx: &mut cx, args, vals: &mut vals, picks: &picks, index, edge, name })?;
                }
            }
        }};
    }

    slot!("rules");
    for j in 0..args.len() {
        let (dest, k) = &args[j];
        if !matches!(k.base, "map" | "map-world" | "map-tiles") {
            continue;
        }
        let (data, width, height, tiles) = match k.base {
            "map" => objects::map_object(rng, lay, st, picks[j])?,
            "map-tiles" => objects::map_tiles_object(rng, lay, st, picks[j], k, guests)?,
            _ => objects::map_world_object(rng, lay, st, picks[j], guests, places, ctx)?,
        };
        // A global is the map itself, an argument points to one.
        if matches!(dest, Where::Global(_)) {
            vals[j] = Val::Bytes(data);
            if k.base == "map-world" {
                st.write32(civ3_gen_stubs::marks::tutorial::MAP_WORLD_AT, civ3_gen_stubs::marks::tutorial::MAP_WORLD);
            }
        } else {
            let a = lay.place(rng, data.len() as i64, 0)?;
            st.write_sparse(a, &data);
            vals[j] = Val::Int(a);
        }
        for (j2, (_, k2)) in args.iter().enumerate() {
            match k2.base {
                "map-x" | "map-y" => {
                    vals[j2] = Val::Int(objects::coordinate(rng, if k2.base == "map-x" { width } else { height }, picks[j2], k2.n));
                }
                "tile-index" => vals[j2] = Val::Int(objects::tile_index(rng, tiles, picks[j2], k2.n)),
                _ => {}
            }
        }
    }
    for j in 0..args.len() {
        let k = &args[j].1;
        if !matches!(k.base, "arena" | "arena-or-null") {
            continue;
        }
        let mut free = 0;
        if k.base == "arena-or-null" && if edge { picks[j] == Some(objects::ARENA_EDGES.len()) } else { rng.random() < 0.25 } {
            vals[j] = Val::Int(0);
        } else {
            let (a, fr) = objects::arena_object(rng, lay, st, picks[j])?;
            vals[j] = Val::Int(a);
            free = fr;
        }
        for (j2, (_, k2)) in args.iter().enumerate() {
            if k2.base == "arena-size" {
                vals[j2] = Val::Int(objects::arena_size(rng, free, picks[j2]));
            }
        }
    }
    let records_of = |b: &str| -> (Vec<usize>, Vec<Option<usize>>) {
        let r: Vec<usize> = args.iter().enumerate().filter(|(_, (_, k))| k.base == b).map(|(j, _)| j).collect();
        let p = r.iter().map(|j| picks[*j]).collect();
        (r, p)
    };
    for j in 0..args.len() {
        if args[j].1.base != "dataio" {
            continue;
        }
        let (records, ps) = records_of("dataio-record");
        let (a, record) = objects::dataio_object(rng, lay, st, picks[j], &ps)?;
        vals[j] = Val::Int(a);
        for (j2, a) in records.iter().zip(record.iter()) {
            vals[*j2] = Val::Int(*a);
        }
    }
    for j in 0..args.len() {
        if args[j].1.base != "tile-io" {
            continue;
        }
        let (records, ps) = records_of("tile-records");
        let (a, record) = objects::tile_io_object(rng, lay, st, &args[j].1, guests, picks[j], &ps)?;
        vals[j] = Val::Int(a);
        for (j2, a) in records.iter().zip(record.iter()) {
            vals[*j2] = Val::Int(*a);
        }
    }
    for j in 0..args.len() {
        if args[j].1.base != "player" {
            continue;
        }
        // A player's read allocates its arrays unchecked, as the game's code does,
        // which only running out of memory fails.
        ctx.allocations_hold = true;
        let (object, buffer, records, values) = players::make(rng, lay, st, guests, picks[j], m.bases.contains(&"player-buffer"), m.bases.contains(&"player-records"))?;
        vals[j] = Val::Int(object);
        for (j2, (dest, k2)) in args.iter().enumerate() {
            match k2.base {
                "player-buffer" => vals[j2] = Val::Int(buffer),
                "player-records" => vals[j2] = Val::Int(records),
                "player-count" => {
                    let Where::Global(at) = dest else { continue };
                    let value = places.iter().filter(|(_, a)| *a == at).find_map(|(n, _)| values.get(n));
                    vals[j2] = Val::Int(value.unwrap_or(0));
                }
                _ => {}
            }
        }
    }
    for j in 0..args.len() {
        if args[j].1.base != "unit" {
            continue;
        }
        let (records, ps) = records_of("unit-record");
        // The unit list's slots and last where the test sets them.
        let list_at = places.get("unit_list").copied().unwrap_or(0);
        let mut listed: [Option<i64>; 2] = [None, None];
        for (j2, (dest, _)) in args.iter().enumerate() {
            if let Where::Global(a) = dest {
                if a - list_at == 4 {
                    listed[0] = vals[j2].as_int();
                } else if a - list_at == 0x10 {
                    listed[1] = vals[j2].as_int();
                }
            }
        }
        // The read's unit is a new one, as the load's, and its records are of the
        // save's format.
        let major_at = places.get("save_major").copied();
        let major = args.iter().enumerate().find(|(_, (dest, _))| matches!((dest, major_at), (Where::Global(a), Some(b)) if *a == b)).map(|(j2, _)| vals[j2].int());
        let list = match (listed[0], listed[1]) {
            (Some(a), Some(b)) => Some((a, b)),
            _ => None,
        };
        let (a, record) = objects::unit_object(rng, lay, st, &args[j].1, guests, picks[j], &ps, list, name == "unit_read", major)?;
        vals[j] = Val::Int(a);
        if name != "unit_read" {
            st.objects.push(("unit", a));
        }
        for (j2, a) in records.iter().zip(record.iter()) {
            vals[*j2] = Val::Int(*a);
        }
    }
    for j in 0..args.len() {
        if args[j].1.base != "city" {
            continue;
        }
        // A city's read grows its citizens' list and its timers by blocks of
        // operator new that it never checks, so no allocation fails.
        ctx.allocations_hold = true;
        let (records, ps) = records_of("city-records");
        let words = objects::vtable_words(rng, &args[j].1, guests);
        let vtable = lay.place(rng, 4 * words.len() as i64, 0)?;
        st.write(vtable, &le_words(&words));
        let (a, record) = cities::city_object(rng, lay, st, vtable, picks[j], &ps, places)?;
        vals[j] = Val::Int(a);
        st.objects.push(("city", a));
        for (j2, a) in records.iter().zip(record.iter()) {
            vals[*j2] = Val::Int(*a);
        }
    }
    slot!("player_queries");
    slot!("path_search");
    ctx.unit_kinds = m.unit_kinds.clone();
    slot!("unit_queries");
    slot!("city_queries");
    slot!("city_world");
    slot!("city_turn");
    slot!("bombard");
    slot!("territory");
    slot!("palaces");
    slot!("map_generation");
    slot!("map_placement");
    slot!("map_terrain");
    slot!("map_rivers");
    slot!("map_slots");
    slot!("tile_rules");
    slot!("command_world");
    slot!("unit_commands");
    slot!("main_gui_world");
    slot!("unit_move");
    slot!("city_sites");
    slot!("sell_replaced");
    slot!("map_scenario");
    // Whose map global, written after this, has the vtable of its lookups.
    if let Some(vtable) = ctx.claim_vtable {
        for j in 0..args.len() {
            if matches!(args[j].1.base, "map" | "map-world") && matches!(args[j].0, Where::Global(_)) {
                if let Val::Bytes(b) = &mut vals[j] {
                    b.put_u32(0, vtable);
                }
            }
        }
    }
    map_words(args, &mut vals, ctx);
    slot!("sections");
    // The governments' vtable where the tester relocates the image.
    if let Some(v) = places.get("government_vtable") {
        ctx.government_vtable = Some(*v);
    }
    slot!("biq");
    // Where the game's files are: the scenario and its folders before the names,
    // whose candidates the world's files take.
    for base in civ3_gen_world::paths::ORDER {
        for j in 0..args.len() {
            if args[j].1.base == base {
                vals[j] = civ3_gen_world::paths::value(rng, lay, st, world_.as_mut(), base, picks[j], ctx)?;
            }
        }
    }
    slot!("saves");
    slot!("autosaves");
    slot!("scenario_file");
    slot!("hall_of_fame");
    slot!("replay");
    slot!("game_record");
    slot!("scenario_list");
    slot!("ui");
    slot!("file_browser");
    // And the words of the map global that they set (ui.rs's tile-info).
    map_words(args, &mut vals, ctx);
    slot!("startup");
    slot!("scenario_life");
    slot!("win_main");
    slot!("ini_file");
    slot!("save_dialogs");
    slot!("jgl");
    let limit = args.iter().enumerate().find(|(_, (_, k))| k.base == "limit").map(|(j, _)| vals[j].int());
    for j in 0..args.len() {
        if args[j].1.base == "random-state" {
            // Now and then the state whose draw a precision of 24 bits rounds up to
            // the next integer, where the product's 31 bits do not fit (a limit's
            // low word above 0x200), as such a limit's draws do in a game.
            if let Some(limit) = limit {
                if !edge && rng.random() < 0.3 {
                    vals[j] = Val::Int(rounding_state(rng, limit, vals[j].int()));
                }
            }
            // The generator, whose state is its one dword.
            let a = lay.place(rng, 4, 0)?;
            st.write_le(a, vals[j].int(), 4);
            vals[j] = Val::Int(a);
        }
    }
    for j in 0..args.len() {
        if args[j].1.base == "element-size" {
            let sizes: &[i64] = if matches!(name, "qsort" | "shortsort" | "swap") {
                &QSORT_SIZES
            } else if name == "eh_vector_vb_constructor_iterator" {
                &VB_SIZES
            } else {
                &EH_SIZES
            };
            vals[j] = Val::Int(if edge { sizes[(index % sizes.len() as i64) as usize] } else { rng.choice(sizes) });
        }
    }
    let find = |b: &str| m.bases.iter().position(|x| *x == b);
    let count = find("count").map_or(0, |j| vals[j].int());
    // The number of the array's elements: an argument's (elements, or last-element
    // until the array is placed), or the tester's own.
    let elements = m.bases.iter().position(|b| matches!(*b, "elements" | "last-element"));
    let size = find("element-size").map_or(0, |j| vals[j].int());
    // The tester's own number goes through its edges at each edge size.
    let (mut num, mut array) = (0i64, 0i64);
    if m.bases.iter().any(|b| matches!(*b, "array" | "element")) {
        num = match elements {
            Some(j) => vals[j].int(),
            None if edge => ELEMENTS_EDGES[(index / ELEMENT_SIZE_EDGES.len() as i64 % ELEMENTS_EDGES.len() as i64) as usize],
            None => numeric(rng, &Kind::new("elements", "elements"), &m.numeric_fns),
        };
        if size != 0 {
            num = num.min(ARRAY_MAX / size);
        }
        // qsort's nine calls sort one element at least: the players in the game,
        // the screen player's among them (0x0053ec40's and 0x00545fc0's callers),
        // the Civilopedia's 17 or more entries (0x004cb810's) and a list its caller
        // sorts only from one (0x00541880).
        if name == "qsort" {
            num = num.max(1);
        }
        if name == "eh_vector_vb_constructor_iterator" {
            num = if edge { VB_COUNTS[(index % VB_COUNTS.len() as i64) as usize] } else { rng.choice(&VB_COUNTS) };
        }
        if let Some(j) = elements {
            vals[j] = Val::Int(num);
        }
        // Random bytes, ordered by the first byte of each element (the callbacks'
        // compare): random, all equal, sorted, reversed, the middle one the only
        // smallest, or all equal but the last. Written whole, not as the keys
        // alone: a write of each key would take more of the spec than the elements'
        // bytes.
        let mut data = rng.randbytes((num * size) as usize);
        let mut keys: Vec<i64> = (0..num).map(|_| rng.randrange_to(8)).collect();
        let order = rng.randrange_to(6);
        if order == 1 && !keys.is_empty() {
            let k0 = keys[0];
            keys.fill(k0);
        } else if order == 2 {
            keys.sort_unstable();
        } else if order == 3 {
            keys.sort_unstable_by(|a, b| b.cmp(a));
        } else if order == 4 && !keys.is_empty() {
            keys = (0..num).map(|_| rng.randrange(1, 8)).collect();
            keys[(num / 2) as usize] = 0;
        } else if order == 5 && !keys.is_empty() {
            let v = rng.randrange_to(7);
            keys.fill(v);
            let last = rng.randrange(v + 1, 8);
            *keys.last_mut().unwrap() = last;
        }
        if size != 0 {
            for (i, key) in keys.iter().enumerate() {
                data[i * size as usize] = *key as u8;
            }
        }
        let al = rng.randrange_to(4);
        array = lay.place(rng, data.len() as i64, al)?;
        st.write(array, &data);
    }
    for j in 0..args.len() {
        let k = &args[j].1;
        match k.base {
            "buffer" => {
                let e = if edge { index % 8 } else { rng.randrange_to(8) };
                let at_end = if edge { e >= 4 } else { rng.random() < 0.2 };
                // (A byte at least: a buffer for none is still the caller's, never
                // past the memory.)
                let al = if edge { e % 4 } else { rng.randrange_to(4) };
                let want = if k.n != 0 { k.n } else { count.max(1) };
                vals[j] = Val::Int(lay.place_at(rng, want, al, at_end.then_some(DATA_END))?);
            }
            "array" => vals[j] = Val::Int(array),
            _ => {}
        }
    }
    // Of the element arguments, whose edge cases combine.
    let mut nth = 0u32;
    for j in 0..args.len() {
        match args[j].1.base {
            "last-element" => vals[j] = Val::Int((array + (num - 1) * size) & M32),
            "element" => {
                let turns = 5i64;
                let e = if edge { index / turns.pow(nth) % turns } else { rng.randrange_to(5) };
                nth += 1;
                vals[j] = Val::Int(if e == 4 {
                    array + if size > 1 && num != 0 { rng.randrange(1, size) } else { 0 }
                } else {
                    let r = if num != 0 { rng.randrange_to(num) } else { 0 };
                    let at = [0, 1, num - 1, r][e as usize];
                    array + at.min(num - 1).max(0) * size
                });
            }
            _ => {}
        }
    }
    let mut slot = 1;
    let mut fields: Vec<(i64, i64)> = Vec::new();
    for j in 0..args.len() {
        let (dest, k) = &args[j];
        if matches!(k.base, "image" | "stdio-world") {
            continue; // the same in every state (generate), or the world's
        }
        let quieted;
        let mut v = &vals[j];
        if k.base == "double" && *dest == Where::Stack {
            let b = v.int();
            if b & 0x7FF0000000000000 == 0x7FF0000000000000 && b & 0x000FFFFFFFFFFFFF != 0 && b & 0x0008000000000000 == 0 {
                quieted = Val::Int(b | 0x0008000000000000);
                v = &quieted;
            }
        }
        match *dest {
            Where::Reg("edx:eax") => {
                let b = v.int();
                st.regs[EAX] = b & M32;
                st.regs[EDX] = ((b as u64) >> 32) as i64;
            }
            Where::Reg(r @ ("st0" | "cw")) => {
                // The stack's top is in use (generate), whatever its tag.
                let x = st.x87.as_mut().unwrap();
                let top = (x.sw >> 11 & 7) as usize;
                let b = v.int();
                if r == "st0" {
                    x.regs[top] = b as u64;
                    x.tag &= !(3 << (2 * top));
                } else if k.base == "rounding" {
                    x.cw = (x.cw & !0xC00) | b << 10;
                } else {
                    x.cw = (x.cw & 0x300) | (b & !0x300);
                }
            }
            Where::Thread(off) => fields.push((off, v.int())),
            Where::World => {}
            Where::Global(a) => match v {
                // A global that is an object (a map, the new-game setup) has the
                // bytes the state sets of it.
                Val::Bytes(b) => st.write_sparse(a, b),
                Val::Words(w) => st.write(a, &le_words(w)),
                Val::Int(b) if k.base == "double" => st.write_le(a, *b, 8),
                Val::Int(b) => st.write32(a, *b),
                Val::None => panic!("a {} global has no value", k.base),
            },
            Where::Reg(r) => {
                st.regs[match r {
                    "eax" => EAX,
                    "ecx" => ECX,
                    _ => EDX,
                }] = v.int() & M32;
            }
            Where::Stack => match v {
                Val::Words(w) => {
                    for x in w {
                        st.write32(objects::arg_addr(slot), *x);
                        slot += 1;
                    }
                }
                Val::Int(b) if k.base == "double" => {
                    st.write32(objects::arg_addr(slot), *b);
                    st.write32(objects::arg_addr(slot + 1), ((*b as u64) >> 32) as i64);
                    slot += 2;
                }
                Val::Int(b) => {
                    st.write32(objects::arg_addr(slot), *b);
                    slot += 1;
                }
                other => panic!("a {} stack argument holds {other:?}", k.base),
            },
        }
    }
    if s.thread {
        // The first states: no block yet, then a block with each of INT32_EDGES as
        // rand's state; each with nothing failing, with the first allocation
        // failing and with TlsSetValue failing.
        let e = index % THREAD_EDGES;
        let r = rng.random();
        // The game's code (not `failures`) meets a failed allocation only when
        // memory runs out, which few of its callers check (the engine's arenas do;
        // the others crash): only the thread's own edge states and a few others have
        // one, and the many edge states of the other kinds after them none.
        let mut fails = if s.failures {
            if edge {
                index / THREAD_EDGES % 3
            } else if r < 0.1 {
                1
            } else if r < 0.15 {
                2
            } else {
                0
            }
        } else if edge {
            if index < THREAD_STATES { index / THREAD_EDGES % 3 } else { 0 }
        } else if r < 0.02 {
            1
        } else if r < 0.03 {
            2
        } else {
            0
        };
        // Nor in the states of a kind that says the game would crash on one (game
        // objects allocated unchecked, the C runtime's streams), nor in the game's
        // code over the stdio world, whose files' code allocates its buffers and
        // copies unchecked.
        if ctx.allocations_hold || !s.failures && s.files {
            fails = 0;
        }
        let mut ptd = 0;
        let mut has_block = if edge { e != 0 } else { rng.random() < 0.75 };
        if ctx.allocation_limit.is_some() {
            // A checked OOM path starts in the initialized game thread. Its budget
            // must not instead fail _getptd or TlsSetValue.
            has_block = true;
            fails = 0;
        }
        // A thread without its block makes it at the first _getptd, where a failure
        // (its allocation, TlsSetValue) ends the process in _amsg_exit. The game's
        // thread has its block (_mtinit's) or gets one: no state fails there, and
        // _getptd's own failures are its tests'.
        if !has_block {
            fails = 0;
        }
        if has_block {
            ptd = lay.place(rng, PTD_SIZE, 0)?;
            let mut block = Sparse::new(PTD_SIZE as usize);
            let state = if edge { INT32_EDGES[(e - 1).rem_euclid(INT32_EDGES.len() as i64) as usize] } else { rng.getrandbits(32) };
            block.put_u32(HOLDRAND as usize, state);
            // Its errno and _doserrno (0x8, 0xc): the C runtime's block starts zeroed
            // (_calloc_crt), then holds the last failure's (ENOENT and
            // ERROR_FILE_NOT_FOUND, EACCES and ERROR_ACCESS_DENIED); by the state's
            // index, as no random number may be drawn here.
            let (errno, doserrno) = [(0, 0), (2, 2), (13, 5)][(index % 3) as usize];
            block.put_u32(8, errno);
            block.put_u32(12, doserrno);
            for (off, v) in &fields {
                block.put_u32(*off as usize, *v);
            }
            st.write_sparse(ptd, &block);
        }
        // The number drawn where the C runtime's states would fail too, so that the
        // rest of a state is the same either way.
        let left = if !edge && r < 0.1 { rng.randrange_to(2) } else { 0 };
        let mut left = if fails == 1 { left } else { M32 };
        if let Some(limit) = ctx.allocation_limit {
            left = limit;
        }
        st.write32(TLS, ptd);
        let v = rng.getrandbits(32);
        st.write32(LAST_ERROR, v);
        let v = rng.getrandbits(32);
        st.write32(THREAD_ID, v);
        st.write32(HEAP, heap);
        st.write32(HEAP_START, heap);
        st.write32(HEAP_END, heap + s.heap_size);
        st.write32(LAST_BLOCK, 0);
        st.write32(ALLOC_LEFT, left);
        if s.wide && s.heap_size > DATA_SIZE / 2 {
            let (lo, hi) = (heap - HEAP_HEADER, heap + s.heap_size);
            let overlap = lay.used().iter().find(|s| **s != (lo, hi) && s.0 < hi && lo < s.1);
            assert!(overlap.is_none(), "wide heap [{lo:#x}..{hi:#x}) overlaps {overlap:?}");
        }
        st.write32(TLS_FAILS, (fails == 2) as i64);
    }
    let mut table = 0;
    if !s.pointed.is_empty() {
        table = lay.place(rng, 8 * s.pointed.len() as i64 + 4, 0)?;
        let out = st.reserve(table, 8 * s.pointed.len() + 4);
        for (k, (g, c)) in s.pointed.iter().enumerate() {
            out[8 * k..8 * k + 4].copy_from_slice(&(*g as u32).to_le_bytes());
            out[8 * k + 4..8 * k + 8].copy_from_slice(&(c.entry() as u32).to_le_bytes());
        }
        out[8 * s.pointed.len()..].fill(0);
    }
    st.write32(POINTED_TABLE, table);
    st.write32(civ3_gen_stubs::marks::memo::MEMO_AT, 0);
    if s.recorded {
        let log = lay.place(rng, LOG_SIZE, 0)?;
        let mut results = [0i64; (RESULTS_SIZE / 4) as usize];
        for r in &mut results {
            *r = objects::result(rng);
        }
        if edge {
            results[0] = RESULT_EDGES[(index % RESULT_EDGES.len() as i64) as usize];
        }
        // A kind's own first results, where its function's first calls would
        // otherwise mostly end it (ui.rs's main-screen-keys).
        for (k, r) in ctx.first_results.iter().enumerate() {
            results[k] = *r;
        }
        let queue = lay.place(rng, RESULTS_SIZE, 0)?;
        st.write(queue, &le_words(&results));
        for (a, v) in [
            (LOG_COUNT, 0),
            (PUMP_CLEARS, ctx.pump_clears),
            (POINT_TILE, ctx.point_tile),
            (civ3_gen_stubs::marks::tutorial::SITE_COUNTS, ctx.site_counts),
            (civ3_gen_stubs::marks::map_view::VIEW_JGL, ctx.view_jgl),
            (civ3_gen_stubs::marks::map_view::VIEW_JGL_MARK, if ctx.view_jgl != 0 { civ3_gen_stubs::marks::map_view::VIEW_JGL_MAGIC } else { 0 }),
            (LOG_HASH, FNV),
            (LOG_PTR, log),
            (LOG_END, log + LOG_SIZE),
            (RESULTS, queue),
            (RESULTS_START, queue),
            (RESULTS_END, queue + RESULTS_SIZE),
            (POPUP_ANCHOR, 0),
            (SLOT_POPUP_CHOICES, 0),
            (POPUP_CHOICES_LIST, 0),
            (MENU_TEXT_HASH, FNV),
        ] {
            st.write32(a, v);
        }
        // No line in a popup's field, where no world gave one (net.rs's chat world).
        if !st.contains_write(civ3_gen_stubs::consts::POPUP_ENTERED) {
            st.write32(civ3_gen_stubs::consts::POPUP_ENTERED, 0);
        }
        // No room for the appends' nodes, where no world gave it (net.rs's screen world).
        if !st.contains_write(civ3_gen_stubs::consts::APPEND_ROOM) {
            st.write32(civ3_gen_stubs::consts::APPEND_ROOM, 0);
        }
        // No selection by the selection's stub, where no world asked (net.rs's screen world).
        if !st.contains_write(civ3_gen_stubs::consts::SELECT_SETS) {
            st.write32(civ3_gen_stubs::consts::SELECT_SETS, 0);
        }
    }
    if let Some(then) = &s.then {
        then(rng, lay, st, index, world_.as_mut())?;
    }
    slot!("map_cities");
    search_folders(st, places);
    game_random(st, places);
    stale_below_players(st, places);
    stub_objects(st);
    // The game's version (version_text, 0x20 bytes), which its start reads from
    // Text\version.txt: a text where nothing else set it.
    if let Some(a) = places.get("version_text") {
        if !st.contains_write(*a) {
            let mut b = [0u8; 0x20];
            b[..6].copy_from_slice(b"1.22 F");
            st.write(*a, &b);
        }
    }
    // The address a network game is joined at (mp_join_address, 0x104 bytes), which
    // the join's dialog writes and a joining start copies: an address where nothing
    // else set it, by the state's index (no random number drawn, which would move
    // every test's states).
    if let Some(a) = places.get("mp_join_address") {
        if !st.contains_write(*a) {
            let address: &[u8] = [&b""[..], &b"192.168.1.20"[..], &b"civ3.example.net"[..]][(index % 3) as usize];
            let out = st.reserve(*a, 0x104);
            out[..address.len()].copy_from_slice(address);
            out[address.len()..].fill(0);
        }
    }
    // The plain text run's palette (text_palette), which WinMain sets to the static
    // palette once the screen's mode is set, before any text is drawn, and that
    // palette's jgl palette, which nothing sets after its constructor's 0, in the
    // states of jgl's world (drawing::world), which any drawing needs. No kind sets
    // them (the copies' read of text_palette starts it at the image's 0).
    if ctx.drawing {
        st.write32(places["text_palette"], places["static_palette"]);
        st.write(places["static_palette"] + 4, &[0; 4]);
        // The text's drop-down lists (text_param_lists) where no kind set them:
        // none, as a popup's text leaves them without a picker.
        if !st.contains_write(places["text_param_lists"]) {
            st.write(places["text_param_lists"], &[0; 0x50]);
        }
    }
    st.write32(PCX_HOLD, if ctx.pcx_reads_hold { PCX_HOLD_MAGIC } else { 0 });
    // No text buffer's mark where no kind set one (marks::ui::TEXT_BUFFER_MARK):
    // text_buffer_check_ptr's stub then takes labels as they are.
    if !st.contains_write(marks::ui::TEXT_BUFFER_MARK) {
        st.write(marks::ui::TEXT_BUFFER_MARK, &[0; 4]);
    }
    // The players' wars where no kind wrote any (the tile's has_road_for indexes
    // them by its territory), as a game's are.
    if let Some(first) = places.get("players_at_war") {
        if !st.overlaps_rows(*first, invariants::PLAYER_SIZE, invariants::PLAYERS as i64, invariants::PLAYERS as i64) {
            let rows = invariants::wars(rng, 1.0 / 3.0, invariants::PLAYERS);
            for (p, row) in rows.iter().enumerate() {
                st.write(first + invariants::PLAYER_SIZE * p as i64, row);
            }
        }
    }
    slot!("settle");
    // The stubs' memo of their answers (civ3_gen_stubs::consistent), empty, placed after the rest without a draw,
    // so that the state's placements and the states after it stay as they were; none where no room is left, or
    // without a call log.
    if s.recorded {
        use civ3_gen_stubs::marks::memo::{MEMO_AT, MEMO_COUNT, MEMO_SIZE};
        if let Ok(at) = lay.place_first(MEMO_SIZE, 0) {
            st.write(at, &[0; MEMO_SIZE as usize]);
            st.write32(MEMO_AT, at);
            st.write32(MEMO_COUNT, 0);
        }
    }
    let used = lay.used();
    with_memory(|mem| {
        {
            let _profile = civ3_gen::profile::span("invariants");
            invariants::settle(st, &m.invariant_places, mem);
            invariants::check(st, &m.invariant_places, used, mem)?;
        }
        if !name.is_empty() {
            for (w, why) in &m.reached_inputs {
                st.mark_input(w.clone(), why);
            }
            for (j, w, mark) in &m.reached_args {
                if vals[*j].as_int().is_some_and(|v| mark.test.passes(v)) {
                    st.mark_input(w.clone(), &mark.why);
                }
            }
            if let Some(plan) = &m.plan {
                let _profile = civ3_gen::profile::span("real-values");
                ranges::check(st, plan, &vals, own, edge, used, mem);
            }
        }
        Ok(())
    })
}

fn map_words(args: &[(Where, Kind)], vals: &mut [Val], ctx: &Ctx) {
    if ctx.map_words.is_empty() {
        return;
    }
    for j in 0..args.len() {
        if matches!(args[j].1.base, "map" | "map-world") && matches!(args[j].0, Where::Global(_)) {
            if let Val::Bytes(b) = &mut vals[j] {
                for (w, v) in &ctx.map_words {
                    b.put_u32(4 * *w as usize, v & M32);
                }
            }
        }
    }
}

/// The slots of the objects that the stubs give (helpers.rs's world_object: a new unit, the nearest city, the popup
/// form, a new city, a transport, a leader's name): none where no world wrote one, as else the fill's word there would
/// be the answer wherever it fell among the state's objects.
fn stub_objects(st: &mut State) {
    use civ3_gen_stubs::marks::{city_turn, hall_of_fame, unit_move};
    let slots = [city_turn::SPAWNED_UNIT, city_turn::NEAREST_CITY, city_turn::POPUP_FORM, unit_move::HUT_CITY, unit_move::TRANSPORT, hall_of_fame::HOF_LEADER];
    for at in slots {
        if !st.contains_write(at) {
            st.write32(at, 0);
        }
    }
}

/// players[-1]'s id, count of cities and capital (STALE_PLAYER_FIELDS), another global's fields, where nothing wrote
/// them.
fn stale_below_players(st: &mut State, places: &Places) {
    if let Some(players) = places.get("players") {
        for (off, v) in STALE_PLAYER_FIELDS {
            let at = players - invariants::PLAYER_SIZE + off;
            if !st.contains_write(at) {
                st.write32(at, v);
            }
        }
    }
}

/// The game's random number generator's state (game.h, random at 0x5c), which
/// every game has, any of its LCG's: where a state leaves it unwritten, from the
/// state's seed, so that the draws after it stay.
fn game_random(st: &mut State, places: &Places) {
    if let Some(game) = places.get("game") {
        let at = game + GAME_RANDOM;
        if !st.contains_write(at) {
            let v = (st.seed as u128 * 0x9E3779B97F4A7C15u128 >> 32) as i64 & M32;
            st.write_le(at, v, 4);
        }
    }
}

fn search_folders(st: &mut State, places: &Places) {
    for (name, folder) in SEARCH_FOLDERS {
        if let Some(a) = places.get(name) {
            if !st.starts_write(*a) {
                let out = st.reserve(*a, 0x100);
                out[..folder.len()].copy_from_slice(folder);
                out[folder.len()..].fill(0);
            }
        }
    }
}

const fn slot_index(name: &str) -> usize {
    let n = name.as_bytes();
    let mut k = 0;
    while k < SLOTS.len() {
        let s = SLOTS[k].as_bytes();
        if s.len() == n.len() {
            let mut i = 0;
            while i < n.len() && s[i] == n[i] {
                i += 1;
            }
            if i == n.len() {
                return k;
            }
        }
        k += 1;
    }
    panic!("no such slot");
}

fn civ3_gen_registry() -> &'static Registry {
    crate::generate::registry()
}
