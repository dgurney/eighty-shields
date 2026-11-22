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
// for rand's. The stubs with an entry by an answer test no more of it than bit 0, and those
// that answer a C++ bool answer its bit 0.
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

/// The rand draws of an AI's move of a unit: the animations its battles, bombards and strikes make (animation_construct,
/// 0x00402270), the titles of its confirmations of war (government_leader_title) and the set-up of the cities it
/// founds (city_set_up), as its world's units, cities and map decide.
const AI_RAND: &str = "a unit's AI's move by its strategy (ai_units.cpp): the animations of its battles, bombards and \
                       strikes (animation_construct's draw each, 0x00402270), the titles of its confirmations of war \
                       (unit_confirm_war's popup) and the set-up of the cities it founds (city_set_up), as its world's \
                       units, cities and map decide";
/// The rand draws of an animation that only runs the animator and polls the network: its run's and wait's screen
/// shake (SHAKE) and the network's poll (POLL).
const SHAKE_OR_POLL: &str = "rand only through the animator's screen_shake (0x004f0660), behind the animator's shaking \
                             byte, which only a nuke's blast sets, around its unit's death (0x005c97ee to 0x005c981c), and \
                             the network's poll (mp_poll, 0x00495a70), which draws only while it applies another player's \
                             message";

/// The draws that the animator's shake would make: screen_shake (0x004f0660) runs only where
/// the animator's `shaking` byte (0x1919) is set (animator_update, 0x004ef370 and 0x004ef388),
/// which only a nuke's blast sets, toggling it before its unit's death plays and back after
/// (0x005c97ee, 0x005c981c, strike_animations.cpp's animate_nuke_blast); its other writes
/// store 0 (0x004ee88a, the constructor's, and 0x004eeaf1, animator_reset's), and the animator
/// is a global (0x00a268b8) that no other code writes through. None of these stubs runs
/// within the blast's.
const SHAKE: &str = "rand only through screen_shake (0x004f0660), behind the animator's shaking byte (+0x1919: \
                     0x004ef370, 0x004ef388), which only a nuke's blast sets, around its unit's death (0x005c97ee to \
                     0x005c981c), and none of these runs within it; its other writes store 0 (0x004ee88a, 0x004eeaf1)";

pub const DRAWS: &[Draw] = &[
    // The diplomacy screen and the AI's meetings, which open it.
    // Its draws can't be exact: the screen's run waits for the person (late.rs's Loop), and it draws as often as they
    // act and as long as they stay, which no state holds.
    d("diplomacy_form_do_diplomacy", "game", Several(MANY),
        "the screen open before closes, which rolls for war once where the AI was offended (diplomacy_form_close, \
         diplomacy_form.cpp:190, roll_to_declare_war's draw outside a network game, attitude.cpp:301); a meeting of an \
         AI's flag (diplomacy_form.cpp:999, player_hold_meeting); the message choices ask the AI's answer and mood \
         (diplomacy_form_reset_our_message_choices: player_consider_trade's haggle and tech values); then the \
         screen's run (its slot 0x110, diplomacy_form.cpp:1185), where what the person does draws: deals accepted \
         (techs unlocked, cities given), offers weighed, leaving with the AI offended. The person decides how many"),
    d("diplomacy_form_do_diplomacy", "rand", Several(MANY),
        "its words without a message draw once where not at war (diplomacy_form.cpp:1102), the leader's art sways \
         (leader_art_draw, at the start and in each frame of the screen's run), and the advisor speaks: as many as the \
         person's time on the screen"),
    d("player_ai_adjust_value", "game", Own, "its stub draws once where it haggles outside a network game"),
    d("player_ai_tech_value", "game", Own, "its stub draws the noise's two draws (helpers.rs's tech_value)"),
    d("player_ai_tech_value", "rand", Never,
        "rand only where a network game draws its noise (player_ai.cpp:349), which is behind the test that it is not \
         one (player_ai.cpp:348): is_multiplayer reads multiplayer_state, which nothing between them writes"),
    d("leader_art_draw", "rand", Own, "its stub draws as its sway can (late.rs, leader_art_draw's body)"),
    d("government_leader_title", "rand", Own, "its stub draws once where the record has titles to choose from"),
    d("scenario_researcher_name", "rand", Own, "its stub draws once where the era has names to choose from"),
    d("mp_pump", "game", Several(MANY),
        "the game's generator by leaving the diplomacy screen where it is open (0x00a360a7, diplomacy_form_leave, \
         0x00505da0) and by closing the screens it finds open (window_close, 0x006051c0): mp_check_draws calls it \
         (0x0046f145) in a network game whose screens its world does not hold"),
    d("save_game", "rand", Several(MANY),
        "the C runtime's rand by what writing the game reaches (its sections' writers, the progress shown), which \
         mp_check_draws's world (0x0046f152) does not hold"),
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
    // The game poll's work on the messages and the step (civ3/net/poll.cpp), which runs only in a network game
    // on the other players' messages and the step's state that the session's object holds: each of them as many
    // draws as what it acts on makes, which no world holds.
    d("mp_play_animations", "game", Several(MANY),
        "the other players' battles' animations of the session's queue (mp_object+0x2268): the units' moves and their \
         ends (unit_animate_move, 0x005bae60), which no world holds"),
    d("mp_show_deferred_popup", "game", Several(MANY),
        "the cities' events of the other players' messages (DISORDER_REPORT, production, revolution and capture: \
         0x0046cf40's calls of the cities' and players' rules), which no world holds"),
    // And of the C runtime's rand, which the poll draws after them where an AI's meeting it hands on draws
    // (mp_hold_meetings' player_hold_meeting and the warnings, their words and the diplomacy screen).
    d("mp_play_animations", "rand", Several(MANY),
        "the other players' battles' animations of the session's queue: the units' animations' frames, which no \
         world holds"),
    d("mp_show_deferred_popup", "rand", Several(MANY),
        "the cities' events' popups of the other players' messages and their advisors' words, which no world holds"),
    d("mp_apply_resynch", "rand", Several(MANY),
        "the rules sent again with the game and loaded, which no world holds"),
    d("units_set_animations", "rand", Several(MANY),
        "each unit's animation set again (0x0058ff50), its frames' draws, as many as the units the game holds, \
         which the game poll's world does not hold"),
    d("mp_handle_message", "game", Several(MANY),
        "the held messages' handlers (0x0046f8b0's cases: the other players' moves, battles, cities and diplomacy), \
         which no world holds"),
    d("mp_apply_resynch", "game", Several(MANY),
        "the rules sent again with the game (TempRulesResynch.sav, 0x00478eb0's load), which no world holds"),
    d("player_check_elimination", "game", Several(MANY),
        "only where it ends a player still in the game, which the stub decides as the function does (player_end.cpp:133-150, \
         forced, or of no city, settler or king as the game's rules ask): each of its cities razed \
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
    // This machine's wait for the next unit after a received command: the next unit's selection waits for the
    // animator (main_screen_next_unit, animator_wait), whose poll applies the session's messages.
    d("mp_unit_wait", "game", Never, POLL),
    d("unit_animate_move", "game", Never, POLL),
    d("unit_play_attack_animation", "game", Never, POLL),
    d("unit_animate_nuke_blast", "game", Never, POLL),
    d("unit_animate_strike", "game", Never, POLL),
    d("unit_bombard_animation", "game", Never, POLL),
    d("unit_animate_interception", "game", Never, POLL),
    d("unit_animate_air_drop", "game", Never, POLL),
    d("unit_animate_paradrop", "game", Never, POLL),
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
    // The screen's loop polls the network until the person closes it (advisor_spaceship.cpp's spaceship_screen_update).
    d("spaceship_screen_update", "game", Never, POLL),
    // The AI's moves, whose rand draws a city's founding's set-up now meets in their callers' tests.
    d("unit_ai_barbarian", "rand", Several(MANY), AI_RAND),
    d("unit_ai_offence", "rand", Several(MANY), AI_RAND),
    d("unit_ai_defence", "rand", Several(MANY), AI_RAND),
    d("unit_ai_move_artillery", "rand", Several(MANY), AI_RAND),
    d("unit_ai_explore", "rand", Several(MANY), AI_RAND),
    d("unit_ai_army", "rand", Several(MANY), AI_RAND),
    d("unit_ai_cruise_missile", "rand", Several(MANY), AI_RAND),
    d("unit_ai_air_bombard", "rand", Several(MANY), AI_RAND),
    d("unit_ai_air_defence", "rand", Several(MANY), AI_RAND),
    d("unit_ai_naval_power", "rand", Several(MANY), AI_RAND),
    d("unit_ai_air_transport", "rand", Several(MANY), AI_RAND),
    d("unit_ai_naval_transport", "rand", Several(MANY), AI_RAND),
    d("unit_ai_carrier", "rand", Several(MANY), AI_RAND),
    d("unit_ai_move_leader", "rand", Several(MANY), AI_RAND),
    d("unit_ai_nuke", "rand", Several(MANY), AI_RAND),
    d("unit_ai_icbm", "rand", Several(MANY), AI_RAND),
    d("unit_ai_naval_missile", "rand", Several(MANY), AI_RAND),
    d("unit_ai_king", "rand", Several(MANY), AI_RAND),
    d("unit_found_city", "rand", Several(MANY),
        "the city it founds (player_create_city: its animation's constructor, animation_construct's draw at \
         0x00402270, and its set-up's, city_set_up) and its despawn (unit_life.cpp's despawn: its owner's end's notice \
         and the game's end), as the site, the map and the players decide"),
    d("unit_join_city", "rand", Several(MANY),
        "its despawn (unit_life.cpp's despawn: its owner's elimination's notice and the game's end, game_end), as \
         the players decide"),
    d("unit_sacrifice", "rand", Several(MANY),
        "its city's new cultural level's notice (city_recompute_cultural_level's title) and its despawn's (its owner's \
         end's notice and the game's end), as its city and its owner decide"),
    // A person's confirmation of war before a network game's battle or capture is sent (unit_confirm_war, 0x005b5790).
    d("mp_send_battle", "rand", Bit(RAND_BIT, 1),
        "only in a network game, where its callers send a person's attack: the confirmation's popup title \
         (unit_move.cpp:463-467, government_leader_title's one draw where the record has titles to choose from) \
         where the unit's owner is the screen player at peace with the holder of the tile (unit_holders_toward's \
         search, 0x005b8f40), which the callers' worlds do not hold"),
    d("mp_send_capture", "rand", Bit(RAND_BIT, 1),
        "only in a network game, as mp_send_battle's: the confirmation's popup title where the screen player's \
         unit is at peace with the tile's holder (unit_holders_toward, 0x005b8f40)"),
    d("mp_fight", "rand", Several(MANY),
        "only in a network game, where its one caller calls it for a person's attack, as its game entry says: each \
         queued attack's battle's animations and its confirmation's title, the session's queue, which no world \
         holds"),
    d("city_naval_bombard_building", "rand", Never,
        "only through city_add_or_remove_improvement, which it calls to remove (city_queries.cpp:519, add 0): the \
         removal draws none"),
    // The animations: those that only run the animator, and those that make one of their own.
    d("unit_take_order", "rand", Never, SHAKE_OR_POLL),
    d("fighter_animate_end", "rand", Never, SHAKE_OR_POLL),
    d("fighter_animate_start", "rand", Never, SHAKE_OR_POLL),
    d("mp_unit_wait", "rand", Never, SHAKE_OR_POLL),
    d("animator_run", "rand", Never, SHAKE_OR_POLL),
    d("animator_wait", "rand", Never, SHAKE_OR_POLL),
    d("unit_animate_battle_move", "rand", Never, SHAKE_OR_POLL),
    // The network's poll itself, which the step's animation calls while it waits for the animator in a network game.
    d("mp_poll", "rand", Never,
        "rand only while it applies a message of another player's from the session (0x00468b70's loop on 0x0047b470, \
         a war's leader's title through 0x0046cf40): the platform's, and none arriving is a state a game reaches"),
    d("unit_animate_move", "rand", Never, SHAKE_OR_POLL),
    d("unit_load", "rand", Never, SHAKE_OR_POLL),
    d("unit_disembark_passengers", "rand", Never, SHAKE_OR_POLL),
    d("unit_play_attack_animation", "rand", Never, SHAKE_OR_POLL),
    d("unit_animate_air_drop", "rand", Never, SHAKE_OR_POLL),
    d("unit_animate_paradrop", "rand", Never, SHAKE_OR_POLL),
    d("unit_animate_cruise_missile", "rand", Never, SHAKE_OR_POLL),
    d("unit_animate_air_combat", "rand", Never, SHAKE_OR_POLL),
    d("unit_animate_sdi", "rand", Always(1),
        "its effect's animation, constructed in every call (strike_animations.cpp:224, animation_construct's one draw \
         at 0x00402270); the rest only runs the animator"),
    d("unit_animate_strike", "rand", Always(1),
        "its animation, constructed in every call (0x005ca8db, animation_construct's one draw); the rest only runs \
         the animator and polls the network"),
    d("unit_animate_interception", "rand", Always(1),
        "its animation, constructed in every call (0x005cb31b, animation_construct's one draw); the rest only runs \
         the animator"),
    d("unit_animate_nuke_blast", "rand", Bit(RAND_BIT, 1),
        "the strike's animation (unit_animate_strike, 0x005c94da: animation_construct's one draw) where the unit's \
         art has no drop (animation_has_drop, 0x00403410, asked at 0x005c94c5); with one, the screen's shake while \
         the unit's death plays (screen_shake, 0x004f0660, behind the shaking byte it sets at 0x005c97ee), where the \
         preferences show strikes (game_preferences_for's 0x400, an answer) and the art is loaded: the art's, which \
         no world loads"),
    d("unit_bombard_animation", "rand", Bit(RAND_BIT, 4),
        "four draws where it shows the bombard (0x005cb0cc to 0x005cb0ff: its animation's constructor, \
         animation_construct's, and three of its own): where the player's preferences show the animation \
         (game_preferences_for's 0x400, an answer), its art is loaded and the screen player sees the tile, which the \
         callers' worlds do not hold"),
    d("tile_start_effect", "rand", Custom(effect_started),
        "its effect's animation, constructed in every call (tile_effects.cpp:53, animation_construct's one draw), and \
         one more for its first frame where it starts at random (its byte argument at [esp+16], tile_effects.cpp:72)"),
    d("unit_set_worker_animation", "rand", Own,
        "its stub draws as the function does (0x004068e0): once where the unit's animation kind for the job changes \
         and the unit is not moving (+0x24d), its first frame"),
    d("spaceship_screen_update", "rand", Never, POLL),
    d("wonder_movie_play", "rand", Bit(RAND_BIT, 1),
        "its splash's leader title of the city's owner in every call (city_wonders.cpp:389): one draw where the \
         government's record has titles to choose from (government_leader_title's), which the callers' worlds do not \
         hold"),
    d("city_show_production_done", "rand", Bit(RAND_BIT, 1),
        "its popup's leader title in every call (city_wonders.cpp:188): one draw where the owner's government's record \
         has titles to choose from (government_leader_title's), which the callers' worlds do not hold"),
    d("city_zoom_to", "rand", Several(8),
        "the city screen it opens (city_orders.cpp's zoom_to, city_form.cpp's city_form_show): the main screen's \
         centring on the city and the animator's run, whose map and effects draw (tile_start_effect, screen_shake \
         behind the animator's shaking byte), and the screen's run until the person closes it: as many as the \
         person's time on the screen"),
    d("player_choose_research", "rand", Custom(person_research),
        "only a person's choice outside the diplomacy screen and a network game (player_research.cpp:427): its \
         popup's leader title and the era's researcher's name, a draw each where their records have several to \
         choose from (government_leader_title's, scenario_researcher_name's), then the popup the person chooses on"),
    d("main_screen_disorder_report", "rand", Custom(disorder_drawn),
        "only for a city in disorder (its status, bit 0) of the screen's player outside a network game \
         (main_screen_reports.cpp:43-47): its report's leader title, one draw where the screen player's government's \
         record has title pairs (player_names.cpp's government leader_title, its 0x1b4), as the stub reads them; then, \
         where the person zooms to the city at once (not deferred, its byte argument), the city screen's (city_zoom_to's \
         entry), as many as the person's time on it, which no state holds: by the count bits"),
    d("era_splash_show", "rand", Custom(splash),
        "one draw of its text in every call (era_splash.cpp:231), and one each for the screen player's title and its \
         era's researcher's name (224, 228) where their records have more than one to choose from \
         (government_leader_title's, scenario_researcher_name's), which the callers' worlds do not hold"),
    d("player_setup_screen_run", "rand", Custom(random_civ_chosen),
        "the person's choice of the random civilization draws once where the scenario has more than one human leader \
         (player_setup_place_players, player_setup.cpp:218-230): where the state gives the choices, the stub's own body \
         draws exactly so (late.rs); without them, the person's choice, which no state holds, is the bit, and the \
         leaders the state's"),
    d("advisor_click", "rand", Several(3),
        "on its words' box of an advisor but the sixth (advisor_base.cpp:46), the advisor's next words (say_next, \
         advisor_advice): its advice's texts, quips and titles, a draw each, as the game's state decides"),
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

// The setup screen's random civilization where the state gives no choices (late.rs's player_setup_screen_run): the
// person's choice of it as the bit says, drawn where the scenario's leaders (0x6c bytes each, their human flag at +8)
// are more than one human one (player_setup.cpp:218-230), as the stub's body does where the state gives the choices.
fn random_civ_chosen(generator: &str) -> Vec<String> {
    let mut out = l_owned(&[&format!("test eax, {:#x}", 1u32 << RAND_BIT), "jz 69f", "push eax", "push ecx", "push edx",
        "mov ecx, dword ptr [{scenario_leader_count}]", "test ecx, ecx", "jle 68f", "cmp dword ptr [{scenario_human_leader}], -1",
        "jle 68f", "mov edx, dword ptr [{scenario_leaders}]", "xor eax, eax", "67:", "cmp dword ptr [edx+8], 0", "je 66f",
        "inc eax", "66:", "add edx, 0x6c", "dec ecx", "jnz 67b", "cmp eax, 1", "jle 68f"]);
    out.extend(draws(generator, 1));
    out.extend(l_owned(&["68:", "pop edx", "pop ecx", "pop eax", "69:"]));
    out
}

// A disorder report's (main_screen_reports.cpp's main_screen_disorder_report, ecx the main screen, [esp+4] the city,
// [esp+8] whether a zoom is deferred): for a city in disorder (+0x30 bit 0) of the screen's player (the main screen's
// +0x4dbc, the city's owner +0x28) outside a network game (multiplayer_state 4 or 5), the title's draw where the
// player's government's record (players_government, its 0x1b4) has title pairs, then the zoom's by the count bits where
// it is not deferred.
fn disorder_drawn(generator: &str) -> Vec<String> {
    let mut out = l_owned(&["push edx", "mov edx, dword ptr [esp+8]", "test dword ptr [edx+0x30], 1", "jz 77f",
        "push eax", "movzx eax, byte ptr [edx+0x28]", "cmp eax, dword ptr [ecx+0x4dbc]", "pop eax", "jne 77f",
        "cmp dword ptr [{multiplayer_state}], 4", "je 77f", "cmp dword ptr [{multiplayer_state}], 5", "je 77f",
        "push eax", "mov eax, dword ptr [ecx+0x4dbc]", "imul eax, eax, 0x20e4", "mov eax, dword ptr [{players_government}+eax]",
        "imul eax, eax, 0x1e8", "add eax, dword ptr [{scenario_governments}]", "test word ptr [eax+0x1b4], 0xffff", "pop eax",
        "jz 78f"]);
    out.extend(draws(generator, 1));
    out.extend(l_owned(&["78:", "cmp byte ptr [esp+12], 0", "jne 77f"]));
    out.extend(some(generator, 8));
    out.extend(l_owned(&["77:", "pop edx"]));
    out
}

// A tile effect's animation's draw, and its first frame's where it starts at random ([esp+16]).
fn effect_started(generator: &str) -> Vec<String> {
    let mut out = draws(generator, 1);
    out.extend(l_owned(&["cmp byte ptr [esp+16], 0", "je 76f"]));
    out.extend(draws(generator, 1));
    out.push("76:".to_owned());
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

// One or two draws by the count bits where the player is a person (the game's human players, Game+0x64, by its id at
// [ecx+0x1c]) outside the diplomacy screen (diplomacy_form_is_open) and a network game (multiplayer_state 4 or 5).
fn person_research(generator: &str) -> Vec<String> {
    let mut out = l_owned(&["cmp byte ptr [{diplomacy_form_is_open}], 0", "jne 79f", "cmp dword ptr [{multiplayer_state}], 4",
        "je 79f", "cmp dword ptr [{multiplayer_state}], 5", "je 79f", "push eax", "push ecx", "push edx",
        "mov ecx, dword ptr [ecx+0x1c]", "and ecx, 31", "mov edx, 1", "shl edx, cl", "test dword ptr [{game}+0x64], edx",
        "pop edx", "pop ecx", "pop eax", "jz 79f"]);
    out.extend(some(generator, 2));
    out.push("79:".to_owned());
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
