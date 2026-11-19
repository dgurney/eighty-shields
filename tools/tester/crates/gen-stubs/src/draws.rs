//! The draws that the stubs make for their functions (#401). A stub of a function that
//! draws from the game's random numbers or the C runtime's rand would otherwise leave the
//! generator where it was, and a draw of the tested function after it would see a state
//! that no game reaches. `civ3-tester draws` lists the stubs whose function can draw where
//! a tested function draws from the same generator after a call of the stub; each of them
//! has an entry here, which the tool prints beside it, and which `apply` turns into the
//! stub's draws: exactly those the function makes where its arguments or the globals
//! decide them, else as a bit of its answer says (the queue's value, which stands for what
//! the callers' worlds do not hold), as many as the function makes on the path its entry
//! names, or for a function that can draw several times there, none, or one to as many as its
//! entry allows, as more bits of the answer say (`Several`). An entry without draws says why
//! the function makes none in its callers' states.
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
    /// None where its generator's bit of the queue's value is clear, else one to `most`
    /// draws, as that generator's count bits of it say (`some`): for a function that draws
    /// once or several times on a path its callers' worlds do not hold.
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
// The eight bits that count a `Several`'s draws: 8 to 15 for the game's generator, 16 to 23
// for rand's. The stubs with an entry by an answer test no more of it than bit 0 and al's
// being 0 (player_ai_offer_embargo's), and those that answer a C++ bool answer its bit 0.
const GAME_COUNT: u32 = 8;
const RAND_COUNT: u32 = 16;
// The most draws a `Several` can make: as many as its count's eight bits.
const MANY: u32 = 256;

/// The draws that a stub of a function's network game's poll would skip: mp_poll
/// (0x00495a70) runs only in a network game (is_multiplayer) and draws only while it
/// applies a message of another player's from the session's queue (0x00468b70, its loop on
/// 0x0047b470's message): the platform's, and no message is a state the game reaches.
const POLL: &str = "the game's numbers only through mp_poll (0x00495a70), which draws only in a network game while it \
                    applies a message of another player's from the session (0x00468b70's loop on 0x0047b470): the \
                    platform's, and none arriving is a state a game reaches";

/// The draws of an AI's move of a unit by its strategy (ai_units.cpp): its moves (unit_move's goody huts), battles
/// (fighter_fight's rounds and kill credit), bombards, pillages and strikes, the cities it founds or joins and its
/// disbanding (unit_despawn), as its world's units, cities and map decide.
const AI: &str = "a unit's AI's move by its strategy (ai_units.cpp): its moves (unit_move's goody huts), battles (a draw a \
                  round and the kill credit's), bombards, pillages and strikes, the cities it founds or joins, its \
                  disbanding (unit_despawn), as its world's units, cities and map decide";

/// The draws that the animator's shake would make: screen_shake (0x004f0660) runs only where
/// the animator's `shaking` byte (0x1919) is set (animator_update, 0x004ef370 and 0x004ef388),
/// which nothing sets: its only writes store 0 (0x004ee88a, the constructor's, and 0x004eeaf1,
/// animator_reset's), and the animator is a global (0x00a268b8) that no other code writes
/// through.
const SHAKE: &str = "rand only through screen_shake (0x004f0660), behind the animator's shaking byte (+0x1919: \
                     0x004ef370, 0x004ef388), whose only writes store 0 (0x004ee88a, 0x004eeaf1)";

pub const DRAWS: &[Draw] = &[
    // The diplomacy screen and the AI's meetings, which open it.
    d("diplomacy_form_do_diplomacy", "game", Several(8),
        "the screen open before closes, which rolls for war once where the AI was offended (diplomacy_form_close, \
         diplomacy_form.cpp:190, roll_to_declare_war's draw outside a network game, attitude.cpp:301); a meeting of an \
         AI's flag (diplomacy_form.cpp:983, player_hold_meeting); the message choices ask the AI's answer and mood \
         (diplomacy_form_reset_our_message_choices: player_consider_trade's haggle and tech values); then the \
         screen's run (its slot 0x110, diplomacy_form.cpp:1184), where what the person does draws: deals accepted \
         (techs unlocked, cities given), offers weighed, leaving with the AI offended. The person decides how many"),
    d("diplomacy_form_do_diplomacy", "rand", Several(8),
        "its words without a message draw once where not at war (diplomacy_form.cpp:1105), the leader's art sways \
         (leader_art_draw, at the start and in each frame of the screen's run), and the advisor speaks: as many as the \
         person's time on the screen"),
    d("player_expire_deals", "game", Several(8),
        "only through the diplomacy screen, which it opens for the screen's person outside a network game where a \
         deal's turn has passed and the AI weighs it again (ai_diplomacy.cpp:1057): the screen's draws, as \
         diplomacy_form_do_diplomacy's entry says"),
    d("player_ai_propose_trade", "game", Several(8),
        "each of its five proposals that gets as far haggles once (propose_luxury, _tech, _map_1, _map_0, \
         _communications: player_ai_adjust_value's draw, ai_diplomacy.cpp:1594, where not forced), the tech \
         proposal values each tech it could give (player_ai_tech_value's two draws, ai_diplomacy.cpp:465), and the \
         proposal made goes to the diplomacy screen (ai_diplomacy.cpp:587): the goods, techs and maps of the \
         players, which begin_turn's world does not hold (no flavours: flavors_affinity, ai_diplomacy.cpp:460)"),
    d("player_ai_propose_trade", "rand", Several(8),
        "one draw for each proposal found but not forced (one_in, ai_diplomacy.cpp:599-605, up to four), one for \
         communications (ai_diplomacy.cpp:609), and the diplomacy screen's for the screen's person"),
    d("player_ai_offer_embargo", "game", Custom(embargo),
        "where its haggle flag is set (its fourth argument's low byte, ai_offers.cpp:74) and outside a network game, \
         one haggle (player_ai_adjust_value's draw, ai_diplomacy.cpp:1594) for each third player that p is at war \
         with, q is not, q has met and an embargo may be signed against (third_player, ai_offers.cpp:81-95; \
         can_sign_embargo's trade with it, diplomacy.cpp:109): as many as the players' records allow"),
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
    // Combat and units.
    // A network game's battles, which its callers queue (unit_move.cpp:565, the attack of a person's unit), run
    // apart from the move that queues them.
    d("mp_fight", "game", Several(MANY),
        "only in a network game, where its one caller calls it for a person's attack (unit_move.cpp:565, after \
         unit_id_list_append of the attacker): none where the session's object waits (0x00469b81, +0x3a with its \
         argument 0, which the caller passes), holds no buffer of tiles (+0x2164, 0x00469ba5) or has its flag at \
         +0x2169 set (0x00469bb3) or holds no attack (its queue at +0x2198 empty, which only other players' \
         messages fill), else each queued attack's battle (fighter_fight: a draw a round until a side falls, and the kill \
         credit's): the session's queue, which no world holds"),
    d("player_check_elimination", "game", Several(MANY),
        "only where it ends a player still in the game, forced or of no city or in a regicide game \
         (player_end.cpp:136-139, which the stub answers at once where they keep it): each of its cities razed \
         (cities::raze, a draw a citizen and its own), its units despawned (units::despawn, as unit_despawn's entry \
         says), an AI's new start's city and units (create_city, player_spawn_unit) and the person's end of the \
         game (victory::end's screen): the other players, cities and units decide it"),
    d("player_spawn_unit", "game", Custom(spawned_hut),
        "only where it makes a unit (the stub's: of a type, the world's unit) of a player but the barbarians on a tile \
         in the map with a goody hut: the unit's move onto its tile (unit_spawn.cpp:342, unit_move) takes the hut there \
         (unit_move.cpp:633, 718-719, player_take_goody_hut: its kind's draw, then its outcome's, which the map and the \
         player decide)"),
    d("player_spawn_unit", "rand", IfAnswer(1),
        "the unit it makes constructs its animation, which draws once (unit_base_construct, animation_construct, \
         0x00402270). Its tested callers that draw after it make units in cities (city_do_upkeep, city_set_up), \
         where a goody hut's outcome would draw more: none is left on a tile a unit founded a city on, and the \
         stub leaves out one that a scenario's file puts on a city's tile"),
    // The AI's moves of a unit by its strategy, which unit_take_turn's dispatch calls (ai_units.cpp's ai_dispatch) and
    // which take it on again after each: each is its own test's, and their worlds hold what they read.
    d("unit_ai_barbarian", "game", Several(MANY), AI),
    d("unit_ai_offence", "game", Several(MANY), AI),
    d("unit_ai_defence", "game", Several(MANY), AI),
    d("unit_ai_move_artillery", "game", Several(MANY), AI),
    d("unit_ai_explore", "game", Several(MANY), AI),
    d("unit_ai_army", "game", Several(MANY), AI),
    d("unit_ai_cruise_missile", "game", Several(MANY), AI),
    d("unit_ai_air_bombard", "game", Several(MANY), AI),
    d("unit_ai_air_defence", "game", Several(MANY), AI),
    d("unit_ai_naval_power", "game", Several(MANY), AI),
    d("unit_ai_air_transport", "game", Several(MANY), AI),
    d("unit_ai_naval_transport", "game", Several(MANY), AI),
    d("unit_ai_carrier", "game", Several(MANY), AI),
    d("unit_ai_move_leader", "game", Several(MANY), AI),
    d("unit_ai_nuke", "game", Several(MANY), AI),
    d("unit_ai_icbm", "game", Several(MANY), AI),
    d("unit_ai_naval_missile", "game", Several(MANY), AI),
    d("unit_ai_king", "game", Several(MANY), AI),
    d("unit_sacrifice", "game", Several(MANY),
        "its sacrifice's despawn (unit_life.cpp's despawn: its owner's elimination check, its flags' units' moves) and \
         its city's people (city_add_population, a citizen's draw each): the unit's, its city's and its owner's"),
    d("unit_found_city", "game", Several(MANY),
        "the city it founds (player_create_city: its citizen's draw, its set-up's borders, buildings and units) and its \
         despawn (unit_life.cpp's despawn), as the site, the map and the players decide"),
    d("unit_join_city", "game", Several(MANY),
        "a citizen's draw for each of its population cost that the city takes (unit_life.cpp's join_city, \
         city_add_population while city_requires_improvement_to_grow answers -1), then its despawn's \
         (unit_life.cpp's despawn)"),
    d("unit_animate_cruise_missile", "game", Never, POLL),
    d("player_check_elimination", "rand", Several(MANY),
        "only where it ends a player still in the game, as its game entry says: its razed cities' and despawned \
         units' rand (their flags' new units' animations, animation_construct, 0x00402270), an AI's new start's \
         units', and the person's end of the game (victory::end's screen, game_end)"),
    d("player_create_city", "rand", Custom(founded),
        "where it answers a city: the city's animation (city_base_construct, animation_construct's draw at \
         0x00402270), then its set-up's (city_set_up: its units' animations, its buildings' popups)"),
    d("player_unlock_technology", "rand", Several(8),
        "a new era's leader title (government_leader_title's draw where the record has titles to choose from) and \
         the free tech's and the governments' popups: as the eras, governments and techs the world does not hold \
         decide"),
    d("player_roll_to_declare_war", "game", Custom(outside_network),
        "one draw outside a network game, of its rank's (attitude.cpp:301, players::roll_to_declare_war); none in \
         one, which adds half the rank instead"),
    d("unit_animate_sdi", "game", Never, POLL),
    d("unit_disembark", "rand", Never, SHAKE),
    d("unit_leave_group", "rand", Never, SHAKE),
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
         +0x138), then what the rest's stubs stand for, as many as the world's units, tiles and players decide: its \
         sea and air units lost (city_raze.cpp:215, unit_despawn), a new capital (234, player_choose_capital's \
         palace, city_add_or_remove_improvement), the borders' tiles given to others (272, territory_give_tile's \
         huts and units) and, but in a player's end, its owner's elimination (307, player_check_elimination)"),
    d("city_raze", "rand", Several(3),
        "the same paths' (city_raze.cpp:215-307): the units' and cities' animations made (animation_construct), an \
         elimination's notice and the game's end (main_screen_civ_destroyed, game_end), each as the world decides"),
    d("city_add_or_remove_improvement", "game", Custom(free_advances),
        "only adding (its third argument) a building whose wonder flags give two free advances (BLDG's 0xf8, bit 10) \
         outside a network game (city_production.cpp:801-820): up to two techs unlocked \
         (player_unlock_technology), as many as the owner can research, each with its own draws"),
    d("city_add_or_remove_improvement", "rand", Custom(wonder_shown),
        "only adding outside a network game: those techs' unlocks' popups (city_production.cpp:820), and a wonder's \
         or small wonder's movie (788, wonder_movie_play's title) where not quiet (its fourth argument) and the city \
         is the screen player's (779)"),
    d("city_bombard_building", "game", Never,
        "only through city_add_or_remove_improvement, which it calls to remove (city_queries.cpp:551, add 0): the \
         removal draws none (city_production.cpp:820 on)"),
    d("city_bombard_building", "rand", Never,
        "only through city_add_or_remove_improvement, which it calls to remove (city_queries.cpp:551, add 0): the \
         removal draws none"),
    d("city_naval_bombard_building", "game", Never,
        "only through city_add_or_remove_improvement, which it calls to remove (city_queries.cpp:519, add 0): the \
         removal draws none"),
    d("city_form_show", "rand", Never, SHAKE),
    d("city_show_production_done", "rand", Bit(RAND_BIT, 1),
        "its popup's leader title in every call (city_wonders.cpp:188): one draw where the owner's government's record \
         has titles to choose from (government_leader_title's), which the callers' worlds do not hold"),
    d("main_screen_disorder_report", "rand", Bit(RAND_BIT, 1),
        "its report's leader title (main_screen_reports.cpp:57) for a city in disorder of the screen's player outside \
         a network game: one draw where the government's record has titles to choose from (government_leader_title's)"),
    d("city_do_upkeep", "game", Several(8),
        "a city's turn (city_upkeep.cpp:216): its citizens' assimilation and resistance, its growth or starvation, \
         its culture's flip, pollution, disease, meltdown, production and the units it makes, its disorder (the \
         draws of citizen_assimilate, city_grow, city_culture_flip, city_spawn_pollution, city_disease, city_meltdown, \
         city_do_production, city_disorder, city_produce_units): as many as the city's state gives"),
    // Players.
    d("player_unlock_technology", "game", Custom(unlock),
        "one draw for a scientific leader, exactly where its arguments and the game decide it: a tech below the count \
         that it lacks and no other player knows, researched, after the first turn, in a game of science leaders \
         (player_techs.cpp:278-290); then, as the bit says, what follows: the leader's unit spawned \
         (player_spawn_unit's), the eras entered (era_free_tech's draw, player_techs.cpp:508; the barbarians' \
         uprising's camps), a government chosen and its resettlement (player_techs.cpp:334-344: city_remove_population \
         a citizen), the free tech given (player_techs.cpp:371, its own unlock)"),
    d("player_capture_city", "game", Several(8),
        "the barbarians' raid takes a citizen (city_capture.cpp:322, city_remove_population's draw) and its raider \
         goes (unit_despawn's); another's capture can raze the city (city_raze: a draw a citizen), take a citizen and \
         its buildings on the way (player_do_capture_city), and end its owner (player_check_elimination, \
         city_capture.cpp:278: its razes and units): as many as the city and the players give"),
    d("player_capture_city", "rand", Several(8),
        "its popups' leader titles (government_leader_title's draw, city_capture.cpp's ruler_title) and, where it \
         ends the owner, the notice or the game's end (main_screen_civ_destroyed, game_end): one a popup"),
    d("player_create_city", "game", Custom(founded),
        "the city it founds (where the stub answers one: bit 0 of the answer clear, or a world that always makes \
         one) has one citizen, whose init draws once (city_founding.cpp:547, \
         citizen_init); and as the bit says, what its set-up draws: an AI's first city's units of its difficulty \
         (player_spawn_unit's), its palace or a wonder (city_add_or_remove_improvement's), its borders \
         (territory_recompute_borders's)"),
    d("player_start", "rand", Several(8),
        "the screen player's splash of each era it enters after the first turn (player_start.cpp:140, \
         player_techs.cpp:446: era_splash_show's draw of its text, and its title's and name's), and each unit it \
         starts with constructs its animation (player_start.cpp:137, player_spawn_unit's): as many as its eras and \
         units"),
    d("era_splash_show", "rand", Custom(splash),
        "one draw of its text in every call (era_splash.cpp:231), and one each for the screen player's title and its \
         era's researcher's name (224, 228) where their records have more than one to choose from \
         (government_leader_title's, scenario_researcher_name's), which the callers' worlds do not hold"),
    d("player_setup_screen_run", "rand", Bit(RAND_BIT, 1),
        "the person's choice of the random civilization among more than one human leader draws once \
         (player_setup_place_players, player_setup.cpp:218-230): where the state gives the choices, the stub's own \
         body draws exactly so (late.rs); without them, the person's choice is the bit"),
    d("advisor_click", "rand", Several(3),
        "on its words' box of an advisor but the sixth (advisor_base.cpp:46), the advisor's next words (say_next, \
         advisor_advice): its advice's texts, quips and titles, a draw each, as the game's state decides"),
    // The map.
    d("territory_recompute_borders", "game", Several(3),
        "each tile given to another player (territory_give_tile): a goody hut taken (player_take_goody_hut) and each \
         unit there ended or moved (unit_despawn, unit_rebase), as many as the map's tiles and units decide"),
    d("territory_recompute_borders", "rand", Several(3),
        "the same tiles' units ended whose owner it eliminates (unit_despawn, game_end's and the notice's titles) or \
         moved to a capital (animation_construct), as many as the map decides"),
];

/// The draws of one generator.
fn draws(generator: &str, n: usize) -> Vec<String> {
    match generator {
        "game" => game_draws(n),
        "rand" => (0..n).flat_map(|_| relabel(rand_draw())).collect(),
        _ => panic!("no generator {generator}"),
    }
}

/// `n` draws of rand, labelled apart from a stub body's own (relabel).
pub fn rand_draws(n: usize) -> Vec<String> {
    draws("rand", n)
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

// Where the generator's bit is set, one draw more than its count bits' value modulo `most`.
// The labels are 40 and 41 for the game's, 42 and 43 for rand's.
fn some(generator: &str, most: u32) -> Vec<String> {
    assert!((1..=MANY).contains(&most), "a Several of {most} draws");
    let (bit, shift, label) = if generator == "game" { (GAME_BIT, GAME_COUNT, 40) } else { (RAND_BIT, RAND_COUNT, 42) };
    let mut out = l_owned(&[&format!("test eax, {:#x}", 1u32 << bit), &format!("jz {}f", label + 1), "push ecx",
        "mov ecx, eax", &format!("shr ecx, {shift}")]);
    if most.is_power_of_two() {
        out.push(format!("and ecx, {:#x}", most - 1));
    } else {
        out.extend(l_owned(&["and ecx, 0xff", "push eax", "push edx", "mov eax, ecx", "xor edx, edx", &format!("mov ecx, {most}"),
            "div ecx", "mov ecx, edx", "pop edx", "pop eax"]));
    }
    out.extend(l_owned(&["inc ecx", &format!("{label}:")]));
    out.extend(draws(generator, 1));
    out.extend(l_owned(&["dec ecx", &format!("jnz {label}b"), "pop ecx", &format!("{}:", label + 1)]));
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

// The city's size draws, then the rest's by the count bits.
fn raze(generator: &str) -> Vec<String> {
    let mut out = per_count("dword ptr [ecx+0x138]");
    out.extend(some(generator, 3));
    out
}

// On to what follows where it adds (its argument `add`, [esp+8]) outside a network game
// (multiplayer_state 4 or 5, is_multiplayer's); to `skip` otherwise.
fn adding_alone(skip: u32) -> Vec<String> {
    l_owned(&["cmp dword ptr [esp+8], 0", &format!("je {skip}f"), "cmp dword ptr [{multiplayer_state}], 4",
        &format!("je {skip}f"), "cmp dword ptr [{multiplayer_state}], 5", &format!("je {skip}f")])
}

// Whether the building of its argument ([esp+4], read after a push) has `bits` in its BLDG
// record's dword at `at`: the flags set (jz on none).
fn building_has(at: u32, bits: u32) -> Vec<String> {
    l_owned(&["push edx", "mov edx, dword ptr [esp+8]", "imul edx, edx, 0x110", "add edx, dword ptr [{scenario_buildings}]",
        &format!("test dword ptr [edx+{at:#x}], {bits:#x}"), "pop edx"])
}

// The two free advances' unlocks: where it adds a building that gives them (BLDG's wonder
// flags, 0xf8, bit 10) outside a network game, by the count bits.
fn free_advances(generator: &str) -> Vec<String> {
    let mut out = adding_alone(59);
    out.extend(building_has(0xf8, 1 << 10));
    out.push("jz 59f".to_owned());
    out.extend(some(generator, 3));
    out.push("59:".to_owned());
    out
}

// Where it adds outside a network game, a building that gives two free advances or, not
// quiet ([esp+12]) in a city of the screen player's (its owner, ecx's 0x28), a wonder or a
// small wonder (BLDG's characteristics, 0xf0, bits 2 and 3): by the count bits.
fn wonder_shown(generator: &str) -> Vec<String> {
    let mut out = adding_alone(58);
    out.extend(building_has(0xf8, 1 << 10));
    out.push("jnz 57f".to_owned());
    out.extend(l_owned(&["cmp byte ptr [esp+12], 0", "jne 58f", "push edx", "movzx edx, byte ptr [ecx+0x28]",
        "cmp edx, dword ptr [{screen_player}]", "pop edx", "jne 58f"]));
    out.extend(building_has(0xf0, 0xc));
    out.push("jz 58f".to_owned());
    out.push("57:".to_owned());
    out.extend(some(generator, 3));
    out.push("58:".to_owned());
    out
}

// The text's draw, then the title's and the researcher's name's by two count bits.
fn splash(generator: &str) -> Vec<String> {
    let mut out = draws(generator, 1);
    out.extend(some(generator, 2));
    out
}

// One draw outside a network game (multiplayer_state 4 or 5, is_multiplayer's).
fn outside_network(generator: &str) -> Vec<String> {
    let mut out = l_owned(&["cmp dword ptr [{multiplayer_state}], 4", "je 73f", "cmp dword ptr [{multiplayer_state}], 5", "je 73f"]);
    out.extend(draws(generator, 1));
    out.push("73:".to_owned());
    out
}

// The embargo's haggles: only where its fourth argument's low byte is set.
fn embargo(generator: &str) -> Vec<String> {
    let mut out = l_owned(&["cmp byte ptr [esp+16], 0", "je 72f"]);
    out.extend(some(generator, 8));
    out.push("72:".to_owned());
    out
}

// A scientific leader's draw (player_techs.cpp:278-290) where the tech t (its first argument) is one
// below the count that the player ecx lacks and no other player knows, researched (its second
// argument's low byte), after the first turn in a game of science leaders (Game+0x54, +0x24's 0x40000;
// the mask of who knows each tech at Game+0x4f4, the players' ids at players_id); then the rest by
// the bit.
fn unlock(generator: &str) -> Vec<String> {
    let mut out = l_owned(&["push eax", "push edx", "push esi", "push ebx", "mov eax, dword ptr [esp+20]",
        "cmp eax, dword ptr [{scenario_tech_count}]", "jae 79f", "cmp byte ptr [esp+24], 0", "je 79f",
        "cmp dword ptr [{game}+0x54], 0", "jle 79f", "test dword ptr [{game}+0x24], 0x40000", "jz 79f",
        "mov edx, dword ptr [{game}+0x4f4]", "mov edx, dword ptr [edx+eax*4]", "mov ebx, dword ptr [ecx+0x1c]",
        "bt edx, ebx", "jc 79f", "mov esi, {players_id}", "push ecx", "mov ecx, 31", "78:",
        &format!("add esi, {:#x}", crate::marks::map_scenario::PLAYER_SIZE), "mov eax, dword ptr [esi]",
        "cmp eax, ebx", "je 77f", "bt edx, eax", "jc 76f", "77:", "dec ecx", "jnz 78b", "pop ecx"]);
    out.extend(game_draws(1));
    out.extend(l_owned(&["jmp 79f", "76:", "pop ecx", "79:", "pop ebx", "pop esi", "pop edx", "pop eax"]));
    out.extend(some(generator, 8));
    out
}

// The founded city's citizen and its set-up's by the bit, where the stub answers a city, as its
// body decides: the world's (HUT_CITY, where it is an object of the state) where bit 0 of the
// queue's value is clear or the world always makes one (CITY_MADE).
fn founded(generator: &str) -> Vec<String> {
    use crate::answers::{STATE_HI, STATE_LO};
    use crate::marks::unit_move::{CITY_MADE, CITY_MADE_MARK, HUT_CITY};
    // Labels of the generator's own, as both generators' entries take this.
    let (made, done) = if generator == "game" { (70, 72) } else { (74, 75) };
    let mut out = l_owned(&["test al, 1", &format!("jz {made}f"), &format!("cmp dword ptr [{CITY_MADE:#x}], {CITY_MADE_MARK:#x}"),
        &format!("jne {done}f"), &format!("{made}:"), &format!("cmp dword ptr [{HUT_CITY:#x}], {STATE_LO:#x}"), &format!("jb {done}f"),
        &format!("cmp dword ptr [{HUT_CITY:#x}], {STATE_HI:#x}"), &format!("jae {done}f")]);
    out.extend(draws(generator, 1));
    out.extend(some(generator, 8));
    out.push(format!("{done}:"));
    out
}

// A goody hut's draws (Several of MANY by the count bits) where the spawn's stub makes its unit: of a type ([esp+4] not
// -1) and the world's (marks::city_turn::SPAWNED_UNIT, an object of the state, as world_object takes it), of a player
// but the barbarians (the player's id, [ecx+0x1c]), at a place (x and y, [esp+8] and [esp+12]) in the map whose tile
// (map::tile_at: its tiles' by index, the dummy past their count) has a goody hut (its overlays, +0x28, bit 5).
fn spawned_hut(generator: &str) -> Vec<String> {
    use crate::answers::{STATE_HI, STATE_LO};
    use crate::marks::city_turn::SPAWNED_UNIT;
    let mut out = l_owned(&["cmp dword ptr [esp+4], -1", "je 79f", &format!("cmp dword ptr [{SPAWNED_UNIT:#x}], {STATE_LO:#x}"),
        "jb 79f", &format!("cmp dword ptr [{SPAWNED_UNIT:#x}], {STATE_HI:#x}"), "jae 79f", "cmp dword ptr [ecx+0x1c], 0", "je 79f",
        "push edx", "push eax", "mov eax, dword ptr [esp+16]", "test eax, eax", "jl 78f", "cmp eax, dword ptr [{map}+0x168]",
        "jge 78f", "mov edx, dword ptr [esp+20]", "test edx, edx", "jl 78f", "cmp edx, dword ptr [{map}+0x154]", "jge 78f",
        "push ecx", "mov ecx, dword ptr [{map}+0x168]", "sar ecx, 1", "imul ecx, edx", "and eax, 0xffff", "shr eax, 1",
        "add eax, ecx", "and eax, 0xffff", "movzx ecx, word ptr [{map}+0x40]", "cmp eax, ecx", "jge 77f",
        "mov ecx, dword ptr [{map}+0x148]", "test ecx, ecx", "jz 77f", "mov eax, dword ptr [ecx+eax*4]", "jmp 76f", "77:",
        "mov eax, {dummy_tile}", "76:", "pop ecx", "test dword ptr [eax+0x28], 0x20", "pop eax", "pop edx", "jz 79f"]);
    out.extend(some(generator, MANY));
    out.extend(l_owned(&["jmp 79f", "78:", "pop eax", "pop edx", "79:"]));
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
