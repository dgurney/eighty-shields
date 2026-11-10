//! The advisors' arguments that real games reach and the golden master's sessions don't pass,
//! each with what passes it (crates/gen-core/src/reached.rs takes them through `reached_args`).

use civ3_gen_controls::engine_controls::{mouse_x, mouse_y, MOUSE_WHY};
use civ3_gen_core::registry::ReachedArg;

fn signed(v: i64) -> i64 {
    v as u32 as i32 as i64
}

/// The screens' mouse handlers, which take a window message's position: any on the screen.
const MOUSE: &[&str] = &[
    "advisors_mouse_down",
    "advisors_mouse_move",
    "culture_advisor_left_down",
    "culture_advisor_mouse_move",
    "domestic_advisor_left_down",
    "domestic_advisor_mouse_move",
    "domestic_advisor_press",
    "domestic_advisor_release_drag",
    "espionage_screen_on_left",
    "espionage_screen_on_move",
    "foreign_advisor_on_left",
    "foreign_advisor_on_move",
    "foreign_advisor_on_right",
    "military_advisor_left_click",
    "military_advisor_mouse_move",
    "military_advisor_right_click",
    "spaceship_screen_click",
    "spaceship_screen_mouse_move",
    "tech_tree_click",
    "tech_tree_move",
    "tech_tree_right_click",
    "trade_click",
    "trade_move",
    "wonders_screen_click",
    "wonders_screen_mouse_move",
];

/// What those handlers pass their position on to.
const PASSED_POSITION: &[(&str, &str)] = &[
    ("advisor_click", "each advisor's left press passes its position on (0x004fa44f, 0x0051f7c1, 0x005326b4, 0x00571d1d, 0x005a93ce, 0x005ac6e0; 0x005a2a20 jumps), as a window message's position is any on the screen"),
    ("advisor_mouse_move", "each advisor's move passes its position on (0x004fba22, 0x0051fe83, 0x005326fc, 0x0056fbdd, 0x005a9d13, 0x005ad992), as a window message's position is any on the screen"),
    ("advisors_hover_tabs", "advisors_mouse_move passes its position on (0x0049e064) and the advisors' moves theirs (0x0052068c, 0x00532be2, 0x0056ffd4, 0x005a9ed6, 0x005adae6), as a window message's position is any on the screen"),
    ("culture_advisor_header_click", "culture_advisor_left_down passes its position on (0x004fa46a), as a window message's position is any on the screen"),
    ("domestic_advisor_column_tip", "domestic_advisor_mouse_move passes its position on (0x0051fe8c), as a window message's position is any on the screen"),
    ("domestic_advisor_header_click", "domestic_advisor_left_down passes its position on (0x0051fc42), as a window message's position is any on the screen"),
    ("military_advisor_unit_menu", "military_advisor_right_click passes its position on (0x00571185), as a window message's position is any on the screen"),
];

/// The screens' slot 0x8c.
const KEYS: &[&str] = &[
    "advisors_key",
    "demographics_key",
    "domestic_advisor_key",
    "espionage_screen_on_key",
    "spaceship_screen_key",
    "tech_tree_key",
    "wonders_screen_key",
];

const WHEEL_WHY: &str = "the slot 0x64 of the window under the pointer (engine_sink_wheel, civ3/engine/event_sink.cpp) gets a WM_MOUSEWHEEL's delta and position: on_wheel (hle/src/user32.cpp) sends only whole notches, 120 each, and the mouse's place on the screen; advisors_pass_on gives the shown screen its own";

fn wheel_delta(v: i64) -> bool {
    let s = signed(v);
    s != 0 && s % 120 == 0 && i16::try_from(s).is_ok()
}

// The host's virtual key (never 0: on_key, hle/src/user32.cpp, drops an unmapped one) with engine_sink_key's bits of shift, control and alt.
fn key(v: i64) -> bool {
    (1..=0xff).contains(&(v & 0xfff8_ffff))
}

const KEY_WHY: &str = "window_key_down (0x00605f10) gives slot 0x8c any key the host sends (on_key, hle/src/user32.cpp) with engine_sink_key's bits of shift, control and alt: as window_raw_key_down (0x00606000) has it, or as the last key of window_character (0x00608970)";

const CHAR_WHY: &str = "window_raw_key_down (0x00606000) passes 0 and window_character (0x00608970) a typed character, sign-extended";

fn position(v: i64) -> bool {
    signed(v) >= 0
}

fn row(function: &'static str, input: &'static str, test: fn(i64) -> bool, why: &'static str) -> ReachedArg {
    ReachedArg { function, input, test, why }
}

pub fn reached_args() -> Vec<ReachedArg> {
    let mut out = Vec::new();
    for function in MOUSE {
        out.push(row(function, "s0", mouse_x, MOUSE_WHY));
        out.push(row(function, "s1", mouse_y, MOUSE_WHY));
    }
    for (function, why) in PASSED_POSITION {
        out.push(row(function, "s0", mouse_x, why));
        out.push(row(function, "s1", mouse_y, why));
    }
    for function in KEYS {
        out.push(row(function, "s0", |v| (-128..=127).contains(&signed(v)), CHAR_WHY));
        out.push(row(function, "s1", key, KEY_WHY));
    }
    for function in ["advisors_pass_on", "domestic_advisor_wheel"] {
        out.push(row(function, "s0", wheel_delta, WHEEL_WHY));
        out.push(row(function, "s1", mouse_x, WHEEL_WHY));
        out.push(row(function, "s2", mouse_y, WHEEL_WHY));
    }
    const SCROLLED: &str = "a scroll bar tells its parent its position (slot 0xe4 or 0xe8, scroll_bar_input.cpp's tell), which scroll_bar_set_position keeps in the range the screen gave it, from 0 to as many rows as there are past a page: a count of the game's, which nothing bounds here";
    for (function, input) in [
        ("culture_advisor_scrolled", "s1"),
        ("military_advisor_scroll_set", "s1"),
        ("military_advisor_scroll_tracked", "s1"),
        ("trade_scrolled", "s1"),
        ("window_scroll_notice", "s1"),
        ("wonders_screen_scrolled", "s1"),
    ] {
        out.push(row(function, input, position, SCROLLED));
    }
    const MILITARY_BARS: &str = "the ids military_advisor_init gives its scroll bars (civ3/ui/advisor_military_input.cpp): 0 to 3, 4 to 9, 12 to 17 and 20 to 23";
    fn military_bar(v: i64) -> bool {
        matches!(signed(v), 0..=9 | 12..=17 | 20..=23)
    }
    const MILITARY_PLAYER: &str = "the person (0x005739ce pushes screen_player) or the player chosen in the form's menu, which lists 1 to 31 and is passed only above 0 (0x00573a53, 0x00572f81)";
    fn civilization(v: i64) -> bool {
        (1..=31).contains(&signed(v))
    }
    const BUILDING: &str = "wonders_screen_fill's loop over the scenario's buildings (0x005d0be5, 0x005d0c04, 0x005d0c56), of which a wonder is any index up to the count the BIQ file gives (scenario_building_count), with no bound here";
    const LEADER: &str = "foreign_advisor_draw_relations and _draw_trade pass places of the eight leaders on the form (place_of, civ3/ui/advisor_foreign.cpp)";
    fn leader(v: i64) -> bool {
        (0..=7).contains(&signed(v))
    }
    const CITY_SPOT: &str = "the selected city's place (0x004f9573, 0x004f9577), or -1 where none is selected (0x004f957b): a tile of a map 16 to 362 wide and high (game_set_up, 0x0054e140, clamp_int)";
    fn spot(v: i64) -> bool {
        (-1..=361).contains(&signed(v))
    }
    out.extend([
        row("culture_advisor_command", "s0", |v| [-2, -1, 0, 0x17].contains(&signed(v)), "culture_advisor_init's Close (0x17, 0x004f92b4), the city view's button (0, 0x004fa81d), and Return and Escape's -1 and -2 (window_key_down, 0x00605f10)"),
        row("domestic_advisor_command", "s0", |v| (-2..=4).contains(&signed(v)), "domestic_advisor_arrange's five buttons, 0 to 4 (0x005228c4..0x00522a16), and Return and Escape's -1 and -2 (window_key_down, 0x00605f10)"),
        row("espionage_screen_on_button", "s0", |v| (-2..=0).contains(&signed(v)), "espionage_screen_setup's OK (0, 0x0052929a) and Close (-1, 0x0052931b), and Return and Escape's -1 and -2 (window_key_down, 0x00605f10)"),
        row("wonders_screen_button", "s0", |v| [-2, -1, 4].contains(&signed(v)), "the screen's one button, 4 (0x005d07d8), and Return and Escape's -1 and -2 (window_key_down, 0x00605f10)"),
        row("culture_advisor_scrolled", "s0", |v| [0, 1].contains(&signed(v)), "its two scroll bars' ids (civ3/ui/advisor_culture.cpp, culture_advisor_init)"),
        row("trade_scrolled", "s0", |v| (0..=2).contains(&signed(v)), "its three scroll bars' ids (civ3/ui/advisor_trade.cpp, bars)"),
        row("military_advisor_scroll_set", "s0", military_bar, MILITARY_BARS),
        row("military_advisor_scroll_tracked", "s0", military_bar, MILITARY_BARS),
        row("military_advisor_draw_cities", "s0", civilization, MILITARY_PLAYER),
        row("military_advisor_draw_type_row", "s2", civilization, MILITARY_PLAYER),
        row("military_unit_captured", "s0", civilization, "the player of military_advisor_list_by_type (0x00572b55), the person or the one the form's menu chose (above 0): a unit's owner, as the call's test says (0x00572b4b)"),
        row("culture_advisor_header_click", "s2", |v| [0, 1].contains(&signed(v)), "whether shift is held, from GetAsyncKeyState (0x004fa45c..0x004fa465)"),
        row("domestic_advisor_header_click", "s2", |v| [0, 1].contains(&signed(v)), "whether shift is held, from GetAsyncKeyState (0x0051fc34..0x0051fc3d)"),
        row("culture_advisor_draw_map", "s1", spot, CITY_SPOT),
        row("culture_advisor_draw_map", "s2", spot, CITY_SPOT),
        row("foreign_advisor_draw_line", "s0", leader, LEADER),
        row("foreign_advisor_draw_line", "s1", leader, LEADER),
        row("foreign_advisor_draw_line", "s2", |v| [0x8000_001f, 0x8000_f800, 0x8000_7c00, 0x8000_0410, 0x8000_0210, 0x8000_0400, 0x8000_0200, 0x8000_8410, 0x8000_4210, 0x8000_8400, 0x8000_4200].contains(&(v & 0xffff_ffff)), "the colours its callers pass by the screen's format (foreign_advisor_draw_relations, _draw_trade)"),
        row("foreign_advisor_knows_pair", "s1", civilization, "each_listed_pair's b, a player of 2 to 31 above its a (civ3/ui/advisor_foreign.cpp)"),
        row("wonders_screen_draw_row", "s0", |v| (0..=31).contains(&signed(v)), "wonders_screen_fill's loop over the players in the game (civ3/ui/advisor_wonders.cpp), of whom nothing keeps the barbarians from a wonder of a city they took"),
        row("wonders_screen_draw_row", "s1", position, BUILDING),
        row("wonders_screen_draw_row", "s2", |v| [0, 1].contains(&signed(v)), "the two calls push 0 for a wonder that stands (0x005d0bdf) and 1 for one being built (0x005d0c50)"),
        row("player_building_wonder", "s0", position, BUILDING),
        row("drop_list_slot_90", "s0", key, "window_raw_key_down's slot 0x90 (0x00606000) gets a key the host sends (on_key, hle/src/user32.cpp) with engine_sink_key's bits of shift, control and alt"),
    ]);
    out
}
