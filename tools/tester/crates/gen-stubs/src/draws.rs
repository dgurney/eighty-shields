//! The draws that the stubs make for their functions (#401). A stub of a function that
//! draws from the game's random numbers or the C runtime's rand would otherwise leave the
//! generator where it was, and a draw of the tested function after it would see a state
//! that no game reaches. `civ3-tester draws` lists the stubs whose function can draw where
//! a tested function draws from the same generator after a call of the stub; each of them
//! has an entry here, which the tool prints beside it, and which `apply` turns into the
//! stub's draws: exactly those the function makes where its arguments or the globals
//! decide them, else as a bit of its answer says (the queue's value, which stands for what
//! the callers' worlds do not hold), as many as the function makes on the path its entry
//! names, or for a function that can draw several times there, one and as many more as other
//! bits of it say (`Several`). An entry without draws says why the function makes none in its
//! callers' states.
//!
//! The draws are helpers.rs's: a step of the game's generator (`game_draws`) or a call of
//! rand (`rand_draw`). They keep every register, so they go before the stub's own code,
//! right after its read of the queue or before its returns.

use crate::answers::is_ret;
use crate::guest::RESULT;
use crate::helpers::{game_draws, rand_draw};
use crate::tables::Tables;

/// What a stub does for its function's draws of one generator.
#[derive(Clone, Copy, Debug)]
pub enum How {
    /// `n` draws where bit `bit` of the queue's value is set.
    Bit(u32, usize),
    /// Where its generator's bit of the queue's value is set, one draw and as many more as
    /// that generator's count bits of it say, up to `most`: for a function that draws once
    /// or several times on a path its callers' worlds do not hold.
    Several(u32),
    /// `n` draws in every call.
    Always(usize),
    /// As many draws as the dword argument at [esp+off], where it is above 0.
    PerArgument(i64),
    /// `n` draws where the dword argument at [esp+off] is not 0.
    IfArgument(i64, usize),
    /// `n` draws where the byte argument at [esp+off] is not 0.
    IfByteArgument(i64, usize),
    /// `n` draws where the stub answers other than 0 (a unit, a city).
    IfAnswer(usize),
    /// The code of `custom`, after the read of the queue.
    Custom(fn(&str) -> Vec<String>),
    /// The stub's own body makes them, as its declaration says.
    Own,
    /// None: the function makes none in its callers' states, as `why` says.
    Never,
}

pub struct Draw {
    pub stub: &'static str,
    /// "game" (the game's generator, random_step's) or "rand".
    pub generator: &'static str,
    pub how: How,
    /// The function's draws of the generator that decide it: their code, conditions and
    /// counts.
    pub why: &'static str,
}

const fn d(stub: &'static str, generator: &'static str, how: How, why: &'static str) -> Draw {
    Draw { stub, generator, how, why }
}

use How::*;

// The bits of the queue's value that decide the draws of the game's generator and of rand
// where an answer does: bits no stub's own code tests, so that they stay independent of
// what it answers.
const GAME_BIT: u32 = 5;
const RAND_BIT: u32 = 6;
// The bits that count a `Several`'s draws beyond its first: 8 to 15 for the game's generator,
// 16 to 23 for rand's.
const GAME_COUNT: u32 = 8;
const RAND_COUNT: u32 = 16;
// The most draws a `Several` makes beyond its first: all its count's eight bits.
const MANY: u32 = 0xff;

/// The draws that a stub of a function's network game's poll would skip: mp_poll
/// (0x00495a70) runs only in a network game (is_multiplayer) and draws only while it
/// applies a message of another player's from the session's queue (0x00468b70, its loop on
/// 0x0047b470's message): the platform's, and no message is a state the game reaches.
const POLL: &str = "the game's numbers only through mp_poll (0x00495a70), which draws only in a network game while it \
                    applies a message of another player's from the session (0x00468b70's loop on 0x0047b470): the \
                    platform's, and none arriving is a state a game reaches";

/// The draws that the animator's shake would make: screen_shake (0x004f0660) runs only where
/// the animator's `shaking` byte (0x1919) is set (animator_update, 0x004ef370 and 0x004ef388),
/// which nothing sets: its only writes store 0 (0x004ee88a, the constructor's, and 0x004eeaf1,
/// animator_reset's), and the animator is a global (0x00a268b8) that no other code writes
/// through.
const SHAKE: &str = "rand only through screen_shake (0x004f0660), behind the animator's shaking byte (+0x1919: \
                     0x004ef370, 0x004ef388), whose only writes store 0 (0x004ee88a, 0x004eeaf1)";

pub const DRAWS: &[Draw] = &[
    // The diplomacy screen and the AI's meetings, which open it.
    d("diplomacy_form_do_diplomacy", "game", Bit(GAME_BIT, 1),
        "the person's leaving with the AI offended rolls for war once (diplomacy_form_close, diplomacy_form.cpp:190, \
         roll_to_declare_war's one draw outside a network game, attitude.cpp:306)"),
    d("diplomacy_form_do_diplomacy", "rand", Bit(RAND_BIT, 1),
        "its words without a message draw once (diplomacy_form.cpp:1102, where not at war), and the leader's art \
         sways at most once a frame (leader_art_draw's stub's rand)"),
    d("player_ai_warn_intruder", "game", Custom(screen_meeting),
        "only through the diplomacy screen it opens for the screen's person (ai_diplomacy.cpp:369): its draws, as \
         diplomacy_form_do_diplomacy's entry says"),
    d("player_ai_warn_intruder", "rand", Custom(screen_meeting),
        "only through the diplomacy screen it opens for the screen's person (ai_diplomacy.cpp:369): its draws, as \
         diplomacy_form_do_diplomacy's entry says"),
    d("player_ai_threaten_intruder", "game", Custom(screen_meeting),
        "only through the diplomacy screen it opens for the screen's person (ai_diplomacy.cpp:390): its draws, as \
         diplomacy_form_do_diplomacy's entry says"),
    d("player_ai_threaten_intruder", "rand", Custom(screen_meeting),
        "only through the diplomacy screen it opens for the screen's person (ai_diplomacy.cpp:390): its draws, as \
         diplomacy_form_do_diplomacy's entry says"),
    d("player_make_peace", "game", Bit(GAME_BIT, 1),
        "its deals' expiry opens the diplomacy screen (player_expire_deals), whose leaving rolls for war once"),
    d("player_ai_choose_war", "game", Bit(GAME_BIT, 1),
        "one draw for each player it could plot against past the treaties' checks (cannot_plot_war_against, \
         attitude.cpp:322): the players' records decide how many, one for one such player"),
    d("player_ai_propose_trade", "game", Bit(GAME_BIT, 1),
        "a proposal's haggle draws once (player_ai_adjust_value, ai_diplomacy.cpp; propose_luxury's)"),
    d("player_ai_propose_trade", "rand", Bit(RAND_BIT, 1),
        "a proposal found draws once for whether it is made (one_in, ai_diplomacy.cpp:229 and 598)"),
    d("player_ai_offer_embargo", "game", Bit(GAME_BIT, 1), "its haggle draws once (player_ai_adjust_value)"),
    d("player_ai_adjust_value", "game", Own, "its stub draws once where it haggles outside a network game"),
    d("player_ai_tech_value", "game", Own, "its stub draws the noise's two draws (helpers.rs's tech_value)"),
    d("player_ai_tech_value", "rand", Never,
        "rand only where a network game draws its noise (player_ai.cpp:349), which is behind the test that it is not \
         one (player_ai.cpp:348): is_multiplayer reads multiplayer_state, which nothing between them writes"),
    d("leader_art_draw", "rand", Own, "its stub draws as its sway can (late.rs, leader_art_draw's body)"),
    d("government_leader_title", "rand", Own, "its stub draws once where the record has titles to choose from"),
    d("scenario_researcher_name", "rand", Own, "its stub draws once where the era has names to choose from"),
    d("mp_pump", "rand", Never,
        "rand only by leaving the diplomacy screen where it is open (0x00a360a7, the form's open byte at +0xea7, \
         then diplomacy_form_leave's advisor's words); its tested caller diplomacy_form_do_diplomacy calls it only \
         in a network game after returning where the screen is open (diplomacy_form.cpp:894)"),
    // Espionage: each draws against its chance once the target city is there (and a second time for the
    // thefts' and missions' success or exposure, once per citizen for propaganda), which the Espionage
    // object's city and the city list decide.
    d("espionage_establish_embassy", "game", Bit(GAME_BIT, 1), "one draw where its city is (espionage_outcomes.cpp:251)"),
    d("espionage_investigate_city", "game", Bit(GAME_BIT, 1), "one draw where its city is (espionage_outcomes.cpp:291)"),
    d("espionage_steal_tech", "game", Bit(GAME_BIT, 1),
        "one draw where its city is, a second where it is not caught (espionage_outcomes.cpp:314, 320)"),
    d("espionage_steal_world_map", "game", Bit(GAME_BIT, 1),
        "one draw where its city is, a second where it is not caught (espionage_outcomes.cpp:374, 379)"),
    d("espionage_plant_spy", "game", Bit(GAME_BIT, 1),
        "one draw where its city is and no spy was caught there (espionage_outcomes.cpp:402)"),
    d("espionage_steal_plans", "game", Bit(GAME_BIT, 1),
        "one draw where its city is, a second on a success (espionage_outcomes.cpp:441, 203)"),
    d("espionage_spread_propaganda", "game", Bit(GAME_BIT, 1),
        "one draw for each of the city's citizens (espionage_outcomes.cpp:507): one for a city of one, lost"),
    d("espionage_sabotage_production", "game", Bit(GAME_BIT, 1),
        "one draw where its city is, a second on a success (espionage_outcomes.cpp:541, 203)"),
    d("espionage_expose_spy", "game", Bit(GAME_BIT, 1),
        "one draw where its city and its own capital are, a second on a success (espionage_outcomes.cpp:591, 203)"),
    // Combat and units.
    // A network game's battles, which its callers queue (unit_move.cpp:565, the attack of a person's unit), run
    // apart from the move that queues them.
    d("mp_fight", "game", Several(MANY),
        "only in a network game, where its one caller calls it for a person's attack (unit_move.cpp:565, after \
         unit_id_list_append of the attacker): none where the session's object waits (0x00469b81, +0x3a with its \
         argument 0, which the caller passes) or holds no buffer of tiles (+0x2164, 0x00469ba5) or holds no \
         attack, else each queued attack's battle (fighter_fight: a draw a round until a side falls, and the kill \
         credit's): the session's queue, which no world holds"),
    // A tile's attack outside a city or colony (unit_finds.cpp:658): an aircraft's flight over it
    // (unit_finds.cpp:674), and a bombard's pillage (unit_finds.cpp:708, fighter_bombard_roll).
    d("unit_attack_tile", "game", Custom(attack_tile),
        "an aircraft (its type's class 2) flies over the tile first (unit_try_flying_over_tile, unit_air.cpp:546): \
         a city's SAMs' chance and roll, a draw for each of up to four enemy guns until one hits, one for each \
         enemy interceptor in range until one goes up, then its air combat's rounds and kill credit, as many as \
         the tile's and the map's units and the draws themselves give; a bombard (its third argument) with a \
         bombard strength rolls once a shot up to its rate of fire until one hits (bombard.cpp:168, wins_one), \
         none where the tile has nothing to pillage. None on a city's or colony's tile (unit_finds.cpp:658), which \
         the bit stands for with the rest. Its tested callers that draw after it (unit_ai_wait_for_escorts' \
         pillage, ai_units.cpp:2617) pass no bombard"),
    d("unit_despawn", "game", Several(MANY),
        "only through what it calls: its owner's elimination check unless told to keep the landmass or be quiet \
         (unit_life.cpp:735, player_check_elimination: the cities razed, a draw a citizen, a city given, the game's \
         end), and the same for each passenger that goes down with it (unit_life.cpp:693) or the move of one set \
         down (unit_life.cpp:695), and its flags' new units' moves onto their tiles (unit_life.cpp:651, 658, 666), \
         as unit_move's entry says. The other units, cities and players decide it"),
    d("unit_despawn", "rand", Several(MANY),
        "a flag going home or staying makes a unit (unit_life.cpp:651, 658, 666; player_spawn_unit), whose \
         animation draws once (animation_construct, 0x00402270), and an elimination's notices their titles \
         (player_check_elimination), for it and each passenger that goes down with it"),
    d("unit_move", "game", Several(MANY),
        "a goody hut on its new tile, taken by its passengers' moves first (unit_move.cpp:625) or by it \
         (unit_move.cpp:719; none for the barbarians): player_hut_kind's draw, then its outcome's (unit_finds.cpp: \
         a map's reveal draws once a tile around, a city's people, a tech's chance, a unit's type), which the map \
         and the player decide"),
    d("unit_move", "rand", Several(MANY),
        "a flag brought to its capital or a victory location makes its unit there (unit_move.cpp:740, 769, \
         flag_home: player_spawn_at_capital's new unit's animation), and a goody hut's outcome its units' \
         animations and its popups' titles"),
    d("unit_rebase", "game", Several(MANY),
        "only through its move onto (x, y) (unit_air.cpp:446, unit_move): unit_move's draws, as its entry says"),
    d("unit_rebase", "rand", Several(MANY),
        "only through its move onto (x, y) (unit_air.cpp:446, unit_move): unit_move's draws, as its entry says"),
    d("player_spawn_unit", "game", Several(MANY),
        "the unit's move onto its tile (unit_spawn.cpp:342, unit_move) takes a goody hut there: unit_move's \
         draws, as its entry says"),
    d("player_spawn_unit", "rand", IfAnswer(1),
        "the unit it makes constructs its animation, which draws once (unit_base_construct, animation_construct, \
         0x00402270). Its tested callers that draw after it make units in cities (city_do_upkeep, city_set_up), \
         where a goody hut's outcome would draw more: none is left on a tile a unit founded a city on, and the \
         stub leaves out one that a scenario's file puts on a city's tile"),
    // A flag's unit made at its player's capital (unit_finds.cpp:514) in a flag game (the game's flags 0x24000)
    // by a player in the game with a city.
    d("player_spawn_at_capital", "game", Custom(at_capital),
        "only where it makes the unit (unit_finds.cpp:516-522: a player in the game, the game's flags 0x24000, a \
         city): the unit's move onto the capital's tile (player_spawn_unit, unit_move), which takes a goody hut \
         there as unit_move's entry says, and a scenario's file may put one on a city's tile"),
    d("unit_animate_air_combat", "game", Never, POLL),
    d("unit_set_escortee", "rand", Never, SHAKE),
    d("unit_set_state", "rand", Never, SHAKE),
    d("animator_play_unit", "rand", Never, SHAKE),
    d("animator_play_unit", "game", Never, POLL),
    d("animator_wait", "game", Never, POLL),
    d("fighter_animate_start", "game", Never, POLL),
    d("unit_animate_move", "game", Never, POLL),
    d("unit_play_attack_animation", "game", Never, POLL),
    d("unit_animate_nuke_blast", "game", Never, POLL),
    d("unit_animate_strike", "game", Never, POLL),
    d("unit_bombard_animation", "game", Never, POLL),
    d("unit_animate_interception", "game", Never, POLL),
    d("unit_animate_air_drop", "game", Never, POLL),
    d("unit_animate_paradrop", "game", Never, POLL),
    // Cities.
    d("city_remove_population", "game", PerArgument(4),
        "one draw for each citizen to take, its count argument (city_raze.cpp:338-341), before anything else"),
    d("city_destroy_building", "game", Always(1),
        "one draw of the building to start from in every call (city_raze.cpp:521); its removal draws none"),
    d("city_raze", "game", Custom(raze),
        "its population taken whole, one draw a citizen (city_raze.cpp:205, remove_population of the city's size, \
         +0x138), then its owner's elimination or a new capital's: one more"),
    d("city_raze", "rand", Bit(RAND_BIT, 1),
        "its owner's elimination ends the game or shows its notice (player_check_elimination, game_end): a title's \
         one draw"),
    d("city_add_or_remove_improvement", "game", Custom(adding),
        "only adding (its third argument): a wonder's two free techs unlock them (city_production.cpp:796, \
         player_unlock_technology's capital's draw, player_techs.cpp)"),
    d("city_add_or_remove_improvement", "rand", Custom(adding),
        "only adding: a wonder's movie on the screen's player's city (city_production.cpp:762, wonder_movie_play's \
         title)"),
    d("city_bombard_building", "game", Never,
        "only through city_add_or_remove_improvement, which it calls to remove (city_queries.cpp:551, add 0): the \
         removal draws none (city_production.cpp:820 on)"),
    d("city_bombard_building", "rand", Never,
        "only through city_add_or_remove_improvement, which it calls to remove (city_queries.cpp:551, add 0): the \
         removal draws none"),
    d("city_naval_bombard_building", "game", Never,
        "only through city_add_or_remove_improvement, which it calls to remove (city_queries.cpp:519, add 0): the \
         removal draws none"),
    d("city_animation_setup", "rand", IfByteArgument(8, 1),
        "one draw where its random_start argument is set (city_upkeep.cpp:194)"),
    d("citizen_update_resistance", "game", Bit(GAME_BIT, 1),
        "one draw for a resisting citizen whose old owner is at war with its city's (citizens.cpp:101)"),
    d("city_show_production_done", "rand", Bit(RAND_BIT, 1), "its popup's leader title (government_leader_title's draw)"),
    d("main_screen_disorder_report", "rand", Bit(RAND_BIT, 1), "its report's leader title (government_leader_title's draw)"),
    d("volcano_lava", "game", Bit(GAME_BIT, 1),
        "a city of one in its way razed (city_raze: remove_population's one draw)"),
    // Players.
    d("player_unlock_technology", "game", Bit(GAME_BIT, 1),
        "a tech's effect on the capital draws once (player_techs.cpp, 'draw(100) < chance && capital')"),
    d("player_unlock_technology", "rand", Bit(RAND_BIT, 1),
        "its popups' leader title or researcher's name (government_leader_title, scenario_researcher_name): one"),
    d("player_advance_research", "game", Bit(GAME_BIT, 1), "the tech it reaches unlocked (player_unlock_technology's one)"),
    d("player_choose_research", "rand", Bit(RAND_BIT, 1),
        "its popup's leader title or researcher's name (government_leader_title, scenario_researcher_name): one"),
    d("player_choose_government", "game", Bit(GAME_BIT, 1),
        "its government set (player_set_government), whose resettlement takes a citizen: remove_population's one"),
    d("player_set_government", "game", Bit(GAME_BIT, 1),
        "a city's resettlement takes a citizen (city_force_resettlement, remove_population's one draw)"),
    d("player_update_cities_and_units", "game", Bit(GAME_BIT, 1),
        "a city's turn (city_do_upkeep): a citizen's assimilation draws once (citizens.cpp:119)"),
    d("player_sell_improvement", "game", Custom(one_and_bit),
        "one draw of the city to start from in every call (player_economy.cpp:347), then one for each city of its \
         own asked to destroy a building (city_destroy_building's): one more for one"),
    d("player_place_barbarian_camp", "game", Custom(camp),
        "the barbarians' alone (its id 0) on a map of 16 tiles or more (world_turn.cpp:766-767): a draw for each \
         try, a sixteenth of the tiles where none is found, else two where the first is (its tile and tribe)"),
    d("player_place_barbarian_camp", "rand", Custom(camp_units),
        "its two barbarians made where it finds a site (world_turn.cpp:808): their animations' draws (animation_construct)"),
    d("player_capture_city", "game", Bit(GAME_BIT, 1),
        "a captured city's citizen lost (city_remove_population's one draw)"),
    d("player_capture_city", "rand", Bit(RAND_BIT, 1), "its popups' leader title (government_leader_title's draw)"),
    d("player_check_elimination", "rand", Bit(RAND_BIT, 1),
        "an elimination's notice or the game's end (main_screen_civ_destroyed, game_end): a title's one draw"),
    d("player_create_city", "game", IfAnswer(1),
        "the city it founds has one citizen, whose init draws once (city_founding.cpp:547, citizen_init)"),
    d("player_create_city", "rand", IfAnswer(6),
        "the city it founds draws its six variants, distinct, from rand (city_founding.cpp:598-599): six where none \
         repeats"),
    d("player_start", "rand", Bit(RAND_BIT, 1), "its era's splash or its popups' title (era_splash_show, government_leader_title)"),
    d("era_splash_show", "rand", Custom(one_and_bit),
        "one draw of its text in every call (era_splash.cpp:231), and the title's and researcher's name's (one more for one)"),
    d("player_setup_screen_run", "rand", Bit(RAND_BIT, 1),
        "the person's random civilization among the human leaders' (player_setup.cpp:230)"),
    d("advisor_click", "rand", Bit(RAND_BIT, 1), "its advisor's words (advisor_advice, advisor_quip's draw)"),
    // The map.
    d("map_place_scenario_city", "game", Bit(GAME_BIT, 1),
        "its city founded (player_create_city: its citizen's init, one draw)"),
    d("map_place_scenario_city", "rand", Bit(RAND_BIT, 1),
        "its improvements or the city's set-up (wonder_movie_play's title; city_set_up's variants)"),
    d("map_resource_runs_out", "game", Custom(resource_runs_out),
        "a strategic resource's return: a draw for each of the map's tiles (its shuffle, world_turn.cpp:695) and one \
         for each player drawn until one is in the game (world_turn.cpp:703), none for another resource or none"),
    d("territory_recompute_borders", "game", Bit(GAME_BIT, 1),
        "a tile given to another takes a goody hut or ends a unit (territory_give_tile): one draw of such a path"),
    d("territory_recompute_borders", "rand", Bit(RAND_BIT, 1),
        "a tile given to another ends a unit whose owner it eliminates (unit_despawn): a title's one draw"),
];

/// The draws of one generator.
fn draws(generator: &str, n: usize) -> Vec<String> {
    match generator {
        "game" => game_draws(n),
        "rand" => (0..n).flat_map(|_| relabel(rand_draw())).collect(),
        _ => panic!("no generator {generator}"),
    }
}

// rand_draw's labels (its allocation's 3 to 5, its own 71 and 72) as 53 to 57, which no
// stub's own body has, so that the draws can go among a body's labels.
fn relabel(code: Vec<String>) -> Vec<String> {
    const MAP: [(&str, &str); 5] = [("3", "53"), ("4", "54"), ("5", "55"), ("71", "56"), ("72", "57")];
    code.into_iter()
        .map(|line| {
            for (from, to) in MAP {
                if line == format!("{from}:") {
                    return format!("{to}:");
                }
                for dir in ["f", "b"] {
                    if let Some(head) = line.strip_suffix(&format!(" {from}{dir}")) {
                        return format!("{head} {to}{dir}");
                    }
                }
            }
            line
        })
        .collect()
}

fn bit_of(generator: &str) -> u32 {
    if generator == "game" { GAME_BIT } else { RAND_BIT }
}

// Where the generator's bit is set, one draw and as many more as its count bits say, up to
// `most`. The labels are 40 and 41 for the game's, 42 and 43 for rand's.
fn some(generator: &str, most: u32) -> Vec<String> {
    let (bit, shift, label) = if generator == "game" { (GAME_BIT, GAME_COUNT, 40) } else { (RAND_BIT, RAND_COUNT, 42) };
    let mut out = l_owned(&[&format!("test eax, {:#x}", 1u32 << bit), &format!("jz {}f", label + 1), "push ecx",
        "mov ecx, eax", &format!("shr ecx, {shift}"), &format!("and ecx, {most:#x}"), "inc ecx", &format!("{label}:")]);
    out.extend(draws(generator, 1));
    out.extend(l_owned(&["dec ecx", &format!("jnz {label}b"), "pop ecx", &format!("{}:", label + 1)]));
    out
}

// A tile's attack (unit_attack_tile, ecx the unit, its third argument the bombard): for an
// aircraft (its type's class at 0x9c, 2), its flight's draws as `Several` gives them; else for a
// bombard of a type with a bombard strength (0x48), as many shots as the count bits say, up to
// its rate of fire (0x6c), where the bit is set; none for another unit.
fn attack_tile(_: &str) -> Vec<String> {
    let mut out = l_owned(&["push edx", "mov edx, dword ptr [ecx+0x40]", "imul edx, edx, 0x138",
        "add edx, dword ptr [{scenario_unit_types}]", "cmp dword ptr [edx+0x9c], 2", "pop edx", "jne 44f"]);
    out.extend(some("game", MANY));
    out.extend(l_owned(&["jmp 45f", "44:", "cmp dword ptr [esp+12], 0", "je 45f",
        &format!("test eax, {:#x}", 1u32 << GAME_BIT), "jz 45f", "push ecx", "push edx", "mov edx, dword ptr [ecx+0x40]",
        "imul edx, edx, 0x138", "add edx, dword ptr [{scenario_unit_types}]", "cmp dword ptr [edx+0x48], 0", "je 39f",
        "mov ecx, eax", &format!("shr ecx, {GAME_COUNT}"), "and ecx, 0xff", "inc ecx", "cmp ecx, dword ptr [edx+0x6c]",
        "jle 38f", "mov ecx, dword ptr [edx+0x6c]", "38:", "test ecx, ecx", "jle 39f", "37:"]));
    out.extend(game_draws(1));
    out.extend(l_owned(&["dec ecx", "jnz 37b", "39:", "pop edx", "pop ecx", "45:"]));
    out
}

// A flag's unit at a capital (player_spawn_at_capital, ecx the player): only for a player in
// the game's players (its id, 0x1c, in the game's bits at 0x68) in a flag game (the game's
// flags at 0x24, 0x24000) with a city (its count at 0x194): the spawn's move's draws as
// `Several` gives them.
fn at_capital(generator: &str) -> Vec<String> {
    let mut out = l_owned(&["push edx", "mov edx, dword ptr [ecx+0x1c]", "and edx, 31", "bt dword ptr [{game}+0x68], edx",
        "pop edx", "jnc 44f", "test dword ptr [{game}+0x24], 0x24000", "jz 44f", "cmp dword ptr [ecx+0x194], 0", "jle 44f"]);
    out.extend(some(generator, MANY));
    out.push("44:".to_owned());
    out
}

fn on_bit(generator: &str, n: usize) -> Vec<String> {
    let bit = bit_of(generator);
    let label = 60 + bit;
    let mut out = vec![format!("test eax, {:#x}", 1u32 << bit), format!("jz {label}f")];
    out.extend(draws(generator, n));
    out.push(format!("{label}:"));
    out
}

// The diplomacy screen's draws (diplomacy_form_do_diplomacy's), where the intruder q, the
// stub's argument, is the screen's player.
fn screen_meeting(generator: &str) -> Vec<String> {
    let label = 60 + bit_of(generator);
    let mut out = vec!["push eax".to_owned(), "mov eax, dword ptr [esp+8]".to_owned(),
        "cmp eax, dword ptr [{screen_player}]".to_owned(), "pop eax".to_owned(), format!("jne {label}f")];
    out.extend(on_bit(generator, 1));
    out
}

// The city's size draws, then one more by the bit.
fn raze(generator: &str) -> Vec<String> {
    let mut out = per_count("dword ptr [ecx+0x138]");
    out.extend(on_bit(generator, 1));
    out
}

// Only where its argument `add` is set.
fn adding(generator: &str) -> Vec<String> {
    let label = 60 + bit_of(generator);
    let mut out = vec!["cmp dword ptr [esp+8], 0".to_owned(), format!("je {label}f")];
    out.extend(on_bit(generator, 1));
    out
}

// One draw in every call, and one more by the bit.
fn one_and_bit(generator: &str) -> Vec<String> {
    let mut out = draws(generator, 1);
    out.extend(on_bit(generator, 1));
    out
}

// The tries' count where no site is found (a sixteenth of the tiles), else the two draws
// of the first try's site and tribe; nothing for another player or a map below 16 tiles.
fn camp(_: &str) -> Vec<String> {
    let mut out = l_owned(&["cmp dword ptr [ecx+0x1c], 0", "jne 69f", "push ecx", "movzx ecx, word ptr [{map}+0x40]",
        "test ecx, 0xfff0", "jz 68f", &format!("test eax, {:#x}", 1u32 << GAME_BIT), "jz 67f"]);
    out.extend(game_draws(2));
    out.extend(l_owned(&["jmp 68f", "67:", "shr ecx, 4", "66:"]));
    out.extend(game_draws(1));
    out.extend(l_owned(&["dec ecx", "jnz 66b", "68:", "pop ecx", "69:"]));
    out
}

// The two barbarians' animations where the first try finds the site, as camp's draws say.
fn camp_units(_: &str) -> Vec<String> {
    let mut out = l_owned(&["cmp dword ptr [ecx+0x1c], 0", "jne 65f", "push ecx", "movzx ecx, word ptr [{map}+0x40]",
        "test ecx, 0xfff0", "pop ecx", "jz 65f", &format!("test eax, {:#x}", 1u32 << GAME_BIT), "jz 65f"]);
    out.extend(draws("rand", 2));
    out.push("65:".to_owned());
    out
}

// A strategic resource's return: the map's tiles' count of draws and one more.
fn resource_runs_out(_: &str) -> Vec<String> {
    let mut out = l_owned(&[&format!("test eax, {:#x}", 1u32 << GAME_BIT), "jz 69f", "push ecx",
        "movzx ecx, word ptr [ecx+0x40]", "inc ecx", "68:"]);
    out.extend(game_draws(1));
    out.extend(l_owned(&["dec ecx", "jnz 68b", "pop ecx", "69:"]));
    out
}

fn l_owned(lines: &[&str]) -> Vec<String> {
    lines.iter().map(|s| s.to_string()).collect()
}

// As many draws of the game's generator as `count` (a dword operand, read after a push of
// ecx) where above 0.
fn per_count(count: &str) -> Vec<String> {
    let mut out = l_owned(&["push ecx", &format!("mov ecx, {count}"), "test ecx, ecx", "jle 61f", "60:"]);
    out.extend(game_draws(1));
    out.extend(l_owned(&["dec ecx", "jnz 60b", "61:", "pop ecx"]));
    out
}

/// The numeric labels that `lines` defines.
fn labels(lines: &[String]) -> Vec<String> {
    lines.iter().filter_map(|l| l.strip_suffix(':')).filter(|l| l.chars().all(|c| c.is_ascii_digit())).map(str::to_owned).collect()
}

/// `code` put in `body` at `at`, which must not take a jump of the body's own: none of its
/// labels may be one that the body defines after it or jumps back to after it.
fn insert(stub: &str, body: &mut Vec<String>, at: usize, code: Vec<String>) {
    let mine = labels(&code);
    for line in &body[at..] {
        let used = line.strip_suffix(':').map(str::to_owned).or_else(|| {
            line.split_whitespace().last().and_then(|w| w.strip_suffix('b')).filter(|n| n.chars().all(|c| c.is_ascii_digit())).map(str::to_owned)
        });
        if let Some(n) = used
            && mine.contains(&n)
        {
            panic!("the draws of {stub}'s stub would take its label {n}");
        }
    }
    body.splice(at..at, code);
}

fn after_result(stub: &str, body: &[String]) -> usize {
    let n = RESULT.len();
    (0..=body.len().saturating_sub(n)).find(|k| body[*k..*k + n] == RESULT[..]).map(|k| k + n)
        .unwrap_or_else(|| panic!("{stub}'s stub reads nothing of the queue for its draws' bit"))
}

/// Each entry's draws, in its stub's body.
pub fn apply(t: &mut Tables) {
    for e in DRAWS {
        let body = &mut t.game_mut(e.stub).body;
        let stub = e.stub;
        match e.how {
            Bit(_, n) => {
                let at = after_result(stub, body);
                insert(stub, body, at, on_bit(e.generator, n));
            }
            Several(most) => {
                let at = after_result(stub, body);
                insert(stub, body, at, some(e.generator, most));
            }
            Custom(f) => {
                let at = after_result(stub, body);
                insert(stub, body, at, f(e.generator));
            }
            Always(n) => insert(stub, body, 0, draws(e.generator, n)),
            PerArgument(off) => {
                assert_eq!(e.generator, "game", "{stub}: a count's draws are the game's");
                insert(stub, body, 0, per_count(&format!("dword ptr [esp+{}]", off + 4)));
            }
            IfArgument(off, n) | IfByteArgument(off, n) => {
                let size = if matches!(e.how, IfArgument(..)) { "dword" } else { "byte" };
                let label = 62 + bit_of(e.generator);
                let mut code = vec![format!("cmp {size} ptr [esp+{off}], 0"), format!("je {label}f")];
                code.extend(draws(e.generator, n));
                code.push(format!("{label}:"));
                insert(stub, body, 0, code);
            }
            IfAnswer(n) => {
                let label = 64 + bit_of(e.generator);
                let rets: Vec<usize> = (0..body.len()).filter(|k| is_ret(&body[*k])).collect();
                for at in rets.into_iter().rev() {
                    let mut code = vec!["test eax, eax".to_owned(), format!("jz {label}f")];
                    code.extend(draws(e.generator, n));
                    code.push(format!("{label}:"));
                    insert(stub, body, at, code);
                }
            }
            Own | Never => {}
        }
    }
}

/// The entry of `stub`'s draws of `generator`.
pub fn of(stub: &str, generator: &str) -> Option<&'static Draw> {
    DRAWS.iter().find(|e| e.stub == stub && e.generator == generator)
}

impl How {
    /// A word for what the stub does.
    pub fn label(&self) -> &'static str {
        match self {
            Bit(..) | Several(_) => "by-answer",
            Always(_) => "always",
            PerArgument(_) => "by-argument",
            IfArgument(..) | IfByteArgument(..) => "by-argument",
            IfAnswer(_) => "by-answer",
            Custom(_) => "by-state",
            Own => "own",
            Never => "never",
        }
    }
}
