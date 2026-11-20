//! The answer stubs that answer the same question alike within a state (#407).
//!
//! An answer stub takes its result from the state's queue (RESULT), the next one at each call, so a caller
//! that asks the same question twice gets two answers, which no game gives where nothing between the calls
//! changes what the function reads. Each stub of CONSISTENT keeps its answers in the state's memo
//! (marks::memo): the first time a question is asked it takes the queue's next result, as it did, and asks
//! again of the same question give that answer, while still taking their own result, unread, so that the
//! other stubs' answers stay where they were. A question is the stub, its object, its arguments and the state
//! the function reads that its callers change (Term); a stack address among them is taken as the call log
//! records it (popup_anchored), so that both sides, whose frames lie apart, ask alike. QUEUED lists the
//! stubs whose repeated calls see the state change between them in what a stub cannot take, which keep the
//! queue's answers.

use crate::consts::*;
use crate::guest::{l, popup_anchored, Guest, RESULT};
use crate::marks;
use crate::tables::Tables;
use civ3_gen::known::crc32;

/// What a stub's hash takes besides its object and arguments: state that the function reads and that its
/// callers change between two calls of the same arguments.
#[derive(Clone, Copy)]
pub enum Term {
    /// The dword at ecx + the offset.
    This(i64),
    /// The byte at ecx + the offset.
    ThisByte(i64),
    /// The dword at argument k's pointer + the offset, where the pointer is into the state's memory.
    Arg(i64, i64),
    /// The dword of the game object at the offset.
    Game(i64),
    /// The game's random state where argument k's byte is set: the function draws then.
    RandomIf(i64),
}

pub struct Entry {
    pub name: &'static str,
    /// The stack arguments hashed by their low byte: a flag the function reads as a byte, whose caller leaves
    /// what it likes above it, besides the stub's own (Guest::bytes).
    pub bytes: &'static [i64],
    pub terms: &'static [Term],
    /// What the callers read between two calls of the same question, and what of the state the terms take.
    pub why: &'static str,
}

const fn hashed(name: &'static str, why: &'static str) -> Entry {
    Entry { name, bytes: &[], terms: &[], why }
}

const fn bytes(name: &'static str, bytes: &'static [i64], why: &'static str) -> Entry {
    Entry { name, bytes, terms: &[], why }
}

const fn with(name: &'static str, terms: &'static [Term], why: &'static str) -> Entry {
    Entry { name, bytes: &[], terms, why }
}

// A city's improvements (city.h's improvements Bitmap at 0x274, its bits at 0x290) and its owner, which its
// improvements' queries read.
const CITY_IMPROVEMENTS: [Term; 9] = [
    Term::This(0x290), Term::This(0x294), Term::This(0x298), Term::This(0x29c), Term::This(0x2a0), Term::This(0x2a4),
    Term::This(0x2a8), Term::This(0x2ac), Term::ThisByte(0x28),
];

/// The stubs whose repeated calls in a state must agree (#407's list, call sites relative to civ3/).
pub const CONSISTENT: &[Entry] = &[
    hashed("tile_resource_visible_to", "the goods' and tiles' loops between (ui/advisor_trade.cpp:579, game/trade_net.cpp:520, game/ai_units.cpp:1011) write no resource or tech"),
    bytes("player_unit_cost", &[1], "game/ai_production.cpp:1118-1120 and game/city_production.cpp:189 write none of the type's cost, the humans, the difficulty or the flags"),
    hashed("surface_line_height", "only surface_set_font changes the font it reads (engine/drawing.cpp:133), before every listed call (ui/diplomacy_form.cpp:438, ui/choice_lists_draw.cpp:374)"),
    hashed("map_largest_adjacent_sea", "the start loops between (game/map_placement.cpp:615, game/game_start.cpp:516) write no terrain"),
    hashed("city_count_improvements_with_flag", "the AI's and the commands' evaluations between only read (game/ai_production.cpp:168, game/unit_commands.cpp:173)"),
    hashed("player_civ_color", "drawing between (ui/map_view_draw.cpp:198, 438)"),
    hashed("main_screen_tile_to_point", "drawing loops between, which scroll nothing (ui/city_form.cpp:219); its points follow its answer"),
    bytes("combat_occupier_at", &[3], "the scans between only read, and the camp's spawns return (game/world_turn.cpp:808-814)"),
    bytes("unit_army_bonus", &[0], "a fight's rounds change no member's strength (game/fight.cpp:417)"),
    hashed("player_color", "drawing between (ui/main_screen_colonies.cpp:174-183, ui/map_view.cpp:356-366)"),
    bytes("player_can_build_unit", &[2], "the loops between only read, and a capture moves no army (game/unit_finds.cpp:870)"),
    hashed("game_preferences_for", "nothing between writes the preferences (game/combat.cpp:110, game/unit_move.cpp:873)"),
    hashed("player_is_enemy_unit", "a flight over tiles declares no war (game/unit_air.cpp:528-551)"),
    hashed("culture_building_points", "the culture's income writes only what it does not read (game/city_culture.cpp:120)"),
    bytes("player_improvement_cost", &[1], "game/ai_production.cpp:793-795 and the turns to build between only read"),
    hashed("map_river_defence_bonus", "battles and bombards change no terrain or river (game/combat.cpp:281, game/bombard.cpp:83)"),
    hashed("map_food_yield_at", "the city's own tile yields its food per citizen whatever its size (game/map_yields.cpp:163-165)"),
    with("map_commerce_yield_at", &[Term::Arg(5, 0x138)], "the city's size, whose level it reads (game/map_yields.cpp:231), which growth raises between the city tile's yields (game/city_growth.cpp:131-164)"),
    with("map_shield_yield_at", &[Term::Arg(5, 0x138)], "the city's size, whose level it reads (game/map_yields.cpp:199-207), which growth raises between the city tile's yields (game/city_growth.cpp:131-164)"),
    hashed("city_count_citizens_of_race", "the loops between write only their own locals (ui/main_screen_tile_menu.cpp:158-167)"),
    hashed("map_sea_direction", "a ship moved onto the chosen sea keeps its holder (game/city_capture.cpp:645-648); its outputs follow its answer"),
    hashed("game_setup_is_playable", "only the rules' load writes the setup (game/biq/game_rules.cpp:41-64)"),
    hashed("city_largest_adjacent_sea", "units, which move between (game/city_capture.cpp:631-651), change no landmass"),
    hashed("city_order_cost", "the tiles' work and the hurry between write no order (game/ai_city_slots.cpp:146, game/city_hurry.cpp:339-373)"),
    hashed("city_reaches_capital", "the counts and valuations between only read (ui/advisor_trade.cpp:294-298, game/ai_production.cpp:694)"),
    with("city_has_unprotected_improvement", &CITY_IMPROVEMENTS, "the city's improvements, which the capture removes between (game/city_capture.cpp:566-572)"),
    with("city_requires_improvement_to_grow", &[Term::This(0x138)], "the city's size, which growth raises between two assignments of its citizens (game/city_growth.cpp:148-171)"),
    hashed("trade_net_set_unit_path", "the searches cache only themselves, and a worker's two passes and a bounce move no unit the search reads (game/unit_orders.cpp:575-588, game/territory.cpp:516-548); its length follows its answer"),
    hashed("race_player", "nothing between writes a player's race (game/unit_life.cpp:647-650, game/city_raze.cpp:356)"),
    hashed("civilopedia_link", "the Civilopedia's tables are built at its load"),
    hashed("tile_mining_bonus", "the worker's evaluations between only read (game/ai_workers.cpp:165-340)"),
    hashed("player_compute_income", "the deals' valuations between write only their locals (game/diplomacy_value.cpp:177-182, 654, 738)"),
    hashed("city_bombard_defence", "the target scans between only read; the bombard comes after (game/ai_units.cpp:1364, 1536)"),
    hashed("trade_net_tile_connected", "the worker's queries and searches between write no connection (game/ai_workers.cpp:592-936)"),
    hashed("player_tech_chain_depth", "it reads the TECH records alone, constant in play (game/unit_finds.cpp:566-575)"),
    hashed("find_nearest_city", "the bounce's queries between move no city (game/territory.cpp:528-569)"),
    hashed("player_leader_gender", "only a game's setup writes the custom leaders' and the races"),
    hashed("map_river_within", "rivers are terrain, which nothing between changes (game/city_queries.cpp:383-406)"),
    hashed("player_can_research", "the tree's hover and drawing and the deal's items between write no tech (ui/advisor_tree.cpp:719-768, ui/diplomacy_form.cpp:713-723)"),
    bytes("map_military_owner_at", &[3], "every action between two tiles of one unit's choice returns first (game/ai_fleet.cpp:1490-1610, game/ai_units.cpp:1718-1722)"),
    bytes("game_has_setup_kind", &[0], "only the map's and the scenario's loads write what it reads"),
    hashed("map_has_fresh_water", "it reads terrain alone, which the evaluations between leave"),
    hashed("game_setup_has_alliances", "only the rules' load writes the setup (game/biq/game_rules.cpp:58, 66)"),
    hashed("map_colony_blocked", "a worker's two scans write only its city or state before returning (game/ai_workers.cpp:826-905)"),
    hashed("player_ai_adjust_value", "its draw is the stub's own (the haggle's), and the markup's attitude, aggression and difficulty stay (game/ai_diplomacy.cpp:236, game/ai_offers.cpp:74)"),
    with("city_air_defence", &CITY_IMPROVEMENTS, "the city's improvements, which a bombard can destroy between (game/bombard.cpp:219, game/city_raze.cpp:527)"),
    hashed("game_ai_trade_margin", "only the difficulty decides it, which trades leave (game/ai_diplomacy.cpp:866)"),
    hashed("player_optimal_city_count", "no city changes hands and no wonder is lost between (game/player_government.cpp:173, game/diplomacy_value.cpp:524)"),
    with("main_screen_player_sits_out", &[Term::Game(0x64)], "the game's human players (Game+0x64), which an elimination in the first pass changes (game/player_end.cpp:161)"),
    with("city_has_improvements", &CITY_IMPROVEMENTS, "the city's improvements, which a precision strike's bombard can destroy between (game/unit_air.cpp:534-539)"),
    hashed("main_screen_tile_from_point", "nothing between scrolls (ui/main_screen_mouse.cpp:327-345); its tile follows its answer"),
    hashed("trade_net_resource_amount", "the count's and the pick's loops write no resource or trade (ui/advisors.cpp:319-345)"),
    hashed("player_has_resources_for_job", "the searches between change no city, connection or resource (game/ai_units.cpp:1024-1032, game/ai_workers.cpp:491)"),
    with("hash_table_look_up", &[Term::This(0x8), Term::This(0xc)], "the hash's count and buckets, which a recompute of the auto improvements rebuilds between (game/city_production.cpp:845)"),
    hashed("unit_site_unclaimed", "the settler excludes itself and writes only its own target between (game/ai_city_sites.cpp:378, 520-590)"),
    bytes("map_city_site_blocked", &[3], "the founding comes after both checks (ui/main_commands.cpp:247-255)"),
    hashed("main_screen_watches_unit_at", "an airdrop's passengers see for the aircraft's owner alone (game/unit_air.cpp:347-371)"),
    hashed("player_research_turns", "the production's choice writes only its own (game/ai_production.cpp:1200-1222)"),
    hashed("city_form_order_text", "the relabel's loop writes only the item's name (ui/city_form_production.cpp:509-510)"),
    hashed("unit_owner_on_military_map_of", "the search's loops write only their best (game/path_finder.cpp:225)"),
    hashed("map_lake_within", "nothing between changes terrain or a continent's size"),
    hashed("main_screen_unit_on_screen", "the worker does not move, and a network game's battle scrolls nothing (game/worker_jobs.cpp:249-369, game/fight.cpp:189-258)"),
    hashed("city_citizen_at", "drawing between (ui/city_form.cpp:725-730)"),
    hashed("city_naval_bombard_defence", "the bombards' values write only their own arguments (game/ai_units.cpp:493-524)"),
    hashed("path_finder_tile_defended", "the bombards' values only query (game/ai_units.cpp:512)"),
    hashed("map_camp_site_ok", "an iteration that goes on only draws and reads; its writes return (game/world_turn.cpp:791-814)"),
    bytes("game_city_site_value", &[3], "every move or founding between two sites returns (game/ai_city_sites.cpp:491-592, game/ai_fleet.cpp:1915-1937)"),
    hashed("date_units_at_turn", "it reads the setup's time scale alone (game/dates.cpp:202-212)"),
    hashed("main_screen_tile_on_screen", "no hand-written code scrolls between (ui/main_screen_goto.cpp:117-118)"),
    hashed("unit_can_pillage", "every attack or pillage between returns (game/ai_units.cpp:1996-2009)"),
    hashed("tile_road_bonus", "the worker's evaluations only read (game/ai_workers.cpp:169-338)"),
    hashed("path_finder_in_range", "it reads its arguments and the map's size alone (game/path_finder.cpp:139-151)"),
    hashed("player_third_of_relation_1", "the trades between write only their outputs (game/diplomacy_value.cpp:771-814)"),
    hashed("player_war_weariness", "the governments' values write nothing it reads (game/player_ai.cpp:134-176)"),
    hashed("civilopedia_link_record", "the Civilopedia's tables are built at its load"),
    hashed("player_would_trade_tech", "the deals between write nothing of the techs' flavours (game/diplomacy_deals.cpp:419)"),
    hashed("unit_can_build_railroad_at", "the command buttons' two passes write only buttons (ui/main_gui.cpp:416-457)"),
    hashed("city_unit_experience", "the units produced between change no building (game/city_upkeep.cpp:132-164)"),
    hashed("player_text_color", "the messages' drawing between (ui/main_gui.cpp:1559-1600)"),
    hashed("city_can_take_outside_shields", "the sales between write no order (game/city_production.cpp:702-875)"),
    Entry { name: "player_ai_tech_value", bytes: &[1, 2], terms: &[Term::RandomIf(2)], why: "the AI's value with noise draws from the game's random state (game/player_ai.cpp:347-355), which the question takes then" },
    hashed("building_civilopedia_kind", "it reads the rules' wonder flags alone"),
    hashed("map_direction", "it reads the map's size and wrap alone (game/map_queries.cpp:160-177)"),
    hashed("foreign_advisor_first_spoken", "only the advisor's words write what it reads (ui/advisor_foreign.cpp:907, 956)"),
    hashed("city_can_conduct_espionage", "the right-click menu's repeat selects a unit alone (ui/main_screen.cpp:1141)"),
    hashed("unit_find_transport", "only a path search runs between (game/ai_units.cpp:745-759)"),
    bytes("map_near_fresh_water", &[2], "the first job's orders irrigate nothing at once (game/unit_orders.cpp:378-387)"),
];

/// The stubs of #407's list whose repeated calls see the state change between them, which keep the queue's
/// answers: what changes is more of the world than a stub's question can take, a text its callers rewrite in
/// place, or what the worlds leave to the fill, whose bytes would decide the answer.
pub const QUEUED: &[(&str, &str)] = &[
    ("trade_net_connected", "the trade net's connections, which the cities' connections' recompute rewrites between (game/turn_loop.cpp:290, game/trade_net.cpp:112-205)"),
    ("count_units_at", "the units of a tile, which a boat's disembarking changes between (game/ai_fleet.cpp:1912-1958)"),
    ("popup_checked", "the box's bit, which the popup's set and its show change between (ui/main_screen.cpp:1933-1940)"),
    ("city_owner_at", "the city of a tile, which an escort's step can take between (game/unit_move.cpp:934, 1018-1033)"),
    ("player_can_build_improvement", "every city's order, which the scenario's productions set one after another (game/map_scenario.cpp:384, game/player_builds.cpp:206)"),
    ("city_tile_in_area", "the area of a tile, which the removal of each citizen clears between (game/city_raze.cpp:363-366, 419-421)"),
    ("city_resisting_citizens", "each citizen's resistance, which the capture sets between (game/city_capture.cpp:893-907)"),
    ("occupier_at", "the units of a tile, which an escort's step moves between (game/unit_move.cpp:797, 936, 1032-1033)"),
    ("building_owner_at", "the buildings of a tile, which an escort's move removes or takes between (game/unit_move.cpp:675-705, 1029-1030)"),
    ("player_improvements_maintenance", "the cities' upkeep, which the sale of an improvement lowers between (game/player_production.cpp:211-269, game/player_economy.cpp:346-354)"),
    ("player_ai_map_value", "the map's explored tiles, which a traded map reveals between passes (game/ai_diplomacy.cpp:842, 892-893)"),
    ("player_exchanges_resource_with", "the exchanges' bytes, which each trade's export records between (game/ai_diplomacy.cpp:744-779, game/diplomacy_deals.cpp:374-386)"),
    ("player_city_for_message", "the barbarians' camps, which each uprising places between (game/player_techs.cpp:532-563)"),
    ("surface_text_width", "the text it measures, which its callers rewrite in the same buffer between, shortening it until it fits (ui/main_gui.cpp:816, ui/main_screen_colonies.cpp:107-122)"),
    ("font_text_width", "the text it measures, which fit_by_font shortens in the same buffer between (ui/advisor_text.h:68-69)"),
    ("surface_text_width_n", "the text it measures, which an edit field's paint and input rewrite in the same buffer between (ui/edit_field_paint.cpp:47, ui/edit_field_input.cpp:129)"),
    ("advisors_evaluate", "the script's line it reads, which the reader rewrites in the same buffer between (ui/advisors.cpp:233-234, 252-255)"),
    ("map_resource_count", "the good's count, which a resource's running out writes back between (game/world_turn.cpp:681-719), behind a pointer the worlds leave to the fill"),
    ("game_wonder_built", "the game's wonders built, which a scenario's wonder sets between (game/map_scenario.cpp:493-508, game/city_production.cpp:744), behind a pointer the worlds leave to the fill"),
    ("window_shown", "the window's style, whose open bit a scroll bar's opening and closing changes between (ui/edit_field_paint.cpp:158-165, engine/window_geometry.cpp:152), which the worlds leave to the fill"),
    ("city_can_draft", "the city's drafts and size, which a draft changes between (game/ai_city_turn.cpp:181-182, game/city_hurry.cpp:141-155), its drafts (city.h's 0x6c) left to the fill by the worlds"),
    ("city_can_teleport", "the city's teleports this turn, which a teleport counts between (game/unit_move.cpp:1184, city.h's 0x36c), which the worlds leave to the fill"),
];

/// Code that loads `term` into eax, the stub's arguments `depth` bytes further up the stack than at its entry
/// and one push (edx) besides; it keeps every register but eax and the flags.
fn term_code(term: Term, depth: i64) -> Vec<String> {
    match term {
        Term::This(off) => l(&[&format!("mov eax, dword ptr [ecx+{off:#x}]")]),
        Term::ThisByte(off) => l(&[&format!("movzx eax, byte ptr [ecx+{off:#x}]")]),
        // A pointer into the state's memory, else 0 for the term.
        Term::Arg(k, off) => l(&[&format!("mov eax, dword ptr [esp+{}]", 8 + depth + 4 * k), "cmp eax, 0x20000000", "jb 41f",
            "cmp eax, 0x30000000", "jae 41f", &format!("mov eax, dword ptr [eax+{off:#x}]"), "jmp 42f", "41:", "xor eax, eax", "42:"]),
        Term::Game(off) => l(&[&format!("mov eax, dword ptr [{{game}}+{off:#x}]")]),
        Term::RandomIf(k) => l(&[&format!("cmp byte ptr [esp+{}], 0", 8 + depth + 4 * k), "je 43f", "mov eax, dword ptr [{game}+0x5c]",
            "jmp 40f", "43:", "xor eax, eax", "40:"]),
    }
}

/// The memo's entries (marks::memo::MEMO_ENTRIES) a state fills at most: past them a question takes the queue's
/// result as it did, so that a probe always meets an empty entry.
const MEMO_FILL: i64 = marks::memo::MEMO_ENTRIES * 3 / 4;

/// Code that answers in eax the memo's answer of the call's question (its object, ecx for thiscall, its stack
/// arguments and `e`'s terms, mixed from `salt` as FNV-1a mixes), taking the queue's next result unread; a
/// question the memo lacks takes the result, which the memo then keeps. The stub's arguments are `depth` bytes
/// further up the stack than at its entry. It keeps every register but eax and the flags.
pub fn by_args(g: &Guest, e: &Entry, salt: u32, depth: i64) -> Vec<String> {
    use marks::memo::{MEMO_AT, MEMO_COUNT, MEMO_ENTRIES};
    let mut out = l(&["push edx", &format!("mov edx, {salt:#x}")]);
    let mix = || l(&["xor edx, eax", &format!("imul edx, edx, {FNV_PRIME:#x}")]);
    if g.this {
        out.extend(popup_anchored("mov eax, ecx"));
        out.extend(mix());
    }
    for k in 0..g.nargs {
        let at = 8 + depth + 4 * k;
        out.extend(if g.bytes.contains(&k) || e.bytes.contains(&k) {
            vec![format!("movzx eax, byte ptr [esp+{at}]")]
        } else {
            popup_anchored(&format!("mov eax, dword ptr [esp+{at}]"))
        });
        out.extend(mix());
    }
    for &t in e.terms {
        out.extend(term_code(t, depth));
        out.extend(mix());
    }
    // A finaliser's mix, so that the entry's index takes each of the inputs; never 0, the empty entry's key.
    out.extend(l(&["mov eax, edx", "shr eax, 16", "xor edx, eax", "imul edx, edx, 0x85ebca6b", "mov eax, edx", "shr eax, 13",
        "xor edx, eax", "or edx, 1", "push ecx", "push esi", &format!("mov ecx, dword ptr [{MEMO_AT:#x}]"), "test ecx, ecx",
        "jz 30f", "mov esi, edx", "31:", &format!("and esi, {:#x}", MEMO_ENTRIES - 1), "lea eax, [ecx+esi*8]",
        "cmp dword ptr [eax], 0", "je 32f", "cmp dword ptr [eax], edx", "je 33f", "inc esi", "jmp 31b",
        // Asked before: its answer.
        "33:", "push dword ptr [eax+4]"]));
    out.extend(RESULT.iter().cloned());
    out.extend(l(&["pop eax", "jmp 34f",
        // Not yet: the result, kept where the memo has room.
        "32:", &format!("cmp dword ptr [{MEMO_COUNT:#x}], {MEMO_FILL}"), "jae 30f", "push eax"]));
    out.extend(RESULT.iter().cloned());
    out.extend(l(&["pop esi", "mov dword ptr [esi], edx", "mov dword ptr [esi+4], eax", &format!("inc dword ptr [{MEMO_COUNT:#x}]"),
        "jmp 34f", "30:"]));
    out.extend(RESULT.iter().cloned());
    out.extend(l(&["34:", "pop esi", "pop ecx", "pop edx"]));
    out
}

/// The bytes a body's lines before `at` leave pushed: its pushes less its pops, which the stubs' bodies make
/// before their results without a branch between.
fn depth_at(body: &[String], at: usize) -> i64 {
    body[..at].iter().map(|line| if line.starts_with("push ") { 4 } else if line.starts_with("pop ") { -4 } else { 0 }).sum()
}

// The local labels of the code above, which a stub's own body must not use: a jump of its own over the code would
// land at the code's label of the same number.
const LABELS: [&str; 9] = ["30", "31", "32", "33", "34", "40", "41", "42", "43"];

fn apply_to(t: &mut Tables, e: &Entry) {
    let g = t.game_mut(e.name).clone();
    if crate::answers::has_labels(&g.body, &LABELS) {
        panic!("{}'s stub has one of the labels {LABELS:?}, which consistent.rs's code uses", e.name);
    }
    let n = RESULT.len();
    let mut body = Vec::with_capacity(g.body.len() + 64);
    let (mut from, mut k) = (0, 0u32);
    while let Some(at) = g.body[from..].windows(n).position(|w| w == RESULT.as_slice()).map(|p| p + from) {
        body.extend_from_slice(&g.body[from..at]);
        let depth = depth_at(&g.body, at);
        assert!(depth >= 0, "{}'s stub pops more than it pushes before its result", e.name);
        body.extend(by_args(&g, e, crc32(e.name.as_bytes()).wrapping_add(k), depth));
        from = at + n;
        k += 1;
    }
    assert!(k > 0, "{}'s stub takes no result", e.name);
    body.extend_from_slice(&g.body[from..]);
    t.game_mut(e.name).body = body;
}

/// Each listed stub's queue results made its questions' (by_args).
pub fn apply(t: &mut Tables) {
    for e in CONSISTENT {
        apply_to(t, e);
    }
}
