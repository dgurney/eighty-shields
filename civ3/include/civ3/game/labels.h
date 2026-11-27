// The text labels (Text\labels.txt's #LABELS) as the game keeps them: a
// table of pointers to their lines, by their order in the file, which
// globals::text_labels points to. Hand-written code reads a label by its
// byte offset in the table.
#pragma once

#include "civ3/engine/text.h"
#include "civ3/guest/override.h"
#include "civ3/guest/view.h"

#include <cstdint>

namespace civ3 {
CIV3_GLOBAL(text_labels, text_labels, gaddr<gaddr<const char>>);
} // namespace civ3

namespace civ3::labels {

inline constexpr uint32_t original_pointer_size = 4;

inline gaddr<char> get(uint32_t offset) {
	return engine::text_buffer_check_ptr(the_text_buffer(), text_labels()[offset / original_pointer_size].get());
}

// The network game's staging screen (civ3/net/): the rules' arrival, the
// countdown's lines, a machine's joining and leaving, the game's speeds, the
// scenario's line and the speed of none.
inline constexpr uint32_t receiving_default_rules = 0x64;  // "Receiving default rules from host..."
inline constexpr uint32_t receiving_custom_rules = 0x68;   // "Receiving {modified} rules from host..."
inline constexpr uint32_t countdown_cancelled = 0xac;      // "The countdown has been canceled."
inline constexpr uint32_t begins_in_5 = 0xb0;              // "The game will begin in 5 seconds."
inline constexpr uint32_t begins_in_10 = 0xb4;             // "The game will begin in 10 seconds."
inline constexpr uint32_t cancel_countdown = 0xb8;         // "Change your ready state to cancel countdown."
inline constexpr uint32_t has_joined = 0xbc;               // "has joined the game."
inline constexpr uint32_t has_left = 0xc0;                 // "has left the game."
inline constexpr uint32_t speed_slow = 0xc4;               // "Slow", then "Normal" and "Fast"
inline constexpr uint32_t speed_end = 0xd0;
inline constexpr uint32_t scenario = 0x19c;                // "Scenario"
inline constexpr uint32_t none = 0x1e0;                    // "None"

inline constexpr uint32_t trade_completed = 0x6c;   // "The trade was completed successfully."
inline constexpr uint32_t sell = 0x2e0;             // "Sell"
inline constexpr uint32_t autosave = 0x300;         // "Autosave"
inline constexpr uint32_t space_available = 0x314;  // "Space available:"
inline constexpr uint32_t troops = 0x31c;           // "Troops"
inline constexpr uint32_t new_city = 0x34c;         // "New"
inline constexpr uint32_t turn = 0x36c;             // "turn"
inline constexpr uint32_t turns = 0x370;            // "turns"
inline constexpr uint32_t ok = 0x374;               // "OK"
inline constexpr uint32_t cancel = 0x378;           // "Cancel"
// The civilizations' eight traits' names, by trait (biq::Civilization's
// has_trait): "Militaristic" first.
inline constexpr uint32_t traits = 0x4d4;
inline constexpr uint32_t and_word = 0x510;         // "and"
inline constexpr uint32_t civilopedia = 0x514;      // "Civilopedia"
inline constexpr uint32_t at_war = 0x568;           // "at War"
inline constexpr uint32_t at_peace = 0x56c;         // "at Peace"
inline constexpr uint32_t gold = 0x578;             // "gold"
inline constexpr uint32_t unhappiness_causes = 0x57c; // "Unhappiness Causes"
// The United Nations' ballot ("Abstain") and its results' "abstains" and
// "votes for".
inline constexpr uint32_t abstain = 0x580;
inline constexpr uint32_t abstains = 0x584;
inline constexpr uint32_t votes_for = 0x588;
inline constexpr uint32_t no_city = 0x7ec;     // "no city"
inline constexpr uint32_t enter_seed = 0x808;  // "Enter Seed: "
// The end of the game's popup: a victory of each kind, from "a Domination
// Victory"; a humiliating defeat ("a humiliating loss", then each kind's)
// and an embarrassing one ("an embarrassing defeat", then each kind's).
inline constexpr uint32_t victories = 0x8ec;
inline constexpr uint32_t humiliating_losses = 0x908;
inline constexpr uint32_t embarrassing_defeats = 0x92c;
inline constexpr uint32_t colony = 0xacc;  // "Colony"
// The progress of a scenario's and a new game's set-up.
inline constexpr uint32_t configuring_scenario = 0xadc;
inline constexpr uint32_t initializing_game = 0xae0;
inline constexpr uint32_t initializing_players = 0xae4;
inline constexpr uint32_t configuring_barbarians = 0xae8;
inline constexpr uint32_t configuring_human = 0xaec;
inline constexpr uint32_t configuring_ai = 0xaf0;
inline constexpr uint32_t customizing_players = 0xaf4;
inline constexpr uint32_t assigning_colors = 0xaf8;
// The names and orders of the worker jobs that the TFRM fix-up adds, in
// pairs from the airfield's name ("Airfield").
inline constexpr uint32_t worker_jobs = 0xc34;
// "Bombardment failed.  Cannot bombard until current combat is resolved."
inline constexpr uint32_t bombard_in_combat = 0xd84;

// The tile's menu (main_screen_open_right_click_menu) and its info box
// (open_tile_info).
inline constexpr uint32_t conduct_espionage = 0x28c;              // "Conduct Espionage"
inline constexpr uint32_t continue_label = 0x27c;                 // "Continue"
inline constexpr uint32_t wake_all = 0x280;                       // "Wake All"
inline constexpr uint32_t wake_transported = 0x284;               // "Wake Transported"
inline constexpr uint32_t fortify_all = 0x288;                    // "Fortify All"
inline constexpr uint32_t disorder_report = 0x290;                // "Disorder Report"
inline constexpr uint32_t change_production = 0x294;              // "Change Production"
inline constexpr uint32_t hurry_production = 0x298;               // "Hurry Production"
inline constexpr uint32_t convert_to_specialist = 0x29c;          // "Convert to Specialist"
inline constexpr uint32_t draft_citizen = 0x2a0;                  // "Draft Citizen"
inline constexpr uint32_t select_specialist = 0x2a4;              // "Select Specialist"
inline constexpr uint32_t contact_governor = 0x2a8;               // "Contact Governor"
inline constexpr uint32_t set_rally_point = 0x2ac;                // "Set Rally Point"
inline constexpr uint32_t clear_rally_point = 0x2b0;              // "Clear Rally Point"
inline constexpr uint32_t abandon_city = 0x2b4;                   // "Abandon City"
inline constexpr uint32_t civilopedia_entry_for = 0x2b8;          // "View Civilopedia entry for"
inline constexpr uint32_t aerial_view = 0x2c4;                    // "Aerial View"
inline constexpr uint32_t to = 0x3dc;                             // "to"
inline constexpr uint32_t zoom = 0x3e8;                           // "Zoom"
inline constexpr uint32_t terrain_info = 0x408;                   // "Terrain Info"
inline constexpr uint32_t description = 0x3f0;                    // "Description"
inline constexpr uint32_t back = 0x40c;                           // "Back"
inline constexpr uint32_t set_continental_rally_point = 0x410;    // "Set Continental Rally Point"
inline constexpr uint32_t clear_continental_rally_point = 0x414;  // "Clear Continental Rally Point"
inline constexpr uint32_t food = 0x524;                           // "Food:"
inline constexpr uint32_t shields = 0x528;                        // "Shields:"
inline constexpr uint32_t gold_yield = 0x52c;                     // "Gold:"
inline constexpr uint32_t no_information = 0x544;                 // "No information available"
inline constexpr uint32_t units = 0x58c;                          // "units"
inline constexpr uint32_t rename = 0x7f0;                         // "Rename"

// The diplomacy screen's gold ("in treasury") and resources ("extra").
inline constexpr uint32_t in_treasury = 0x570;  // "in treasury"
inline constexpr uint32_t extra = 0x574;        // "extra"
// Its table: a network game's buttons and who has accepted, the heads of
// the two sides, the tabs ("New" is new_city's label), how long a deal
// lasts, and a deal's items; the advisor's "More"; and the expressions.
inline constexpr uint32_t send = 0x4c;                // "Send"
inline constexpr uint32_t exit_talk = 0x50;           // "Exit"
inline constexpr uint32_t we_accepted = 0x1c8;        // "We have accepted their offer"
inline constexpr uint32_t we_not_accepted = 0x1cc;    // "We have not accepted their offer"
inline constexpr uint32_t they_accepted = 0x1d0;      // "They have accepted our offer"
inline constexpr uint32_t they_not_accepted = 0x1d4;  // "They have not accepted our offer"
inline constexpr uint32_t accept = 0x1d8;             // "Accept"
inline constexpr uint32_t do_not_accept = 0x1dc;      // "Do Not Accept"
inline constexpr uint32_t they = 0x324;               // "They"
inline constexpr uint32_t gave = 0x328;               // "Gave"
inline constexpr uint32_t we = 0x32c;                 // "We"
inline constexpr uint32_t offer = 0x330;              // "Offer"
inline constexpr uint32_t offers = 0x334;             // "Offers"
inline constexpr uint32_t want = 0x338;               // "Want"
inline constexpr uint32_t wants = 0x33c;              // "Wants"
inline constexpr uint32_t give = 0x340;               // "Give"
inline constexpr uint32_t gives = 0x344;              // "Gives"
inline constexpr uint32_t clear_table = 0x348;        // "Clear Table"
inline constexpr uint32_t new_deal = 0x34c;           // "New"
inline constexpr uint32_t active = 0x350;             // "Active"
inline constexpr uint32_t gold_item = 0x360;          // "Gold"
inline constexpr uint32_t alliance = 0x364;           // "Alliance"
inline constexpr uint32_t embargo = 0x368;            // "Embargo"
inline constexpr uint32_t contact = 0x404;            // "Contact"
inline constexpr uint32_t more = 0x4a0;               // "More"
inline constexpr uint32_t lasts_until_war = 0x4b0;    // "This deal will last until war is redeclared."
inline constexpr uint32_t lasts_or_canceled = 0x4b4;  // "This deal may be canceled peacefully after 20 turns."
inline constexpr uint32_t lasts_twenty_turns = 0x4b8; // "This deal will last for 20 turns."
inline constexpr uint32_t angry = 0xbe8;              // "Angry"
inline constexpr uint32_t neutral = 0xbec;            // "Neutral"
inline constexpr uint32_t happy = 0xbf0;              // "Happy"
inline constexpr uint32_t show_expression = 0xbf4;    // "Show Expression"
// The city screen's buttons' tooltips and its culture line ("Expand in 3
// turns").
inline constexpr uint32_t production = 0x258;  // "Production"
// The Civilopedia's sections (civilopedia_read), and its entry of what
// has no text ("INVALID").
inline constexpr uint32_t civilopedia_main = 0x594;       // "Main"
inline constexpr uint32_t game_concepts = 0x598;          // "Game Concepts"
inline constexpr uint32_t city_improvements = 0x59c;      // "City Improvements"
inline constexpr uint32_t governments = 0x5a0;            // "Governments"
inline constexpr uint32_t civilization_advances = 0x5a4;  // "Civilization Advances"
inline constexpr uint32_t worker_actions = 0x5ac;         // "Worker Actions"
inline constexpr uint32_t terrain = 0x5b0;                // "Terrain"
inline constexpr uint32_t units_section = 0x5b4;          // "Units"
inline constexpr uint32_t great_wonders = 0x5b8;          // "Great Wonders"
inline constexpr uint32_t small_wonders = 0x5bc;          // "Small Wonders"
inline constexpr uint32_t tribes = 0x5c0;                 // "Tribes"
inline constexpr uint32_t civilopedia_index = 0x5c4;      // "Index"
inline constexpr uint32_t bonus_resources = 0x5c8;        // "Bonus Resources"
inline constexpr uint32_t luxury_resources = 0x5cc;       // "Luxury Resources"
inline constexpr uint32_t strategic_resources = 0x5d0;    // "Strategic Resources"
inline constexpr uint32_t resource_index = 0x5d4;         // "Resource Index"
inline constexpr uint32_t invalid = 0x6bc;                // "INVALID"
inline constexpr uint32_t resources = 0x6d8;              // "Resources"
// The Civilopedia's pages of the scenario's records (civilopedia_records.h):
// their headings, a building's and a unit type's figures, and "per turn".
inline constexpr uint32_t per_turn = 0x384;               // "per turn"
inline constexpr uint32_t requires_heading = 0x5dc;       // "REQUIRES"
inline constexpr uint32_t allows_heading = 0x5e0;         // "ALLOWS"
inline constexpr uint32_t tile_bonus = 0x5ec;             // "TILE BONUS"
inline constexpr uint32_t spaceship_components = 0x5f0;   // "Spaceship Component(s)"
inline constexpr uint32_t required_government = 0x63c;    // "Required Government"
inline constexpr uint32_t cost = 0x640;                   // "Cost"
inline constexpr uint32_t maintenance = 0x644;            // "Maintenance"
inline constexpr uint32_t culture = 0x648;                // "Culture"
inline constexpr uint32_t made_obsolete_by = 0x64c;       // "Made Obsolete By"
inline constexpr uint32_t stats = 0x684;                  // "Stats"
inline constexpr uint32_t attack = 0x688;                 // "Attack"
inline constexpr uint32_t defense = 0x68c;                // "Defense"
inline constexpr uint32_t movement = 0x690;               // "Movement"
inline constexpr uint32_t operational_range = 0x694;      // "Operational Range"
inline constexpr uint32_t population_cost = 0x698;        // "Population Cost"
inline constexpr uint32_t bombard = 0x69c;                // "Bombard"
inline constexpr uint32_t bombard_range = 0x6a0;          // "Range"
inline constexpr uint32_t rate_of_fire = 0x6a4;           // "Rate of Fire"
inline constexpr uint32_t anti_air_defense = 0x6a8;       // "Anti-Air Defense"
inline constexpr uint32_t transport_capacity = 0x6ac;     // "Transport Capacity"
inline constexpr uint32_t upgrades_to = 0x6b4;            // "Upgrades To"
inline constexpr uint32_t advances = 0x6c8;               // "Advances"
// The Civilopedia's pages of techs, terrains and worker jobs.
inline constexpr uint32_t river = 0x3b8;                  // "River"
inline constexpr uint32_t grassland_with_shield = 0x650;  // "Grassland with Shield"
inline constexpr uint32_t fresh_water_lake = 0x654;       // "Fresh Water Lake"
inline constexpr uint32_t statistics = 0x658;             // "STATISTICS"
inline constexpr uint32_t yield = 0x65c;                  // "YIELD"
inline constexpr uint32_t base_tile_yield = 0x660;        // "Base Tile Yield"
inline constexpr uint32_t movement_cost = 0x664;          // "Movement Cost"
inline constexpr uint32_t irrigation_bonus = 0x668;       // "Irrigation Bonus"
inline constexpr uint32_t mining_bonus = 0x66c;           // "Mining Bonus"
inline constexpr uint32_t road_bonus = 0x670;             // "Road Bonus"
inline constexpr uint32_t defensive_bonus = 0x674;        // "Defensive Bonus"
inline constexpr uint32_t build_colony = 0x678;           // "Build Colony"
inline constexpr uint32_t base_turns = 0x67c;             // "Base Turns to Complete"
inline constexpr uint32_t city_imps = 0x6c0;              // "City Imp's"
inline constexpr uint32_t actions = 0x6c4;                // "Actions"
inline constexpr uint32_t gr_wonders = 0x6cc;             // "Gr Wonders"
inline constexpr uint32_t sm_wonders = 0x6d0;             // "Sm Wonders"
inline constexpr uint32_t govts = 0x6d4;                  // "Govts"
inline constexpr uint32_t city_view = 0xad0;              // "City View"
inline constexpr uint32_t next_city = 0xad4;              // "Next City"
inline constexpr uint32_t previous_city = 0xad8;          // "Previous City"
inline constexpr uint32_t expand = 0x230;                 // "Expand"
inline constexpr uint32_t in = 0x304;                     // "in"
inline constexpr uint32_t future_tech = 0x308;            // "Future Tech"

// The copyright's four lines under the title.
inline constexpr uint32_t copyright_1 = 0xabc;
inline constexpr uint32_t copyright_2 = 0xac0;
inline constexpr uint32_t copyright_3 = 0xac4;
inline constexpr uint32_t copyright_4 = 0xac8;

// The main menu's eleven items, from "Play Last World" to "Exit".
inline constexpr uint32_t main_menu_items = 0xc54;

// The GameSpy connect's popup: "Attempting to Connect to GameSpy." and
// "Seconds." after the seconds left.
inline constexpr uint32_t connecting_to_gamespy = 0x4;
inline constexpr uint32_t seconds = 0x1c;
// The join's popup (civ3/ui/mp_joining.cpp): "Attempting to Connect to
// Multiplayer Game.", and the waiting popup's (civ3/ui/mp_waiting.cpp):
// "Waiting for players.", "Waiting on Player #%d (%s)." and its button's
// "Drop Player".
inline constexpr uint32_t connecting_to_game = 0x18;
inline constexpr uint32_t waiting_for_players = 0x20;
inline constexpr uint32_t waiting_on_player = 0x24;
inline constexpr uint32_t drop_player = 0x28;
// The lobby's (civ3/ui/mp_lobby.cpp): "Direct IP", the default nick
// "Player" and a hosted session's name after the nick, "'s_Game".
inline constexpr uint32_t direct_ip = 0x30;
inline constexpr uint32_t player_word = 0x5c;
inline constexpr uint32_t s_game = 0x94;
// The governor's check box: "Default Setting for New Cities".
inline constexpr uint32_t default_setting_for_new_cities = 0xab8;

// The replay screen's (civ3/ui/replay_screen.cpp): its buttons' tips, its
// title ("SUMMARY REPLAY"), its date ("Current Date:"), the headings of its
// histograph's picker ("View Histograph by") and of its check box ("Show
// event location"), the picker's measures ("Culture" is culture's) and the
// Exit button's tip.
inline constexpr uint32_t replay_rewind = 0x268;            // "Rewind"
inline constexpr uint32_t replay_back = 0x26c;              // "Back One Turn"
inline constexpr uint32_t replay_stop = 0x270;              // "Stop"
inline constexpr uint32_t replay_play = 0x274;              // "Play"
inline constexpr uint32_t replay_forward = 0x278;           // "Forward One Turn"
inline constexpr uint32_t replay_title = 0x2e4;             // "SUMMARY REPLAY"
inline constexpr uint32_t replay_date = 0x2e8;              // "Current Date:"
inline constexpr uint32_t replay_histograph_by = 0x2dc;     // "View Histograph by"
inline constexpr uint32_t replay_show_location = 0x2c8;     // "Show event location"
inline constexpr uint32_t power = 0x744;                    // "Power"
inline constexpr uint32_t score = 0x748;                    // "Score"
inline constexpr uint32_t victory_points = 0x74c;           // "Victory Points"
inline constexpr uint32_t exit_word = 0x6f0;                // "Exit"
// The replay's events' rows, by the log's kinds (game/replay.h's
// Replay::Kind): "$CITY0 founded in $DATE1" and the others of a city and a
// wonder; a king killed; a princess captured, picked up and rescued; a
// victory point location secured and lost; a great leader; a golden age.
inline constexpr uint32_t replay_wonder = 0x2cc;            // "$WONDER0 created in $DATE1"
inline constexpr uint32_t replay_captured = 0x2d0;          // "$CITY0 captured in $DATE1"
inline constexpr uint32_t replay_destroyed = 0x2d4;         // "$CITY0 destroyed in $DATE1"
inline constexpr uint32_t replay_founded = 0x2d8;           // "$CITY0 founded in $DATE1"
inline constexpr uint32_t replay_king_killed = 0xc80;
inline constexpr uint32_t replay_princess_captured = 0xc84;
inline constexpr uint32_t replay_princess_rescued = 0xc88;
inline constexpr uint32_t replay_princess_picked_up = 0xc8c;
inline constexpr uint32_t replay_location_secured = 0xc90;
inline constexpr uint32_t replay_location_lost = 0xc94;
inline constexpr uint32_t replay_great_leader = 0xc98;
inline constexpr uint32_t replay_golden_age = 0xc9c;

// The Historical Ranking's title ("HISTORICAL RANKING"), its heading
// ("History will remember you as:") and its 14 titles, "the Worthless" to
// "the Magnificent", a bulb each (civ3/ui/rank_view.cpp).
inline constexpr uint32_t rank_view_title = 0x950;
inline constexpr uint32_t rank_view_heading = 0x954;
inline constexpr uint32_t rank_titles = 0x958;

// The victory screen's remarks to the screen player (civ3/ui/victory_screen.cpp),
// runs of labels by the end and the speaker's fate. To a victory: from the
// losing team ("Get me a new team!", 5) or the winning alliance ("WE are the
// champions.", 5) where the game has alliances; else from a leader still in
// the game after a culture or diplomatic victory ("You're the big dog now!",
// 10), or from one beaten ("Luck, it was all luck!", 10) with a space race's
// and a domination's pairs where it is in the game, else with those of one
// the screen player eliminated (4), "Real warriors don't need allies to
// win!" after a diplomatic victory and the assimilated's after a cultural
// one, or those of one never met (2). To a retirement ("There's no shame in
// retiring...", 10), with a pair from one out of the game, the screen
// player's victim's or another's. To a defeat ("Go back to chieftain!", 10),
// with "You wasted your time killing me off..." from the screen player's
// victim or "Together we could have survived..." from another out of the
// game. The labels between those, 0xa90 to 0xaa7 (a diplomatic, a cultural,
// a conquest's and a score's defeat's), are never drawn.
inline constexpr uint32_t remarks_losing_alliance = 0x990;
inline constexpr uint32_t remarks_winning_alliance = 0x9a4;
inline constexpr uint32_t remarks_defeat = 0x9b8;
inline constexpr uint32_t remarks_retirement = 0x9e0;
inline constexpr uint32_t remarks_beaten = 0xa08;
inline constexpr uint32_t remarks_peaceful_victory = 0xa30;
inline constexpr uint32_t remarks_eliminated = 0xa58;
inline constexpr uint32_t remarks_never_met = 0xa68;
inline constexpr uint32_t remark_needed_no_allies = 0xa70;
inline constexpr uint32_t remark_assimilated = 0xa74;
inline constexpr uint32_t remarks_space_race = 0xa78;
inline constexpr uint32_t remarks_domination = 0xa80;
inline constexpr uint32_t remark_killed_off = 0xa88;
inline constexpr uint32_t remark_together = 0xa8c;
inline constexpr uint32_t remarks_retired_killer = 0xaa8;
inline constexpr uint32_t remarks_retired_survivor = 0xab0;

} // namespace civ3::labels
