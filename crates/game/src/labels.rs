//! The text labels (Text\labels.txt's #LABELS) as the game keeps them: a
//! table of pointers to their lines, by their order in the file, which
//! `text_labels` points to. Hand-written code reads a label by its byte
//! offset in the table (`state::labels::get`).

pub const original_pointer_size: u32 = 4;

// The network game's staging screen (`civ3_ui::net`): the rules' arrival, the
// countdown's lines, a machine's joining and leaving, the game's speeds, the
// scenario's line and the speed of none.
/// "Receiving default rules from host..."
pub const receiving_default_rules: u32 = 0x64;
/// "Receiving {modified} rules from host..."
pub const receiving_custom_rules: u32 = 0x68;
/// "The countdown has been canceled."
pub const countdown_cancelled: u32 = 0xac;
/// "The game will begin in 5 seconds."
pub const begins_in_5: u32 = 0xb0;
/// "The game will begin in 10 seconds."
pub const begins_in_10: u32 = 0xb4;
/// "Change your ready state to cancel countdown."
pub const cancel_countdown: u32 = 0xb8;
/// "has joined the game."
pub const has_joined: u32 = 0xbc;
/// "has left the game."
pub const has_left: u32 = 0xc0;
/// "Slow", then "Normal" and "Fast"
pub const speed_slow: u32 = 0xc4;
pub const speed_end: u32 = 0xd0;
/// "Scenario"
pub const scenario: u32 = 0x19c;
/// "None"
pub const none: u32 = 0x1e0;

/// "The trade was completed successfully."
pub const trade_completed: u32 = 0x6c;
/// "Sell"
pub const sell: u32 = 0x2e0;
/// "Autosave"
pub const autosave: u32 = 0x300;
/// "Space available:"
pub const space_available: u32 = 0x314;
/// "Troops"
pub const troops: u32 = 0x31c;
/// "New"
pub const new_city: u32 = 0x34c;
/// "turn"
pub const turn: u32 = 0x36c;
/// "turns"
pub const turns: u32 = 0x370;
/// "OK"
pub const ok: u32 = 0x374;
/// "Cancel"
pub const cancel: u32 = 0x378;
// The civilizations' eight traits' names, by trait (biq::Civilization's
// has_trait): "Militaristic" first.
pub const traits: u32 = 0x4d4;
/// "and"
pub const and_word: u32 = 0x510;
/// "Civilopedia"
pub const civilopedia: u32 = 0x514;
/// "at War"
pub const at_war: u32 = 0x568;
/// "at Peace"
pub const at_peace: u32 = 0x56c;
/// "gold"
pub const gold: u32 = 0x578;
/// "Unhappiness Causes"
pub const unhappiness_causes: u32 = 0x57c;
// The United Nations' ballot ("Abstain") and its results' "abstains" and
// "votes for".
pub const abstain: u32 = 0x580;
pub const abstains: u32 = 0x584;
pub const votes_for: u32 = 0x588;
/// "no city"
pub const no_city: u32 = 0x7ec;
/// "Enter Seed: "
pub const enter_seed: u32 = 0x808;
// The end of the game's popup: a victory of each kind, from "a Domination
// Victory"; a humiliating defeat ("a humiliating loss", then each kind's)
// and an embarrassing one ("an embarrassing defeat", then each kind's).
pub const victories: u32 = 0x8ec;
pub const humiliating_losses: u32 = 0x908;
pub const embarrassing_defeats: u32 = 0x92c;
/// "Colony"
pub const colony: u32 = 0xacc;
// The progress of a scenario's and a new game's set-up.
pub const configuring_scenario: u32 = 0xadc;
pub const initializing_game: u32 = 0xae0;
pub const initializing_players: u32 = 0xae4;
pub const configuring_barbarians: u32 = 0xae8;
pub const configuring_human: u32 = 0xaec;
pub const configuring_ai: u32 = 0xaf0;
pub const customizing_players: u32 = 0xaf4;
pub const assigning_colors: u32 = 0xaf8;
// The names and orders of the worker jobs that the TFRM fix-up adds, in
// pairs from the airfield's name ("Airfield").
pub const worker_jobs: u32 = 0xc34;
// "Bombardment failed. Cannot bombard until current combat is resolved."
pub const bombard_in_combat: u32 = 0xd84;

// The tile's menu (MainScreen::open_right_click_menu) and its info box
// (open_tile_info).
/// "Conduct Espionage"
pub const conduct_espionage: u32 = 0x28c;
/// "Continue"
pub const continue_label: u32 = 0x27c;
/// "Wake All"
pub const wake_all: u32 = 0x280;
/// "Wake Transported"
pub const wake_transported: u32 = 0x284;
/// "Fortify All"
pub const fortify_all: u32 = 0x288;
/// "Disorder Report"
pub const disorder_report: u32 = 0x290;
/// "Change Production"
pub const change_production: u32 = 0x294;
/// "Hurry Production"
pub const hurry_production: u32 = 0x298;
/// "Convert to Specialist"
pub const convert_to_specialist: u32 = 0x29c;
/// "Draft Citizen"
pub const draft_citizen: u32 = 0x2a0;
/// "Select Specialist"
pub const select_specialist: u32 = 0x2a4;
/// "Contact Governor"
pub const contact_governor: u32 = 0x2a8;
/// "Set Rally Point"
pub const set_rally_point: u32 = 0x2ac;
/// "Clear Rally Point"
pub const clear_rally_point: u32 = 0x2b0;
/// "Abandon City"
pub const abandon_city: u32 = 0x2b4;
/// "View Civilopedia entry for"
pub const civilopedia_entry_for: u32 = 0x2b8;
/// "Aerial View"
pub const aerial_view: u32 = 0x2c4;
/// "to"
pub const to: u32 = 0x3dc;
/// "Zoom"
pub const zoom: u32 = 0x3e8;
/// "Terrain Info"
pub const terrain_info: u32 = 0x408;
/// "Description"
pub const description: u32 = 0x3f0;
/// "Back"
pub const back: u32 = 0x40c;
/// "Set Continental Rally Point"
pub const set_continental_rally_point: u32 = 0x410;
/// "Clear Continental Rally Point"
pub const clear_continental_rally_point: u32 = 0x414;
/// "Food:"
pub const food: u32 = 0x524;
/// "Shields:"
pub const shields: u32 = 0x528;
/// "Gold:"
pub const gold_yield: u32 = 0x52c;
/// "No information available"
pub const no_information: u32 = 0x544;
/// "units"
pub const units: u32 = 0x58c;
/// "Rename"
pub const rename: u32 = 0x7f0;

// The diplomacy screen's gold ("in treasury") and resources ("extra").
/// "in treasury"
pub const in_treasury: u32 = 0x570;
/// "extra"
pub const extra: u32 = 0x574;
// Its table: a network game's buttons and who has accepted, the heads of
// the two sides, the tabs ("New" is new_city's label), how long a deal
// lasts, and a deal's items; the advisor's "More"; and the expressions.
/// "Send"
pub const send: u32 = 0x4c;
/// "Exit"
pub const exit_talk: u32 = 0x50;
/// "We have accepted their offer"
pub const we_accepted: u32 = 0x1c8;
/// "We have not accepted their offer"
pub const we_not_accepted: u32 = 0x1cc;
/// "They have accepted our offer"
pub const they_accepted: u32 = 0x1d0;
/// "They have not accepted our offer"
pub const they_not_accepted: u32 = 0x1d4;
/// "Accept"
pub const accept: u32 = 0x1d8;
/// "Do Not Accept"
pub const do_not_accept: u32 = 0x1dc;
/// "They"
pub const they: u32 = 0x324;
/// "Gave"
pub const gave: u32 = 0x328;
/// "We"
pub const we: u32 = 0x32c;
/// "Offer"
pub const offer: u32 = 0x330;
/// "Offers"
pub const offers: u32 = 0x334;
/// "Want"
pub const want: u32 = 0x338;
/// "Wants"
pub const wants: u32 = 0x33c;
/// "Give"
pub const give: u32 = 0x340;
/// "Gives"
pub const gives: u32 = 0x344;
/// "Clear Table"
pub const clear_table: u32 = 0x348;
/// "New"
pub const new_deal: u32 = 0x34c;
/// "Active"
pub const active: u32 = 0x350;
/// "Gold"
pub const gold_item: u32 = 0x360;
/// "Alliance"
pub const alliance: u32 = 0x364;
/// "Embargo"
pub const embargo: u32 = 0x368;
/// "Contact"
pub const contact: u32 = 0x404;
/// "More"
pub const more: u32 = 0x4a0;
/// "This deal will last until war is redeclared."
pub const lasts_until_war: u32 = 0x4b0;
/// "This deal may be canceled peacefully after 20 turns."
pub const lasts_or_canceled: u32 = 0x4b4;
/// "This deal will last for 20 turns."
pub const lasts_twenty_turns: u32 = 0x4b8;
/// "Angry"
pub const angry: u32 = 0xbe8;
/// "Neutral"
pub const neutral: u32 = 0xbec;
/// "Happy"
pub const happy: u32 = 0xbf0;
/// "Show Expression"
pub const show_expression: u32 = 0xbf4;
// The city screen's buttons' tooltips and its culture line ("Expand in 3
// turns").
/// "Production"
pub const production: u32 = 0x258;
// The Civilopedia's sections (Civilopedia::read), and its entry of what
// has no text ("INVALID").
/// "Main"
pub const civilopedia_main: u32 = 0x594;
/// "Game Concepts"
pub const game_concepts: u32 = 0x598;
/// "City Improvements"
pub const city_improvements: u32 = 0x59c;
/// "Governments"
pub const governments: u32 = 0x5a0;
/// "Civilization Advances"
pub const civilization_advances: u32 = 0x5a4;
/// "Worker Actions"
pub const worker_actions: u32 = 0x5ac;
/// "Terrain"
pub const terrain: u32 = 0x5b0;
/// "Units"
pub const units_section: u32 = 0x5b4;
/// "Great Wonders"
pub const great_wonders: u32 = 0x5b8;
/// "Small Wonders"
pub const small_wonders: u32 = 0x5bc;
/// "Tribes"
pub const tribes: u32 = 0x5c0;
/// "Index"
pub const civilopedia_index: u32 = 0x5c4;
/// "Bonus Resources"
pub const bonus_resources: u32 = 0x5c8;
/// "Luxury Resources"
pub const luxury_resources: u32 = 0x5cc;
/// "Strategic Resources"
pub const strategic_resources: u32 = 0x5d0;
/// "Resource Index"
pub const resource_index: u32 = 0x5d4;
/// "INVALID"
pub const invalid: u32 = 0x6bc;
/// "Resources"
pub const resources: u32 = 0x6d8;
// The Civilopedia's pages of the scenario's records
// (`civ3_ui::civilopedia_records`): their headings, a building's and a unit
// type's figures, and "per turn".
/// "per turn"
pub const per_turn: u32 = 0x384;
/// "REQUIRES"
pub const requires_heading: u32 = 0x5dc;
/// "ALLOWS"
pub const allows_heading: u32 = 0x5e0;
/// "TILE BONUS"
pub const tile_bonus: u32 = 0x5ec;
/// "Spaceship Component(s)"
pub const spaceship_components: u32 = 0x5f0;
/// "Required Government"
pub const required_government: u32 = 0x63c;
/// "Cost"
pub const cost: u32 = 0x640;
/// "Maintenance"
pub const maintenance: u32 = 0x644;
/// "Culture"
pub const culture: u32 = 0x648;
/// "Made Obsolete By"
pub const made_obsolete_by: u32 = 0x64c;
/// "Stats"
pub const stats: u32 = 0x684;
/// "Attack"
pub const attack: u32 = 0x688;
/// "Defense"
pub const defense: u32 = 0x68c;
/// "Movement"
pub const movement: u32 = 0x690;
/// "Operational Range"
pub const operational_range: u32 = 0x694;
/// "Population Cost"
pub const population_cost: u32 = 0x698;
/// "Bombard"
pub const bombard: u32 = 0x69c;
/// "Range"
pub const bombard_range: u32 = 0x6a0;
/// "Rate of Fire"
pub const rate_of_fire: u32 = 0x6a4;
/// "Anti-Air Defense"
pub const anti_air_defense: u32 = 0x6a8;
/// "Transport Capacity"
pub const transport_capacity: u32 = 0x6ac;
/// "Upgrades To"
pub const upgrades_to: u32 = 0x6b4;
/// "Advances"
pub const advances: u32 = 0x6c8;
// The Civilopedia's pages of techs, terrains and worker jobs.
/// "River"
pub const river: u32 = 0x3b8;
/// "Grassland with Shield"
pub const grassland_with_shield: u32 = 0x650;
/// "Fresh Water Lake"
pub const fresh_water_lake: u32 = 0x654;
/// "STATISTICS"
pub const statistics: u32 = 0x658;
/// "YIELD"
pub const r#yield: u32 = 0x65c;
/// "Base Tile Yield"
pub const base_tile_yield: u32 = 0x660;
/// "Movement Cost"
pub const movement_cost: u32 = 0x664;
/// "Irrigation Bonus"
pub const irrigation_bonus: u32 = 0x668;
/// "Mining Bonus"
pub const mining_bonus: u32 = 0x66c;
/// "Road Bonus"
pub const road_bonus: u32 = 0x670;
/// "Defensive Bonus"
pub const defensive_bonus: u32 = 0x674;
/// "Build Colony"
pub const build_colony: u32 = 0x678;
/// "Base Turns to Complete"
pub const base_turns: u32 = 0x67c;
/// "City Imp's"
pub const city_imps: u32 = 0x6c0;
/// "Actions"
pub const actions: u32 = 0x6c4;
/// "Gr Wonders"
pub const gr_wonders: u32 = 0x6cc;
/// "Sm Wonders"
pub const sm_wonders: u32 = 0x6d0;
/// "Govts"
pub const govts: u32 = 0x6d4;
/// "City View"
pub const city_view: u32 = 0xad0;
/// "Next City"
pub const next_city: u32 = 0xad4;
/// "Previous City"
pub const previous_city: u32 = 0xad8;
/// "Expand"
pub const expand: u32 = 0x230;
/// "in"
pub const r#in: u32 = 0x304;
/// "Future Tech"
pub const future_tech: u32 = 0x308;

// The copyright's four lines under the title.
pub const copyright_1: u32 = 0xabc;
pub const copyright_2: u32 = 0xac0;
pub const copyright_3: u32 = 0xac4;
pub const copyright_4: u32 = 0xac8;

// The main menu's eleven items, from "Play Last World" to "Exit".
pub const main_menu_items: u32 = 0xc54;

// The GameSpy connect's popup: "Attempting to Connect to GameSpy." and
// "Seconds." after the seconds left.
pub const connecting_to_gamespy: u32 = 0x4;
pub const seconds: u32 = 0x1c;
// The join's popup (`civ3_ui::mp::mp_joining`): "Attempting to Connect to
// Multiplayer Game.", and the waiting popup's (`civ3_ui::mp::mp_waiting`):
// "Waiting for players.", "Waiting on Player #%d (%s)." and its button's
// "Drop Player".
pub const connecting_to_game: u32 = 0x18;
pub const waiting_for_players: u32 = 0x20;
pub const waiting_on_player: u32 = 0x24;
pub const drop_player: u32 = 0x28;
// The lobby's (`civ3_ui::mp::mp_lobby`): "Direct IP", the default nick
// "Player" and a hosted session's name after the nick, "'s_Game".
pub const direct_ip: u32 = 0x30;
pub const player_word: u32 = 0x5c;
pub const s_game: u32 = 0x94;
// The governor's check box: "Default Setting for New Cities".
pub const default_setting_for_new_cities: u32 = 0xab8;

// The replay screen's (`civ3_ui::screens::replay_screen`): its buttons'
// tips, its title ("SUMMARY REPLAY"), its date ("Current Date:"), the
// headings of its histograph's picker ("View Histograph by") and of its
// check box ("Show event location"), the picker's measures ("Culture" is
// culture's) and the Exit button's tip.
/// "Rewind"
pub const replay_rewind: u32 = 0x268;
/// "Back One Turn"
pub const replay_back: u32 = 0x26c;
/// "Stop"
pub const replay_stop: u32 = 0x270;
/// "Play"
pub const replay_play: u32 = 0x274;
/// "Forward One Turn"
pub const replay_forward: u32 = 0x278;
/// "SUMMARY REPLAY"
pub const replay_title: u32 = 0x2e4;
/// "Current Date:"
pub const replay_date: u32 = 0x2e8;
/// "View Histograph by"
pub const replay_histograph_by: u32 = 0x2dc;
/// "Show event location"
pub const replay_show_location: u32 = 0x2c8;
/// "Power"
pub const power: u32 = 0x744;
/// "Score"
pub const score: u32 = 0x748;
/// "Victory Points"
pub const victory_points: u32 = 0x74c;
/// "Exit"
pub const exit_word: u32 = 0x6f0;
// The replay's events' rows, by the log's kinds (`crate::replay`'s
// Replay::Kind): "$CITY0 founded in $DATE1" and the others of a city and a
// wonder; a king killed; a princess captured, picked up and rescued; a
// victory point location secured and lost; a great leader; a golden age.
/// "$WONDER0 created in $DATE1"
pub const replay_wonder: u32 = 0x2cc;
/// "$CITY0 captured in $DATE1"
pub const replay_captured: u32 = 0x2d0;
/// "$CITY0 destroyed in $DATE1"
pub const replay_destroyed: u32 = 0x2d4;
/// "$CITY0 founded in $DATE1"
pub const replay_founded: u32 = 0x2d8;
pub const replay_king_killed: u32 = 0xc80;
pub const replay_princess_captured: u32 = 0xc84;
pub const replay_princess_rescued: u32 = 0xc88;
pub const replay_princess_picked_up: u32 = 0xc8c;
pub const replay_location_secured: u32 = 0xc90;
pub const replay_location_lost: u32 = 0xc94;
pub const replay_great_leader: u32 = 0xc98;
pub const replay_golden_age: u32 = 0xc9c;

// The Historical Ranking's title ("HISTORICAL RANKING"), its heading
// ("History will remember you as:") and its 14 titles, "the Worthless" to
// "the Magnificent", a bulb each (`civ3_ui::screens::rank_view`).
pub const rank_view_title: u32 = 0x950;
pub const rank_view_heading: u32 = 0x954;
pub const rank_titles: u32 = 0x958;

// The victory screen's remarks to the screen player
// (`civ3_ui::screens::victory_screen`), runs of labels by the end and the
// speaker's fate. To a victory: from the losing team ("Get me a new team!", 5)
// or the winning alliance ("WE are the champions.", 5) where the game has
// alliances; else from a leader still in the game after a culture or diplomatic
// victory ("You're the big dog now!", 10), or from one beaten ("Luck, it was
// all luck!", 10) with a space race's and a domination's pairs where it is in
// the game, else with those of one the screen player eliminated (4), "Real
// warriors don't need allies to win!" after a diplomatic victory and the
// assimilated's after a cultural one, or those of one never met (2). To a
// retirement ("There's no shame in retiring...", 10), with a pair from one out
// of the game, the screen player's victim's or another's. To a defeat ("Go back
// to chieftain!", 10), with "You wasted your time killing me off..." from the
// screen player's victim or "Together we could have survived..." from another
// out of the game. The labels between those, 0xa90 to 0xaa7 (a diplomatic, a
// cultural, a conquest's and a score's defeat's), are never drawn.
pub const remarks_losing_alliance: u32 = 0x990;
pub const remarks_winning_alliance: u32 = 0x9a4;
pub const remarks_defeat: u32 = 0x9b8;
pub const remarks_retirement: u32 = 0x9e0;
pub const remarks_beaten: u32 = 0xa08;
pub const remarks_peaceful_victory: u32 = 0xa30;
pub const remarks_eliminated: u32 = 0xa58;
pub const remarks_never_met: u32 = 0xa68;
pub const remark_needed_no_allies: u32 = 0xa70;
pub const remark_assimilated: u32 = 0xa74;
pub const remarks_space_race: u32 = 0xa78;
pub const remarks_domination: u32 = 0xa80;
pub const remark_killed_off: u32 = 0xa88;
pub const remark_together: u32 = 0xa8c;
pub const remarks_retired_killer: u32 = 0xaa8;
pub const remarks_retired_survivor: u32 = 0xab0;
