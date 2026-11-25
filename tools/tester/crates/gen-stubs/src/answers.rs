//! What the game's functions give their callers, as their stubs answer (#270):
//! a game stub that returns a value answers what the real function can return,
//! not what the queue of results gives (RESULT), which is any dword. #267 found
//! stubs answering ranks, counts, booleans and indices that no game function
//! returns, which the original then used; a state that holds such an answer is
//! one that no game makes.
//!
//! Each game stub whose function's callers read its result declares the range
//! of that result (Returns), as the function gives it. The tester refuses a
//! stub without one where the original's callers read what the function leaves
//! in eax, and checks every answer at the stub's returns: one outside the range
//! traps the state on both sides (check()), so a stub whose own code answers
//! beyond its range fails its tests rather than testing a state that no game
//! makes. A stub whose body is only a result from the queue gets its range's
//! code (fit()), which maps the result into the range, keeping a result that is
//! in it.

use civ3_gen::util::OrdMap;

// Where the state's memory is: the data regions and the stacks (harness::DATA to
// harness::CODE_BASE), where every object a test makes is. A pointer that a stub
// answers points there.
pub const STATE_LO: i64 = 0x20000000;
pub const STATE_HI: i64 = 0x30000000;

/// The result of a game function as its callers read it: `part` of eax (eax, ax,
/// or al for a C++ bool or char, whose callers read al only), a signed value from
/// `lo` to `hi`, or one of `values`; from `lo` to one less than the dword at the
/// global `count` (civ3_names.h), a record's index below the scenario's count of
/// them, which the state sets, and with `through` the count itself too; or with
/// `pointer`, an address in the state's memory (null too where `null`). `why` says
/// where the range comes from.
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Returns {
    pub lo: i64,
    pub hi: i64,
    pub part: &'static str,
    pub values: &'static [i64],
    pub pointer: bool,
    pub null: bool,
    pub count: &'static str,
    pub through: bool,
    pub why: &'static str,
}

fn part_bits(part: &str) -> u32 {
    match part {
        "eax" => 32,
        "ax" => 16,
        "al" => 8,
        _ => panic!("no part of eax {part}"),
    }
}

impl Returns {
    fn checked(self) -> Returns {
        let bits = part_bits(self.part);
        if !self.pointer && self.count.is_empty() {
            let (lo, hi) = if self.values.is_empty() {
                (self.lo, self.hi)
            } else {
                (*self.values.iter().min().unwrap(), *self.values.iter().max().unwrap())
            };
            if !(-(1i64 << (bits - 1)) <= lo && lo <= hi && hi < 1i64 << (bits - 1)) {
                panic!("a {} result from {lo} to {hi}", self.part);
            }
        }
        self
    }

    /// Whether the dword `v` in eax is an answer in the range.
    pub fn holds(&self, v: i64) -> bool {
        let bits = part_bits(self.part);
        let mut v = v & ((1i64 << bits) - 1);
        if self.pointer {
            return v == 0 && self.null || (STATE_LO..STATE_HI).contains(&v);
        }
        v -= (v >> (bits - 1)) << bits;
        if self.values.is_empty() { self.lo <= v && v <= self.hi } else { self.values.contains(&v) }
    }
}

const NONE: Returns =
    Returns { lo: 0, hi: 0, part: "eax", values: &[], pointer: false, null: false, count: "", through: false, why: "" };

pub fn span(lo: i64, hi: i64, why: &'static str) -> Returns {
    Returns { lo, hi, why, ..NONE }.checked()
}

pub fn span_in(lo: i64, hi: i64, why: &'static str, part: &'static str) -> Returns {
    Returns { lo, hi, why, part, ..NONE }.checked()
}

pub fn one_of(values: &'static [i64], why: &'static str) -> Returns {
    Returns { values, why, ..NONE }.checked()
}

/// A record's index below the dword at the global `count`, or -1 too where `none`.
pub fn index(count: &'static str, why: &'static str, none: bool) -> Returns {
    Returns { lo: if none { -1 } else { 0 }, count, why, ..NONE }.checked()
}

/// A record's index from 0 to the dword at the global `count`, the count too (a
/// search's answer of none).
pub fn index_through(count: &'static str, why: &'static str) -> Returns {
    Returns { count, through: true, why, ..NONE }.checked()
}

pub fn pointer(why: &'static str, null: bool) -> Returns {
    Returns { pointer: true, null, why, ..NONE }.checked()
}

/// A C++ bool: 0 or 1 in al, which is all its callers read.
pub fn boolean(why: &'static str) -> Returns {
    span_in(0, 1, why, "al")
}

// The labels that fit() and check() use, which no stub's own body has.
pub const FIT_LABELS: [&str; 3] = ["93", "94", "95"];
pub const CHECK_LABELS: [&str; 2] = ["96", "97"];

pub fn has_labels(body: &[String], labels: &[&str]) -> bool {
    body.iter().any(|line| line.ends_with(':') && labels.contains(&line.trim_end_matches(':')))
}

/// Hex with its sign and `0x`: Rust's would show a negative as two's complement.
fn plus_hex(v: i64) -> String {
    if v < 0 { format!("-{:#x}", -v) } else { format!("+{v:#x}") }
}

/// Code that puts the part of eax that callers read, sign- or zero-extended as
/// the range's sign wants, in eax (after a push eax).
fn load(r: &Returns) -> Vec<String> {
    if r.part == "eax" {
        return Vec::new();
    }
    let least = if r.values.is_empty() { r.lo } else { *r.values.iter().min().unwrap() };
    let ext = if least < 0 { "movsx" } else { "movzx" };
    vec![format!("{ext} eax, {}", r.part)]
}

fn lines(items: &[&str]) -> Vec<String> {
    items.iter().map(|s| s.to_string()).collect()
}

/// Code that maps a result in eax into the range, keeping one in it: else the
/// range's lowest value plus the result modulo the range's size (unsigned), or
/// the value at that index of `values`. It keeps every register but eax and the
/// flags.
pub fn fit(r: &Returns) -> Vec<String> {
    if r.pointer {
        panic!("a pointer is no result from the queue");
    }
    let lo = r.lo;
    if !r.count.is_empty() {
        // The range's size is the count less lo; with none at all, lo.
        return lines(&[
            "push edx", "push ecx", &format!("mov ecx, dword ptr [{{{}}}]", r.count), if r.through { "inc ecx" } else { "nop" },
            &format!("cmp eax, {lo}"),
            "jl 94f", "cmp eax, ecx", "jl 95f", "94:", &format!("sub ecx, {lo}"), "jle 93f", "xor edx, edx",
            "div ecx", &format!("lea eax, [edx{}]", plus_hex(lo)), "jmp 95f", "93:", &format!("mov eax, {lo}"),
            "95:", "pop ecx", "pop edx",
        ]);
    }
    if !r.values.is_empty() {
        let mut out = lines(&["push edx", "push ecx"]);
        for v in r.values {
            out.push(format!("cmp eax, {:#x}", v & 0xFFFFFFFF));
            out.push("je 95f".into());
        }
        out.extend(lines(&["xor edx, edx", &format!("mov ecx, {}", r.values.len()), "div ecx"]));
        for (k, v) in r.values.iter().enumerate() {
            out.extend(lines(&[
                &format!("cmp edx, {k}"), "jne 94f", &format!("mov eax, {:#x}", v & 0xFFFFFFFF), "jmp 95f", "94:",
            ]));
        }
        out.extend(lines(&["95:", "pop ecx", "pop edx"]));
        return out;
    }
    let size = r.hi - lo + 1;
    let mut out = Vec::new();
    if r.part != "eax" {
        // Only the part is read: the rest is what the real function leaves,
        // which the stub leaves as 0.
        let mask: i64 = if r.part == "ax" { 0xFFFF } else { 0xFF };
        out.push(format!("and eax, {mask:#x}"));
        if lo < 0 {
            out.push(format!("movsx eax, {}", r.part));
        }
    }
    if size >= 1i64 << 32 {
        return out;
    }
    out.extend(lines(&[
        &format!("cmp eax, {lo}"), "jl 94f", &format!("cmp eax, {}", r.hi), "jle 95f", "94:", "push edx", "push ecx",
        "xor edx, edx", &format!("mov ecx, {size:#x}"), "div ecx", &format!("lea eax, [edx{}]", plus_hex(lo)),
        "pop ecx", "pop edx", "95:",
    ]));
    out
}

/// Code that traps (ud2) unless eax holds an answer in the range, which it keeps,
/// as every register; only the flags change.
pub fn check(r: &Returns) -> Vec<String> {
    if r.pointer {
        let mut out = lines(&["push eax"]);
        if r.null {
            out.extend(lines(&["test eax, eax", "jz 97f"]));
        }
        out.extend(lines(&[
            &format!("sub eax, {STATE_LO:#x}"), &format!("cmp eax, {:#x}", STATE_HI - STATE_LO), "jb 97f", "ud2",
            "97:", "pop eax",
        ]));
        return out;
    }
    let mut out = lines(&["push eax"]);
    out.extend(load(r));
    let lo = r.lo;
    if !r.count.is_empty() {
        out.extend(lines(&[
            &format!("cmp eax, {lo}"), "jl 96f", "je 97f", &format!("cmp eax, dword ptr [{{{}}}]", r.count),
            if r.through { "jle 97f" } else { "jl 97f" },
            "96:", "ud2",
        ]));
    } else if !r.values.is_empty() {
        for v in r.values {
            out.push(format!("cmp eax, {:#x}", v & 0xFFFFFFFF));
            out.push("je 97f".into());
        }
        out.push("ud2".into());
    } else {
        out.extend(lines(&[
            &format!("cmp eax, {lo}"), "jl 96f", &format!("cmp eax, {}", r.hi), "jle 97f", "96:", "ud2",
        ]));
    }
    out.extend(lines(&["97:", "pop eax"]));
    out
}

pub fn is_ret(line: &str) -> bool {
    line == "ret" || line.starts_with("ret ")
}

/// `body` with the range's check before each of its returns.
pub fn checked(body: &[String], r: &Returns) -> Vec<String> {
    if has_labels(body, &CHECK_LABELS) {
        panic!("a stub's body has one of the labels {CHECK_LABELS:?}, which the range's check uses");
    }
    let mut out = Vec::with_capacity(body.len() + 8);
    for line in body {
        if is_ret(line) {
            out.extend(check(r));
        }
        out.push(line.clone());
    }
    out
}

// The ranges of the families of results.
pub const MOST: i64 = 0x7FFFFFFF;

/// A count, amount, cost, size or strength: never negative.
pub fn count(why: &'static str) -> Returns {
    span(0, MOST, why)
}

/// One of the 32 players, or none (-1).
pub fn player(why: &'static str, none: bool) -> Returns {
    span(if none { -1 } else { 0 }, 31, why)
}

// The errors of the interface's functions, 0 for none: what jgl.dll's methods
// return, and 0x19 from the exe's load of the library (0x006343d0).
pub const INTERFACE_ERRORS: [i64; 13] = [0, 1, 2, 3, 4, 6, 7, 0xD, 0x10, 0x17, 0x18, 0x19, 0x1C];

pub fn status(why: &'static str) -> Returns {
    one_of(&INTERFACE_ERRORS, why)
}

/// An empty `why` is the constructor's.
pub fn this(why: &'static str) -> Returns {
    pointer(if why.is_empty() { "the object it constructs (this)" } else { why }, false)
}

// The answers of the game stubs whose functions' callers read their results, by stub. Where the
// code of a function shows only some of its results (the rest passed on from deeper calls), the
// range is those it shows, each one the game gives.
fn returns_0(d: &mut OrdMap<&'static str, Returns>) {
    // The C runtime.
    d.insert("_heap_init", span(0, 1, "1 with the heap made, else 0"));
    d.insert("_msize", count("a block's size"));
    // Who holds a tile.
    d.insert("building_owner_at", player("the owner of the building there, or none", true));
    d.insert("city_owner_at", player("the owner of the city there, or none", true));
    d.insert("combat_occupier_at", player("the player whose units hold the tile, or none", true));
    d.insert("occupier_at", player("the player whose units hold the tile, or none", true));
    d.insert("map_military_owner_at", player("the owner of a military unit there, or none", true));
    d.insert("race_player", player("the player of the civilization, or none (its search of the players)", true));
    d.insert("diplomacy_form_choose_player", player("the player chosen to meet, or none", true));
    d.insert("main_screen_choose_player", player("the player chosen, or none (cancelled)", true));
    // The interface's making and drawing: an error.
    d.insert("button_create", status("0, 3 for no parent, 4 for no heap, or window_create's error"));
    d.insert("window_create", status("0 or its steps' errors (the window's base and its surface's)"));
    d.insert("list_part_set_bounds", status("0 or 4"));
    d.insert("window_set_rect", status("window_create's result, or 0x10"));
    d.insert("font_table_create", status("0, 3, 4 or a font's error"));
    d.insert("text_field_create", status("0, 3 or window_create's error"));
    d.insert("popup_clear_choices", status("0 or 4"));
    d.insert("popup_set_cancel_text", status("0, 3 or 4"));
    d.insert("sprite_from_surface", status("0, 7, 0x10 or the jgl's error"));
    d.insert("sprite_draw", status("0, 7, 0x10 or the jgl surface's error"));
    d.insert("player_civ_color", span(-(1 << 0x1f), MOST, "the colour of a civilization's palette, a surface colour"));
    d.insert("surface_draw_wrapped_at", count("the y after the text"));
    d.insert("leader_art_draw", span(-(1 << 0x1f), MOST, "the time it drew at, timeGetTime's"));
    d.insert("flc_open", one_of(&[0, 3, 4, 6, 7, 0x16, 0x17], "what open, load and index return (flc.h's Flc::Error)"));
    d.insert("surface_init", status("0 or the jgl surface's error"));
    d.insert("pcx_read", status("0 or the file's or the surface's error"));
    d.insert("context_menu_set_state", status("0 or the window's error"));
    d.insert("context_menu_check", one_of(&[0, 0xb], "0, or 0xb for an item out of range"));
    // The popup's choices' members (civ3/ui/popup_choices_parts.cpp).
    d.insert("list_part_set_allocation", one_of(&[0, 4], "0, or 4 where the heap has no block"));
    d.insert("list_part_set_arena", one_of(&[0, 4], "0, or 4 where the heap has no block"));
    d.insert("choice_grid_prepare", one_of(&[0, 4], "0, or the list part setter's 4"));
    d.insert("choice_grid_set_arena", one_of(&[0, 4], "0, or the list part setter's 4"));
    d.insert("choice_grid_layout", status("0 or a measure's error"));
    d.insert("text_field_layout", status("0 or a measure's error"));
    d.insert("cursor_update", span(0, 1, "the jgl's pump of a message (slot 0x12c): whether there was one"));
    d.insert("surface_draw_text", count("the x after the text (its x for none), or 3 for an error"));
    d.insert("surface_draw_text_centered", count("the x after the text, or 3 (an error)"));
    d.insert("surface_draw_text_right", count("the x after the text, or 3 (an error)"));
    d.insert("surface_draw_text_fit", count("the x after the text"));
    d.insert("surface_draw_text_in", count("surface_draw_text_in_rect's height"));
    d.insert("surface_draw_text_in_rect", count("the text's height, 0, or 3 (an error)"));
    d.insert("surface_draw_text_lines", count("the lines' height"));
    d.insert("surface_wrap", count("the lines the text wraps to"));
    d.insert("surface_text_width", count("a text's width in pixels"));
    d.insert("surface_draw_wrapped_at", count("the y after the text (civ3/engine/text_flow.cpp)"));
    d.insert("font_text_width", count("a text's width in pixels, 0 without a font"));
    d.insert("surface_line_height", span(1, MOST, "a font's height: every font has one"));
    d.insert("window_contains", span(0, 1, "whether the point is in the window"));
    d.insert("player_compute_income", span(-(1 << 0x1f), MOST, "a player's gold a turn, its income less its costs, of any sign"));
    d.insert("window_shown", span(0, 1, "whether the window is shown"));
    d.insert("popup_none_shown", boolean("whether no popup is shown"));
    d.insert("popup_read_script", status("0 or the script's error"));
    d.insert("text_read_field_pooled", pointer("the field's copy in the engine's string pool", true));
    d.insert("mp_slot_of_player", span(1, 9, "the slot of the session's record that plays the player, one past the eight for none (0x00469780)"));
    d.insert("advisors_hover_tabs", span(0, 1, "whether the mouse is over one of the advisors' tabs"));
    d.insert("feedback_on", span(0, 1, "whether the force feedback has its project (setne)"));
    d.insert("sound_is_playing", span(0, 1, "whether the sound plays"));
    d.insert("feedback_play", span(0, 1, "whether the effect started"));
    // The objects it makes or finds.
    d.insert("continent_construct", this(""));
    d.insert("popup_construct", this(""));
    d.insert("popup_checked", span(0, 0x1FFFF, "the bits of the boxes checked, of up to 17"));
    d.insert("sprite_construct", this(""));
    d.insert("surface_construct", this(""));
    d.insert("font_get", pointer("a font of the table", false));
    d.insert("city_form_building_icon", pointer("the improvement's icon, a sprite of the city screen's array", false));
    d.insert("font_table_get", pointer("a font of the table", false));
    d.insert("terrain_name", pointer("its TERR record's name", false));
    d.insert("player_civ_adjective", pointer("its civilization's adjective, a text of its record", false));
    d.insert("player_civ_formal_name", pointer("its civilization's formal name, a text of its record", false));
    d.insert("player_civ_noun", pointer("its civilization's noun, a text of its record", false));
    d.insert("citizen_list_add", pointer("the citizen added to the list, or null where the list cannot grow", true));
    d.insert("player_spawn_unit", pointer("the new unit, or null", true));
    d.insert("unit_find_transport", pointer("the transport it should board, or null (units::find_transport)", true));
    d.insert("unit_found_city", pointer("the new city, or null (units::found_city)", true));
    d.insert("find_nearest_city", pointer("the nearest city, or null", true));
    d.insert("player_city_for_message", pointer("a city of the player, or null", true));
    d.insert("main_screen_unit_at", pointer("the unit shown at the tile, or null", true));
    // The scenario's load sequence and BIQ write (civ3/game/biq/scenario_file.cpp's Load, and
    // no_default_rules, 5; scenario_writer.cpp's cannot_open, 6): 0 where it loaded or wrote.
    d.insert("scenario_load_sequence", one_of(&[0, 2, 3, 4, 5, 6, 7], "the load file's result, or no default rules (5)"));
    d.insert("animator_remove_animation", span(-(1 << 0x1f), MOST,
        "the effect's next one of the list, or none, which only the animator's queue reads (its world's, EFFECTS_MARK); elsewhere any"));
    // Records' indices.
    d.insert("city_bombard_building", index("scenario_building_count", "the building destroyed, or none", true));
    d.insert("city_naval_bombard_building", index("scenario_building_count", "the building destroyed, or none",
        true));
    d.insert("city_requires_improvement_to_grow", index("scenario_building_count",
        "the improvement it needs to grow, or none (cities::requires_improvement_to_grow)", true));
    d.insert("city_upgrade_type", index("scenario_unit_type_count", "the type it upgrades to, or none", true));
    d.insert("player_best_unit", index("scenario_unit_type_count", "the best type, or none", true));
    d.insert("player_best_tech_from", index("scenario_tech_count", "the tech to steal, or none", true));
    d.insert("player_choose_research", index("scenario_tech_count", "its next research, or none", true));
    d.insert("tile_resource_visible_to", index("scenario_good_count", "the resource the player sees, or none", true));
    d.insert("culture_opinion", span(0, 3,
        "an opinion of the CULT records (five in the rules), as the moods' worlds have"));
    // The real bound is the entries the Civilopedia read from its file; the worlds that index
    // a table by this answer hold 1024 places.
    d.insert("player_text_color", span(-(1 << 0x1f), MOST, "a colour, which only the drawing reads"));
    d.insert("player_dim_color", span(-(1 << 0x1f), MOST, "a colour, which only the drawing reads"));
    d.insert("civilopedia_find_key", span(0, MOST, "an entry's index by its key: its stub's within the Civilopedia's count"));
    // Counts, amounts and strengths.
    d.insert("city_air_defence", count("a strength"));
    d.insert("city_bombard_defence", count("a strength"));
    d.insert("city_naval_bombard_defence", count("a strength"));
    d.insert("city_citizen_at", span(-1, MOST, "a citizen's id in the city's list, or none"));
    d.insert("city_count_citizens_of_race", count("a count of citizens"));
    d.insert("city_count_improvements_with_flag", count("a count of improvements"));
    d.insert("city_count_on_continent", count("a count of cities"));
    d.insert("city_form_unit_row_at", span(-1, MOST, "the row under the point, or none"));
    d.insert("city_improvement_gold", count("an improvement's cost over a divisor"));
    d.insert("city_improvement_shields", count("a quarter of an improvement's cost, or 0"));
    d.insert("city_largest_adjacent_sea", span(-1, 0xffff, "a landmass beside it, or none"));
    d.insert("map_largest_adjacent_sea", span(-1, 0xffff, "a landmass beside the tile, or none"));
    d.insert("city_order_cost", count("the cost of its order"));
    d.insert("city_resisting_citizens", count("a count of citizens"));
    d.insert("city_tourism", one_of(&[0, 2, 4, 6, 8, 0xa, 0xc, 0xe], "0, or 2 to 14 by the wonder's age"));
    d.insert("city_unit_experience", one_of(&[1, 2], "regular, or veteran (the only levels its code gives)"));
    d.insert("city_wealth_income", count("the gold of building wealth"));
    d.insert("count_units_at", count("a count of units"));
    d.insert("culture_building_points", count("a building's culture"));
    d.insert("city_building_age", span(0, 0x7FFF_FFFF, "the years since a building was built: a game's dates' difference, not negative, which nothing bounds above"));
    d.insert("date_units_at_turn", count("the date's time units at a turn"));
    d.insert("fighter_air_bombard_targets", count("a count of targets"));
    d.insert("game_ai_trade_margin", count("the difficulty's margin of the AI's trades"));
    d.insert("history_years_since", count("the years since the book's year (history::years_since)"));
    d.insert("map_commerce_yield_at", count("a tile's commerce"));
    d.insert("map_food_yield_at", count("a tile's food"));
    d.insert("map_shield_yield_at", count("a tile's shields"));
}

fn returns_1(d: &mut OrdMap<&'static str, Returns>) {
    d.insert("map_resource_count", count("a count of the resource"));
    d.insert("map_river_defence_bonus", count("a bonus in percent"));
    d.insert("player_ai_propaganda_target", span(-1, MOST, "a city's id, or none"));
    d.insert("player_ai_sabotage_target", span(-1, MOST, "a city's id, or none"));
    d.insert("player_cities_corruption", count("its cities' corruption"));
    d.insert("player_cities_gold", count("its cities' gold"));
    d.insert("player_gold_paid", count("the gold it pays"));
    d.insert("player_improvements_maintenance", count("a maintenance in gold"));
    d.insert("player_units_maintenance", count("a maintenance in gold"));
    d.insert("player_war_weariness", count("a weariness"));
    d.insert("player_count_resource_offers", span(0, 31, "the players, of the 31 others, that offer it (0x0055e850's loop)"));
    d.insert("player_improvement_cost", span(1, MOST, "a cost, at least 1"));
    d.insert("player_unit_cost", span(1, 0x7d0,
        "a cost, at least 1: a PRTO's shield cost (1000 at most, data/limits.toml) times its difficulty's cost factor / 10 (20 at most in the install's files)"));
    d.insert("player_optimal_city_count", span(1, MOST, "at least 1 (players::optimal_city_count)"));
    d.insert("player_research_turns", span(0, 0x270f, "0 for no tech, else at least 1, 9999 without science"));
    d.insert("player_tech_chain_depth", count("a tech's depth"));
    d.insert("trade_net_resource_amount", count("a count of the resource"));
    d.insert("tile_mining_bonus", count("a TERR record's mining bonus"));
    d.insert("tile_road_bonus", count("a TERR record's road bonus"));
    d.insert("unit_army_bonus", count("a bonus"));
    d.insert("unit_icon_index", count("an icon's index"));
    // The records' sizes.
    d.insert("game_record_size", count("a record's size"));
    d.insert("history_record_size", count("a record's size"));
    d.insert("map_world_record_size", count("a record's size"));
    d.insert("player_record_size", count("a record's size"));
    d.insert("replay_record_size", count("a record's size"));
    d.insert("scenario_record_size", count("a record's size"));
    d.insert("save_game", count("the bytes written, or 0 (save::save_game)"));
    d.insert("scenario_load_from_stream", count("the scenario's size, or 0 (biq::load_from_stream)"));
    d.insert("scenario_save_to_stream", count("the scenario's size, or 0 (biq::save_to_stream)"));
    // Choices, screens and loads.
    d.insert("campaign_screen_show", span(0, 1,
        "the screen's result (0x1aa4), which it clears first and its callers ask for 1 [guess: 1 for a campaign chosen]"));
    d.insert("foreign_advisor_first_spoken", span(0, 7, "the first of the foreign advisor's eight leaders spoken to (0x37f1), or 0 for none"));
    d.insert("game_set_up", span(0, 1, "whether the new game was set up"));
    d.insert("scenario_start_up", boolean("whether the start-up failed (its labels could not be read)"));
    d.insert("engine_start", span(0, MOST, "0, or the error of the part of the engine that failed (engine_start.cpp)"));
    d.insert("game_setup_is_playable", span(0, 1, "whether the GAME section allows the civilization"));
    d.insert("game_start", count("the game's quit code (ui::game_start)"));
    d.insert("game_city_site_value", span(-1, MOST, "a site's value, -1 for none (ai::city_site_value)"));
    for name in ["game_building_kinds", "game_unit_type_kinds", "game_tech_kinds"] {
        d.insert(name, span(0, 0x7FFF, "a bit per kind of build of the governor's fifteen"));
    }
    d.insert("game_preferences_for", span(-(1 << 0x1f), MOST, "the player's preferences, a dword of flags"));
    d.insert("load_game_dialog", span(0, 1, "whether to load again"));
    d.insert("load_game", span(0, 4, "a Load (civ3/include/civ3/game/save.h)"));
    d.insert("file_browser_save", pointer("the file's path, or none where the player cancels", true));
    d.insert("file_browser_load", pointer("the file's path, or none where the player cancels", true));
    d.insert("save_file_dialog", span(0, 1, "whether a file was chosen"));
    d.insert("main_screen_confirm_population_unit", span(0, 1, "the ABANDONBASE popup's choice"));
    d.insert("main_screen_city_box_at", one_of(&[-1, 0, 1, 2], "the part of the city's box under the point, or -1"));
    d.insert("main_screen_tile_from_point", span(0, 1, "whether the point is on a tile"));
    d.insert("map_city_site_blocked", one_of(&[0, 2, 3, 4, 5], "a SiteBlocked code (map_placement.h)"));
    d.insert("map_colony_blocked", span(0, 6, "1, 6, or map_city_site_blocked's code"));
    d.insert("map_direction", span(1, 8, "a direction, 1 to 8"));
    d.insert("unit_bombard_direction", span(-1, MOST,
        "-1 for a network air strike, otherwise map_neighbor_index's 0x005e6d20 search index below the computed range squared, or -1"));
    // The network layer's joins and the connect's state (#88's): DirectPlay's HRESULTs, any dword, of
    // IDirectPlay8Peer::Connect (0x0049ab90's 0x0049ad75) or 0x80158370 where there is no session
    // to join (0x0049aed1, 0x0049aba2), and the state that the message handler leaves (0x0049ad51):
    // above 0 while the connect goes on, which the join's popup tests by sign only.
    d.insert("mp_join_found_host", span(-(1 << 0x1f), MOST, "a join's HRESULT (0x0049ab90)"));
    d.insert("mp_connect_ip", span(-(1 << 0x1f), MOST, "a join's HRESULT (0x0049ab90)"));
    d.insert("mp_join_complete", span(-(1 << 0x1f), MOST, "the connect's HRESULT so far (0x0049ad51)"));
    d.insert("mp_lobby_run", one_of(&[0, 2], "the lobby's result, 0 or 2: GameSpy's 1 and 3 never come (civ3/ui/mp_lobby.cpp)"));
    d.insert("mp_session_run", span(0, 5, "the session's result, 0 to 5 (ui::game_start's cases)"));
    d.insert("mp_connect_direct", boolean("whether it joined the session (0x0047af7c, 0x0047af98)"));
    d.insert("mp_joining_run_address", boolean("whether it joined the session (0x0047b02b, 0x0047b040)"));
    d.insert("path_finder_find", span(-1, MOST, "a path's length, or -1 for none"));
    d.insert("player_ai_adjust_value", span(-(1 << 0x1f), MOST,
        "the value it is given marked up by a draw's share and its attitude, which its stub computes as the original (the products wrap)"));
    d.insert("player_ai_map_value", span(0, 0xBFFF,
        "a map's value (players::map_value): at most 12 for each of the map's tiles, a word's count, in sixteenths"));
    d.insert("player_ai_tech_value", span(10, MOST, "a tech's value, at least least_value, 10 (players::tech_value)"));
    d.insert("player_can_research", span(0, 1, "whether the player can research the tech"));
    d.insert("player_setup_screen_run", span(0, 1, "1 when done, else cancelled (new_game.cpp's screen_done)"));
    d.insert("player_third_of_relation_1",
        player("a third player with the relation, or none (diplomacy_value.cpp's third_of)", true));
    d.insert("popup_show", span(-(1 << 0x1f), MOST,
        "a choice's value, as its caller added them, or -1, 0 or an error (ui::popup_show)"));
    d.insert("scenario_load", span(-1, 1, "whether the scenario loaded [guess: -1 and 0 failures]"));
    d.insert("scenario_load_default", span(-1, 1, "the default rules' load, as scenario_load"));
    d.insert("scenario_reload", span(-1, 1, "the scenario's load, as scenario_load"));
    d.insert("serialize_game_data", count("the records' size, or 0"));
    d.insert("text_open", span(0, 1, "0 where the text's section opened [guess: 1 where not]"));
    d.insert("text_read_line", pointer("the line, or null at the section's end", true));
    d.insert("trade_net_set_unit_path", span(0, 8,
        "the path's first direction (its table at 0x0068d68c), 0 for none"));
    d.insert("unit_ai_seek_city", span(0, 8, "a path's first direction, or 0 (units::ai_seek_city)"));
    d.insert("unit_ai_seek_victory_location", span(0, 8, "a path's first direction, or 0"));
    d.insert("unit_disembark_passengers", span(0, 0, "0 at both its returns"));
    d.insert("world_setup_run", span(-1, 1, "the screen's result, -1 cancelled (ui::world_setup_run)"));
    // And those that only some tests' worlds reach.
    d.insert("scenario_write_file", one_of(&[0, 6], "0, or 6 where the file cannot be opened"));
    d.insert("get_popup_form", pointer("the popup form (0x009d9d48)", false));
    d.insert("map_resource_sprite", pointer("a sprite of its table", false));
    d.insert("map_message_rect", pointer("its rectangle, a member", false));
    d.insert("unit_frame_rect", pointer("its rectangle on the screen, a member", false));
    d.insert("culture_compare_text", pointer("a text of its table", false));
    d.insert("government_leader_title", pointer("a government's leader title, a text of its record", false));
    d.insert("player_leader_possessive", pointer("a leader's possessive, a text of its record", false));
    d.insert("player_leader_name", pointer("a leader's name, a text of its record", false));
    d.insert("scenario_researcher_name", pointer("one of an era's researchers' names, a text of its record", false));
    d.insert("main_gui_command_tooltip", pointer("a command's tooltip, a text of its table", false));
    d.insert("scenario_resolve", pointer("the path it resolves, its argument", false));
    d.insert("text_buffer_check_ptr", pointer("the label within the text buffer, the buffer's start, or none", true));
    d.insert("civilopedia_good_construct", this(""));
    d.insert("civilopedia_building_construct", this(""));
    d.insert("civilopedia_terrain_construct", this(""));
    d.insert("civilopedia_worker_job_construct", this(""));
    d.insert("civilopedia_section_construct", this(""));
    d.insert("airfield_construct", this(""));
    d.insert("flc_player_construct", this(""));
    d.insert("table_construct", this(""));
    d.insert("outpost_construct", this(""));
    d.insert("radar_tower_construct", this(""));
    d.insert("malloc", pointer("a block, or null", true));
    d.insert("calloc", pointer("a block, or null", true));
    d.insert("realloc", pointer("a block, or null", true));
    d.insert("operator_new", pointer("a block, or null", true));
    d.insert("crt_operator_new", pointer("a block of jgl's heap, or null", true));
    d.insert("crt_malloc", pointer("a block of jgl's heap, or null", true));
    // jgl's free (0x1004ebe0) returns nothing; a caller that ends on it (0x10048132's,
    // 0x100481ea's) returns what its _free_dbg's last call, the heap lock's release, left.
    d.insert("crt_free", span(-(1 << 0x1f), MOST, "what jgl's free leaves in eax, which returns nothing"));
    d.insert("building_civilopedia_kind", one_of(&[5, 0xa, 0xb], "its Civilopedia entry kind: 10 for a wonder, 11 for a small wonder, else 5"));
    d.insert("foreign_advisor_next_word_kind", span(0, 2, "the foreign advisor's next word's kind (0x3754), 0 to 2"));
    d.insert("player_leader_gender", span(0, 1, "a leader's gender"));
    d.insert("player_color", span(0, 0xffffff, "a colour, three bytes of the palette's"));
    // Its header and slack (0x1e and 0x100) and the records' sizes, which may
    // be 0 (an empty list's): civ3/game/save.cpp's save_size.
    d.insert("save_size", span(0x11e, MOST, "the save's size, its header and slack at least"));
    d.insert("surface_wrap_line", count("the lines a text wraps to"));
    d.insert("surface_wrap_text", count("the lines a text wraps to"));
    d.insert("text_field_group_text", pointer("a text field group's field's text, or none", true));
    // And those whose callers read no result but through pointers (the
    // recompiler's "maybe"), whose code gives only these.
    d.insert("button_set_default_fonts", one_of(&[0, 3], "0, or 3 (an interface error)"));
    d.insert("popup_set_heading_fonts", one_of(&[0, 3], "0, or 3 (an interface error)"));
    d.insert("text_param_int", one_of(&[0, 3], "0, or 3 (an interface error)"));
    d.insert("text_param_string", one_of(&[0, 3], "0, or 3 (an interface error)"));
    d.insert("window_set_cursor", one_of(&[0, 3], "0, or 3 (an interface error)"));
    d.insert("list_part_set_fonts", one_of(&[0, 3], "0, or 3 (an interface error)"));
    d.insert("button_set_tooltip", one_of(&[0, 4], "0, or 4 (no heap)"));
    // What popup_add_choice, popup_choices_set_kind and the scroll bar's makers return of them.
    d.insert("list_box_add", one_of(&[0, 3, 4], "3 for no text, or name_list_add's 0 or 4 (no heap)"));
    d.insert("choice_list_add", one_of(&[0, 3, 4], "3 for no text, or name_list_add's 0 or 4 (no heap)"));
    d.insert("check_box_attach", status("0, 3 for no parent, or window_create's error"));
    d.insert("radio_list_attach", status("0, 3 for no parent, or window_create's error"));
    d.insert("choice_grid_attach", status("0, 3 for no parent, or window_create's error"));
    d.insert("scroll_bar_create", status("0, 3 for no parent or size, or window_create's or button_create's error"));
    // debug_trace's 0, which the menus' closes pass on (menu_bar.cpp, context_menu_input.cpp).
    d.insert("game_prepare_screens", one_of(&[0], "debug_trace's 0"));
}

fn returns_2(d: &mut OrdMap<&'static str, Returns>) {
    d.insert("process_text_snippet", one_of(&[0, 3, 0xe], "0, 3 or 0xe, the codes its returns give"));
    d.insert("sound_mixer_set_volume", one_of(&[0, 0xa], "0, or 0xa, the codes its returns give"));
    d.insert("player_check_elimination", span(0, 1, "whether the player was eliminated"));
    d.insert("date_format", span(0, 0, "0 at its return"));
    d.insert("trade_net_set_up", span(0, 0, "0 at its return"));
    d.insert("int_vector_destruct", span(0, 0, "0 at its return"));
    d.insert("unit_type_art_frame_count", span(1, 40, "the frames of an animation of the art's, one at least (an art's .ini lists them)"));
    d.insert("window_move", span(0, 0, "0 at its return"));
    d.insert("window_set_cursor_image", span(0, 0, "0 at its returns"));
}

pub fn returns() -> OrdMap<&'static str, Returns> {
    let mut d = OrdMap::default();
    returns_0(&mut d);
    returns_1(&mut d);
    returns_2(&mut d);
    d.insert("text_read_line_pooled", one_of(&[0], "the line's copy in the text buffer's pool: none from the stub, which the labels' load only stores"));
    d.insert("string_pool_reset", span(0, 1, "1 where the pool's arena could not be resized, else 0"));
    d.insert("mp_message_next", pointer("the network layer's next message that came, or none (0x0049b100)", true));
    d.insert("scenario_file_is_tournament", span(0, 1, "whether MPScenario.tmp is one of the five scenarios (0x0059aa50)"));
    d.insert("save_present_with_guid", span(0, 1, "whether the saved game is there with the GUID (civ3/game/save.cpp)"));
    d.insert("mp_departures_handle", span(0, 1, "whether a departed player's slot was handled, which ends the poll's tick (0x00495b00)"));
    d.insert("mp_connect", span(i32::MIN as i64, i32::MAX as i64, "the network layer's connect's HRESULT, any (0x0049af20)"));
    d.insert("mp_local_player_slot", span(0, 31, "the screen's player (0 to 31) outside a network game, else the slot of the network game's records (1 to 7, 0x0090fc44 on, 0x63c each) whose player is the local one, or 0 for none (0x00495ab0)"));
    for name in BOOLS {
        d.insert(*name, boolean("a C++ bool, of which its callers read al"));
    }
    d
}

// The functions that give a C++ bool, 0 or 1 in al, of which their callers read al alone
// (gen-config's registers.rs): their tests, flags and searches.
const BOOLS: &[&str] = &[
    "advisor_quip", "advisors_can_close", "advisors_hover_tabs", "campaign_chosen", "campaign_record_add",
    "campaign_record_all_won", "city_can_add_specialist", "city_can_conduct_espionage", "city_can_draft",
    "city_can_take_outside_shields", "city_can_teleport", "city_confirm_production_switch",
    "city_draft", "city_draw_units", "city_form_draw_highlighted_yields", "city_form_hover_tile",
    "animation_complete", "city_has_improvements", "city_takes_special_bombard",
    "city_has_unprotected_improvement", "city_next_in_queue", "city_reaches_capital", "city_tile_in_area",
    "culture_advisor_advice", "domestic_advisor_advice", "foreign_advice_text", "game_check_victory",
    "game_has_setup_kind", "game_setup_has_alliances", "game_wonder_built", "gamespy_staging_run", "hash_table_look_up",
    "labels_load", "main_menu_new_game", "main_screen_confirm_disband", "main_screen_confirm_sacrifice",
    "main_screen_confirm_upgrade", "main_screen_hides_unit", "main_screen_player_sits_out", "main_screen_issue_command",
    "main_screen_mode_target", "main_screen_move_unit", "main_screen_show_tile", "main_screen_tile_on_screen",
    "main_screen_unit_on_screen", "main_screen_watches_unit_at", "map_camp_site_ok", "map_has_fresh_water",
    "map_lake_within", "map_near_fresh_water", "map_resource_site_ok", "map_river_within", "map_sea_direction",
    "military_advisor_advice", "advisors_hover_tabs", "mp_check_current_combat", "mp_fight", "mp_holds_unit", "mp_unit_busy",
    "map_view_draw", "palace_can_upgrade", "path_finder_in_range", "path_finder_tile_defended",
    "player_ai_would_meet_with", "player_ai_make_up_deal",
    "player_ai_propose_loan", "player_ai_propose_passage", "player_ai_peace_terms", "player_ai_crowded_by",
    "player_capitals_share_landmass", "player_can_build_improvement",
    "player_can_build_unit", "player_can_do_worker_job", "player_can_import_from",
    "player_exchanges_resource_with", "player_has_resources_for_job", "player_has_wonder", "player_imports_resource",
    "player_in_game", "player_is_enemy_unit", "player_roll_to_declare_war", "player_trade_route_to",
    "player_uses_received_resource", "player_would_trade_tech", "science_advisor_advice", "screens_free",
    "startup_init", "trade_advisor_advice", "trade_net_connected", "trade_net_tile_connected", "unit_add_escorter",
    "unit_can_build_railroad_at", "unit_can_move", "unit_can_pillage",
    "unit_check_bombard_target", "unit_check_rebase_target", "unit_has_military_ability", "unit_owner_on_military_map_of",
    "unit_prepare_bombard", "unit_prepare_nuke", "unit_site_unclaimed",
];

// The answers of the callbacks that stand for one game method each (`Tables::callbacks`), whose callers
// read their results; the generic ones (thiscall1, ...) answer none (generic_check).
fn callback_returns_0(d: &mut OrdMap<&'static str, Returns>) {
    d.insert("sound_amb_type", span(5, 5, "an AMB sound's type, 5, which sound_amb_construct gives it (civ3/engine/audio.cpp)"));
    d.insert("sound_playing", span(0, 1, "whether a sound plays (its slot 0x5c, sound.dll's): 0 or 1"));
    d.insert("sound_loaded", span(0, 1, "whether a sound's file is loaded (its slot 0x60, sound.dll's), which the palace view's hover tests for 0 (0x0057cacd): 0 or 1"));
    d.insert("sound_amb_load", span(0, 1, "an AMB sound's load (its slot 0xc4, sound.dll's): 0 where it loads, else its failure [guess: 1]"));
    d.insert("sound_wave_open", span(0, 1, "a WAV sound's open (its slot 0x90, sound_wave_open, civ3/engine/audio.cpp): 0 where it loads, else its failure, which its one caller only tests for 0 (0x0040567b) [guess: 1]"));
    d.insert("sound_wave_type", span(1, 1, "a WAV sound's type, 1, which sound_wave_construct gives it (civ3/engine/audio.cpp)"));
    d.insert("art_read_ini", span(0, 0, "a unit type's art's INI's reader (its slot 8, 0x00404ab0): 0 at its one return (0x0040580f)"));
    d.insert("menu_scroll_hook", span(0, 1, "the right-click menu's scroll: 0 for no menu, else 1 (0x004d7ce0)"));
    d.insert("jgl_hwnd", span(-(1 << 0x1f), MOST, "the window's handle, which only Windows reads"));
    d.insert("jgl_width", span(1, 0x7fff, "the window's width (jgl's GetWidth)"));
    d.insert("jgl_height", span(1, 0x7fff, "the window's height (jgl's GetHeight)"));
    d.insert("jgl_is_rgb565", span(0, 0, "IsRGB565 (0x1003bf10) is `xor eax,eax; ret`: every jgl surface is RGB555 (jgl/include/jgl/surface.h, SurfaceFormat)"));
    d.insert("jgl_instance", span(-(1 << 0x1f), MOST, "the module's instance handle, which only Windows reads"));
    for name in ["jgl_set_mode2", "jgl_set_mode3", "jgl_set_mode5", "jgl_set_mode4"] {
        d.insert(name, span(0, 1, "0 where jgl set the display, else its failure [guess: 1]"));
    }
    d.insert("surface_color_key", span(0, 0xffff, "a surface's colour key, a 16-bit colour"));
    d.insert("wonders_run", one_of(&[0, 0, 0x70, 0x75, 0x77, 0x7b],
        "the key the wonders screen kept as it ran: none, or F1 to F12 but F7 (wonders_screen_key)"));
    d.insert("gamespy_connecting_fails", one_of(&[0], "the modal loop's result, which the connect's run ignores, returning its connected (0x0053a4df)"));
    d.insert("mp_joining_run", span(0, 1, "whether the join was cancelled, which the loop leaves in eax"));
    d.insert("victory_status_run", one_of(&[0, 0, 0x70, 0x76, 0x78, 0x7a],
        "the key the victory status kept as it ran: none, or F1 to F11 but F8 (victory_status_key_down, victory_status_raw_key)"));
    d.insert("mp_nick_typed", one_of(&[0], "the popup's text set, as popup_text's (its slot 0x170), leaves eax 0 here"));
    d.insert("popup_text", span(0, 1,
        "popup_read_script's: 0 at its section's end, 1 where the section is not found (popup.h); its callers give a key"));
    d.insert("surface_width", span(0, 0x7fff, "a surface's width"));
    d.insert("sprite_palette", span(-(1 << 0x1f), MOST, "a jgl sprite's palette, which only jgl's set_palette reads"));
    d.insert("surface_height", span(0, 0x7fff, "a surface's height"));
    d.insert("advisor_kind", span(0, 6, "one of the six advisors, or 6 for none (advisors.h)"));
    d.insert("advisor_own_kind", span(0, 6, "one of the six advisors, or 6 for none (advisors.h)"));
    d.insert("advisor_screen_key", span(0, 1, "whether the screen took the key, 0 or 1 (0x004fd2d0, 0x005a2a30)"));
    d.insert("hash_too_full", boolean("whether a PlayerHash's keys fill more than half its buckets (0x0056bb50)"));
    d.insert("tile_bool1", boolean("a tile's test of a player's (map.h's Tile slots)"));
    d.insert("tile_bool0", span(0, 1, "a tile's test, 0 or 1 (map.h's Tile slots)"));
    d.insert("tile_overlays_any", span(-(1 << 0x1f), MOST,
        "a tile's overlays as a player knows them, a dword of flags"));
    d.insert("tile_dword0", span(-(1 << 0x1f), MOST, "a tile's dword field (its features' flags, ...)"));
    d.insert("tile_byte0", span_in(-0x80, 0x7f, "a tile's byte field (its rivers, its territory), in al", "al"));
    d.insert("tile_territory", span_in(0, 0x1f, "the tile's territory, a player or none (0), in al", "al"));
    d.insert("tile_word0", span_in(-0x8000, 0x7fff, "a tile's word field (an id, -1 for none), in ax", "ax"));
    d.insert("tile_nibble0", span(0, 0xf, "four bits of a tile's terrain"));
    d.insert("tile_stage", one_of(&[0, 2, 3, 4], "`version` where it is 2 to 4, else 0"));
    d.insert("player_attitude", span(-0x16a, 0x16a,
        "a hostility, within half the map's width and height (players::attitude_toward), the largest map's 362"));
    d.insert("player_mood", span(0, 4, "0 to 4 (player.h's mood_toward)"));
    d.insert("player_relation_score", span(0, 0x7ff8,
        "8 times half the sum of two counts of declarations of war and 1 (players::relation_score), a multiple of 8, which its stub keeps"));
    d.insert("player_eight", span(8, 8, "8 (player.h's eight)"));
    d.insert("player_best_government", index("scenario_government_count", "the GOVT the AI would pick, or none",
        true));
    d.insert("city_best_worker_tile_slot", span(0, 0x14,
        "a tile of its area, 1 to 20, or 0 (city.h's best_worker_tile)"));
    d.insert("city_defenders_wanted", count("the defenders the AI wants in it (city.h)"));
    d.insert("unit_step", one_of(&[0, 1, 2, 3, 4, 10],
        "its step (slot 0x4c, units::escorted_step): 0 if it moved, 1 if not, 10 while held, else an attack's 0, 2, 3 or 4 (units::after_win)"));
    d.insert("unit_escorts_needed", span(1, 3, "the escorters it wants, 1 to 3 (unit.h's escorts_needed)"));
    d.insert("unit_count_2c", count("a count its slot 0x2c keeps, from 0"));
    d.insert("unit_tile_value", count("slot 0x2c's count, halved, raised by 2 or 4, or 0"));
    d.insert("unit_target_value", span(-(1 << 0x1f), MOST,
        "its AI's value of a target (units::ai_target_value): 1, or the target type's cost in fifties of shields and more by its attack and defence, which the PRTO reader leaves unbounded (unit_type_read), _ftol's 0x80000000 past an int"));
    d.insert("city_level", span(0, 1, "whether it is a metropolis, or a city or larger (city.h)"));
    d.insert("city_method_6c", span(0, 1, "0 or 1 at its returns"));
    d.insert("city_count_44", count("a count its slot 0x44 keeps, from 0"));
    d.insert("city_worst_worked_tile_slot", span(0, 20, "the tile of its area it gives up first (city.h's worst_worked_tile), 1 to 20, or 0 for none"));
    d.insert("city_supported_units", count("the units of its owner whose home it is (city.h)"));
    d.insert("city_worker_job", span(2, 0xe,
        "a worker's job state, 2 to 0xe, for the tile its city's best_worker_tile chose (unit_orders.cpp's auto_city_tiles)"));
    d.insert("city_instruct_worker", span(0, 0xe, "no orders, or a worker's job state, 2 to 0xe (unit.h's State)"));
    d.insert("player_compare_races", span(0, 0x64, "50, 100 or the mean of the flavours' affinities below 100"));
    d.insert("civ_leader_title", pointer("its leader's title", false));
    d.insert("sprite_palette_part", pointer("the art's palette", false));
    d.insert("window_run", span(0, 1, "0, or 1 where the loop ran (the window's run, 0x0061cc50)"));
    d.insert("popup_can_show", span(0, 1, "whether the popup is shown (popup.h's can_show)"));
    d.insert("surface_dc", span(-(1 << 0x1f), MOST, "a device context's handle, which only Windows reads"));
    d.insert("voice_set_targets", span(-(1 << 0x1f), MOST, "DirectPlay Voice's HRESULT, of which the game passes on the errors (0x0049bd91)"));
    d.insert("surface_lock_bits", pointer("the surface's pixels (jgl's LockBits)", false));
    d.insert("record_size", count("a record's bytes (player.h's record_size)"));
    d.insert("civ_free_tech", index("scenario_tech_count", "one of its free techs, or none (civilization.h)", true));
    d.insert("player_tech_value", span(10, MOST, "the AI's value of a tech, at least least_value, 10 (players::tech_value)"));
    d.insert("player_map_value", span(0, 0xBFFF,
        "the value of a map (players::map_value): at most 12 for each of the map's tiles, a word's count, in sixteenths"));
    d.insert("player_consider_trade", one_of(&[0x24, 0x25, 0x26, 0x27, 0x28, 0x2a, 0x2b, 0x2c],
        "the AI's answer to a deal (players::consider_trade's answers)"));
    d.insert("civ_has_trait", span(0, 1, "0 or 1, its bit of the traits (civilization.h)"));
    d.insert("civ_aggression", span(-2, 2, "its aggression adjusted by the game's settings (civilization.h)"));
    d.insert("thiscall0_ok", status("a popup's showing (its slot 0x184): mostly 0, else an error"));
    d.insert("menu_run", span(-1, 6, "a context menu's item, or none (-1)"));
    d.insert("thiscall0_type", span(-1, 2,
        "a city's choice of a unit type: none, or one of the world's first three"));
    d.insert("thiscall2_type", span(-1, 2,
        "a city's choice of a unit type: none, or one of the world's first three"));
    d.insert("city_unit_type_choice", one_of(&[-1, 0, 1],
        "a city's choice of a unit type: none, or one of the first two"));
    d.insert("thiscall0_landmass", span(0, 3, "a unit's sea: one of the world's four landmasses"));
    d.insert("player_choice_of_research", span(-1, 5,
        "an AI's choice of research: a tech of the world's, its count, or none"));
    d.insert("player_weakest_target_city", span(-1, 5, "the id of its foes' weakest city on a landmass, of the world's 6 at most, or none"));
    d.insert("player_unit_to_disband", pointer("a unit to disband, or none", true));
    d.insert("map_record", span(0, 7, "the scenario's GOOD count, as the map's resources' counts hold"));
    d.insert("map_site_value", one_of(&[-1, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12],
        "a site's value, -1 for none, else above 0 (ai::city_site_value), small"));
    d.insert("map_hut_site_ok", span(0, 1, "whether a hut may stand there, a bool"));
    d.insert("map_has_fresh_water_guest", boolean("whether the tile has fresh water"));
    d.insert("tile_terrain_index", span(0, 0xd, "one of the 14 terrains"));
    d.insert("tile_player_index", span(-1, 0x1f, "the owner of the tile's city or building, or none"));
    d.insert("tile_terrain_rule", span(-1, 0xd, "a terrain to turn it into, or none"));
    d.insert("nuke_terrain_rule", span(-(1 << 0x1f), MOST,
        "TERR's pollution_effect (0x74), read as a signed dword without a clamp by its reader and tile_terrain_rule_74"));
    d.insert("record_write", span(0, 0x3c, "the bytes a record's write wrote"));
    d.insert("dataio_write", count("the bytes written, or 0 (player.h's write)"));
    d.insert("dataio_read", count("the bytes read, or 0 (player.h's read)"));
    d.insert("campaign_read", count("the bytes the campaigns' record read"));
    d.insert("save_record_write", span(4, 0x40, "the bytes an object's record took, never 0 (save_body.rs)"));
    d.insert("save_record_serialize", count("the bytes the network queue's record took, or 0 for a read cut short"));
}

pub fn callback_returns() -> OrdMap<&'static str, Returns> {
    let mut d = OrdMap::default();
    callback_returns_0(&mut d);
    d
}
