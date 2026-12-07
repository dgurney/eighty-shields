//! The text labels (Text\labels.txt's #LABELS) as the game keeps them: a
//! table of pointers to their lines, by their order in the file, which
//! `text_labels` points to. Hand-written code reads a label by its byte
//! offset in the table (`state::labels::get`).

pub const ORIGINAL_POINTER_SIZE: u32 = 4;

// The network game's staging screen (`civ3_ui::net`): the rules' arrival, the
// countdown's lines, a machine's joining and leaving, the game's speeds, the
// scenario's line and the speed of none.
/// "Receiving default rules from host..."
pub const RECEIVING_DEFAULT_RULES: u32 = 0x64;
/// "Receiving {modified} rules from host..."
pub const RECEIVING_CUSTOM_RULES: u32 = 0x68;
/// "The countdown has been canceled."
pub const COUNTDOWN_CANCELLED: u32 = 0xac;
/// "The game will begin in 5 seconds."
pub const BEGINS_IN_5: u32 = 0xb0;
/// "The game will begin in 10 seconds."
pub const BEGINS_IN_10: u32 = 0xb4;
/// "Change your ready state to cancel countdown."
pub const CANCEL_COUNTDOWN: u32 = 0xb8;
/// "has joined the game."
pub const HAS_JOINED: u32 = 0xbc;
/// "has left the game."
pub const HAS_LEFT: u32 = 0xc0;
/// "Slow", then "Normal" and "Fast"
pub const SPEED_SLOW: u32 = 0xc4;
pub const SPEED_END: u32 = 0xd0;
/// "Scenario"
pub const SCENARIO: u32 = 0x19c;
/// "None"
pub const NONE: u32 = 0x1e0;

/// "The trade was completed successfully."
pub const TRADE_COMPLETED: u32 = 0x6c;
/// "Sell"
pub const SELL: u32 = 0x2e0;
/// "Autosave"
pub const AUTOSAVE: u32 = 0x300;
/// "Space available:"
pub const SPACE_AVAILABLE: u32 = 0x314;
/// "Troops"
pub const TROOPS: u32 = 0x31c;
/// "New"
pub const NEW_CITY: u32 = 0x34c;
/// "turn"
pub const TURN: u32 = 0x36c;
/// "turns"
pub const TURNS: u32 = 0x370;
/// "OK"
pub const OK: u32 = 0x374;
/// "Cancel"
pub const CANCEL: u32 = 0x378;
// The civilizations' eight traits' names, by trait (biq::Civilization's
// has_trait): "Militaristic" first.
pub const TRAITS: u32 = 0x4d4;
/// "and"
pub const AND_WORD: u32 = 0x510;
/// "Civilopedia"
pub const CIVILOPEDIA: u32 = 0x514;
/// "at War"
pub const AT_WAR: u32 = 0x568;
/// "at Peace"
pub const AT_PEACE: u32 = 0x56c;
/// "gold"
pub const GOLD: u32 = 0x578;
/// "Unhappiness Causes"
pub const UNHAPPINESS_CAUSES: u32 = 0x57c;
// The United Nations' ballot ("Abstain") and its results' "abstains" and
// "votes for".
pub const ABSTAIN: u32 = 0x580;
pub const ABSTAINS: u32 = 0x584;
pub const VOTES_FOR: u32 = 0x588;
/// "no city"
pub const NO_CITY: u32 = 0x7ec;
/// "Enter Seed: "
pub const ENTER_SEED: u32 = 0x808;
// The end of the game's popup: a victory of each kind, from "a Domination
// Victory"; a humiliating defeat ("a humiliating loss", then each kind's)
// and an embarrassing one ("an embarrassing defeat", then each kind's).
pub const VICTORIES: u32 = 0x8ec;
pub const HUMILIATING_LOSSES: u32 = 0x908;
pub const EMBARRASSING_DEFEATS: u32 = 0x92c;
/// "Colony"
pub const COLONY: u32 = 0xacc;
// The progress of a scenario's and a new game's set-up.
pub const CONFIGURING_SCENARIO: u32 = 0xadc;
pub const INITIALIZING_GAME: u32 = 0xae0;
pub const INITIALIZING_PLAYERS: u32 = 0xae4;
pub const CONFIGURING_BARBARIANS: u32 = 0xae8;
pub const CONFIGURING_HUMAN: u32 = 0xaec;
pub const CONFIGURING_AI: u32 = 0xaf0;
pub const CUSTOMIZING_PLAYERS: u32 = 0xaf4;
pub const ASSIGNING_COLORS: u32 = 0xaf8;
// The names and orders of the worker jobs that the TFRM fix-up adds, in
// pairs from the airfield's name ("Airfield").
pub const WORKER_JOBS: u32 = 0xc34;
// "Bombardment failed. Cannot bombard until current combat is resolved."
pub const BOMBARD_IN_COMBAT: u32 = 0xd84;

// The tile's menu (MainScreen::open_right_click_menu) and its info box
// (open_tile_info).
/// "Conduct Espionage"
pub const CONDUCT_ESPIONAGE: u32 = 0x28c;
/// "Continue"
pub const CONTINUE_LABEL: u32 = 0x27c;
/// "Wake All"
pub const WAKE_ALL: u32 = 0x280;
/// "Wake Transported"
pub const WAKE_TRANSPORTED: u32 = 0x284;
/// "Fortify All"
pub const FORTIFY_ALL: u32 = 0x288;
/// "Disorder Report"
pub const DISORDER_REPORT: u32 = 0x290;
/// "Change Production"
pub const CHANGE_PRODUCTION: u32 = 0x294;
/// "Hurry Production"
pub const HURRY_PRODUCTION: u32 = 0x298;
/// "Convert to Specialist"
pub const CONVERT_TO_SPECIALIST: u32 = 0x29c;
/// "Draft Citizen"
pub const DRAFT_CITIZEN: u32 = 0x2a0;
/// "Select Specialist"
pub const SELECT_SPECIALIST: u32 = 0x2a4;
/// "Contact Governor"
pub const CONTACT_GOVERNOR: u32 = 0x2a8;
/// "Set Rally Point"
pub const SET_RALLY_POINT: u32 = 0x2ac;
/// "Clear Rally Point"
pub const CLEAR_RALLY_POINT: u32 = 0x2b0;
/// "Abandon City"
pub const ABANDON_CITY: u32 = 0x2b4;
/// "View Civilopedia entry for"
pub const CIVILOPEDIA_ENTRY_FOR: u32 = 0x2b8;
/// "Aerial View"
pub const AERIAL_VIEW: u32 = 0x2c4;
/// "to"
pub const TO: u32 = 0x3dc;
/// "Zoom"
pub const ZOOM: u32 = 0x3e8;
/// "Terrain Info"
pub const TERRAIN_INFO: u32 = 0x408;
/// "Description"
pub const DESCRIPTION: u32 = 0x3f0;
/// "Back"
pub const BACK: u32 = 0x40c;
/// "Set Continental Rally Point"
pub const SET_CONTINENTAL_RALLY_POINT: u32 = 0x410;
/// "Clear Continental Rally Point"
pub const CLEAR_CONTINENTAL_RALLY_POINT: u32 = 0x414;
/// "Food:"
pub const FOOD: u32 = 0x524;
/// "Shields:"
pub const SHIELDS: u32 = 0x528;
/// "Gold:"
pub const GOLD_YIELD: u32 = 0x52c;
/// "No information available"
pub const NO_INFORMATION: u32 = 0x544;
/// "units"
pub const UNITS: u32 = 0x58c;
/// "Rename"
pub const RENAME: u32 = 0x7f0;

// The diplomacy screen's gold ("in treasury") and resources ("extra").
/// "in treasury"
pub const IN_TREASURY: u32 = 0x570;
/// "extra"
pub const EXTRA: u32 = 0x574;
// Its table: a network game's buttons and who has accepted, the heads of
// the two sides, the tabs ("New" is new_city's label), how long a deal
// lasts, and a deal's items; the advisor's "More"; and the expressions.
/// "Send"
pub const SEND: u32 = 0x4c;
/// "Exit"
pub const EXIT_TALK: u32 = 0x50;
/// "We have accepted their offer"
pub const WE_ACCEPTED: u32 = 0x1c8;
/// "We have not accepted their offer"
pub const WE_NOT_ACCEPTED: u32 = 0x1cc;
/// "They have accepted our offer"
pub const THEY_ACCEPTED: u32 = 0x1d0;
/// "They have not accepted our offer"
pub const THEY_NOT_ACCEPTED: u32 = 0x1d4;
/// "Accept"
pub const ACCEPT: u32 = 0x1d8;
/// "Do Not Accept"
pub const DO_NOT_ACCEPT: u32 = 0x1dc;
/// "They"
pub const THEY: u32 = 0x324;
/// "Gave"
pub const GAVE: u32 = 0x328;
/// "We"
pub const WE: u32 = 0x32c;
/// "Offer"
pub const OFFER: u32 = 0x330;
/// "Offers"
pub const OFFERS: u32 = 0x334;
/// "Want"
pub const WANT: u32 = 0x338;
/// "Wants"
pub const WANTS: u32 = 0x33c;
/// "Give"
pub const GIVE: u32 = 0x340;
/// "Gives"
pub const GIVES: u32 = 0x344;
/// "Clear Table"
pub const CLEAR_TABLE: u32 = 0x348;
/// "New"
pub const NEW_DEAL: u32 = 0x34c;
/// "Active"
pub const ACTIVE: u32 = 0x350;
/// "Gold"
pub const GOLD_ITEM: u32 = 0x360;
/// "Alliance"
pub const ALLIANCE: u32 = 0x364;
/// "Embargo"
pub const EMBARGO: u32 = 0x368;
/// "Contact"
pub const CONTACT: u32 = 0x404;
/// "More"
pub const MORE: u32 = 0x4a0;
/// "This deal will last until war is redeclared."
pub const LASTS_UNTIL_WAR: u32 = 0x4b0;
/// "This deal may be canceled peacefully after 20 turns."
pub const LASTS_OR_CANCELED: u32 = 0x4b4;
/// "This deal will last for 20 turns."
pub const LASTS_TWENTY_TURNS: u32 = 0x4b8;
/// "Angry"
pub const ANGRY: u32 = 0xbe8;
/// "Neutral"
pub const NEUTRAL: u32 = 0xbec;
/// "Happy"
pub const HAPPY: u32 = 0xbf0;
/// "Show Expression"
pub const SHOW_EXPRESSION: u32 = 0xbf4;
// The city screen's buttons' tooltips and its culture line ("Expand in 3
// turns").
/// "Production"
pub const PRODUCTION: u32 = 0x258;
// The Civilopedia's sections (Civilopedia::read), and its entry of what
// has no text ("INVALID").
/// "Main"
pub const CIVILOPEDIA_MAIN: u32 = 0x594;
/// "Game Concepts"
pub const GAME_CONCEPTS: u32 = 0x598;
/// "City Improvements"
pub const CITY_IMPROVEMENTS: u32 = 0x59c;
/// "Governments"
pub const GOVERNMENTS: u32 = 0x5a0;
/// "Civilization Advances"
pub const CIVILIZATION_ADVANCES: u32 = 0x5a4;
/// "Worker Actions"
pub const WORKER_ACTIONS: u32 = 0x5ac;
/// "Terrain"
pub const TERRAIN: u32 = 0x5b0;
/// "Units"
pub const UNITS_SECTION: u32 = 0x5b4;
/// "Great Wonders"
pub const GREAT_WONDERS: u32 = 0x5b8;
/// "Small Wonders"
pub const SMALL_WONDERS: u32 = 0x5bc;
/// "Tribes"
pub const TRIBES: u32 = 0x5c0;
/// "Index"
pub const CIVILOPEDIA_INDEX: u32 = 0x5c4;
/// "Bonus Resources"
pub const BONUS_RESOURCES: u32 = 0x5c8;
/// "Luxury Resources"
pub const LUXURY_RESOURCES: u32 = 0x5cc;
/// "Strategic Resources"
pub const STRATEGIC_RESOURCES: u32 = 0x5d0;
/// "Resource Index"
pub const RESOURCE_INDEX: u32 = 0x5d4;
/// "INVALID"
pub const INVALID: u32 = 0x6bc;
/// "Resources"
pub const RESOURCES: u32 = 0x6d8;
// The Civilopedia's pages of the scenario's records
// (`civ3_ui::civilopedia_records`): their headings, a building's and a unit
// type's figures, and "per turn".
/// "per turn"
pub const PER_TURN: u32 = 0x384;
/// "REQUIRES"
pub const REQUIRES_HEADING: u32 = 0x5dc;
/// "ALLOWS"
pub const ALLOWS_HEADING: u32 = 0x5e0;
/// "TILE BONUS"
pub const TILE_BONUS: u32 = 0x5ec;
/// "Spaceship Component(s)"
pub const SPACESHIP_COMPONENTS: u32 = 0x5f0;
/// "Required Government"
pub const REQUIRED_GOVERNMENT: u32 = 0x63c;
/// "Cost"
pub const COST: u32 = 0x640;
/// "Maintenance"
pub const MAINTENANCE: u32 = 0x644;
/// "Culture"
pub const CULTURE: u32 = 0x648;
/// "Made Obsolete By"
pub const MADE_OBSOLETE_BY: u32 = 0x64c;
/// "Stats"
pub const STATS: u32 = 0x684;
/// "Attack"
pub const ATTACK: u32 = 0x688;
/// "Defense"
pub const DEFENSE: u32 = 0x68c;
/// "Movement"
pub const MOVEMENT: u32 = 0x690;
/// "Operational Range"
pub const OPERATIONAL_RANGE: u32 = 0x694;
/// "Population Cost"
pub const POPULATION_COST: u32 = 0x698;
/// "Bombard"
pub const BOMBARD: u32 = 0x69c;
/// "Range"
pub const BOMBARD_RANGE: u32 = 0x6a0;
/// "Rate of Fire"
pub const RATE_OF_FIRE: u32 = 0x6a4;
/// "Anti-Air Defense"
pub const ANTI_AIR_DEFENSE: u32 = 0x6a8;
/// "Transport Capacity"
pub const TRANSPORT_CAPACITY: u32 = 0x6ac;
/// "Upgrades To"
pub const UPGRADES_TO: u32 = 0x6b4;
/// "Advances"
pub const ADVANCES: u32 = 0x6c8;
// The Civilopedia's pages of techs, terrains and worker jobs.
/// "River"
pub const RIVER: u32 = 0x3b8;
/// "Grassland with Shield"
pub const GRASSLAND_WITH_SHIELD: u32 = 0x650;
/// "Fresh Water Lake"
pub const FRESH_WATER_LAKE: u32 = 0x654;
/// "STATISTICS"
pub const STATISTICS: u32 = 0x658;
/// "YIELD"
pub const YIELD: u32 = 0x65c;
/// "Base Tile Yield"
pub const BASE_TILE_YIELD: u32 = 0x660;
/// "Movement Cost"
pub const MOVEMENT_COST: u32 = 0x664;
/// "Irrigation Bonus"
pub const IRRIGATION_BONUS: u32 = 0x668;
/// "Mining Bonus"
pub const MINING_BONUS: u32 = 0x66c;
/// "Road Bonus"
pub const ROAD_BONUS: u32 = 0x670;
/// "Defensive Bonus"
pub const DEFENSIVE_BONUS: u32 = 0x674;
/// "Build Colony"
pub const BUILD_COLONY: u32 = 0x678;
/// "Base Turns to Complete"
pub const BASE_TURNS: u32 = 0x67c;
/// "City Imp's"
pub const CITY_IMPS: u32 = 0x6c0;
/// "Actions"
pub const ACTIONS: u32 = 0x6c4;
/// "Gr Wonders"
pub const GR_WONDERS: u32 = 0x6cc;
/// "Sm Wonders"
pub const SM_WONDERS: u32 = 0x6d0;
/// "Govts"
pub const GOVTS: u32 = 0x6d4;
/// "City View"
pub const CITY_VIEW: u32 = 0xad0;
/// "Next City"
pub const NEXT_CITY: u32 = 0xad4;
/// "Previous City"
pub const PREVIOUS_CITY: u32 = 0xad8;
/// "Expand"
pub const EXPAND: u32 = 0x230;
/// "in"
pub const IN: u32 = 0x304;
/// "Future Tech"
pub const FUTURE_TECH: u32 = 0x308;

// The copyright's four lines under the title.
pub const COPYRIGHT_1: u32 = 0xabc;
pub const COPYRIGHT_2: u32 = 0xac0;
pub const COPYRIGHT_3: u32 = 0xac4;
pub const COPYRIGHT_4: u32 = 0xac8;

// The main menu's eleven items, from "Play Last World" to "Exit".
pub const MAIN_MENU_ITEMS: u32 = 0xc54;

// The GameSpy connect's popup: "Attempting to Connect to GameSpy." and
// "Seconds." after the seconds left.
pub const CONNECTING_TO_GAMESPY: u32 = 0x4;
pub const SECONDS: u32 = 0x1c;
// The join's popup (`civ3_ui::mp::mp_joining`): "Attempting to Connect to
// Multiplayer Game.", and the waiting popup's (`civ3_ui::mp::mp_waiting`):
// "Waiting for players.", "Waiting on Player #%d (%s)." and its button's
// "Drop Player".
pub const CONNECTING_TO_GAME: u32 = 0x18;
pub const WAITING_FOR_PLAYERS: u32 = 0x20;
pub const WAITING_ON_PLAYER: u32 = 0x24;
pub const DROP_PLAYER: u32 = 0x28;
// The lobby's (`civ3_ui::mp::mp_lobby`): "Direct IP", the default nick
// "Player" and a hosted session's name after the nick, "'s_Game".
pub const DIRECT_IP: u32 = 0x30;
pub const PLAYER_WORD: u32 = 0x5c;
pub const S_GAME: u32 = 0x94;
// The governor's check box: "Default Setting for New Cities".
pub const DEFAULT_SETTING_FOR_NEW_CITIES: u32 = 0xab8;

// The replay screen's (`civ3_ui::screens::replay_screen`): its buttons'
// tips, its title ("SUMMARY REPLAY"), its date ("Current Date:"), the
// headings of its histograph's picker ("View Histograph by") and of its
// check box ("Show event location"), the picker's measures ("Culture" is
// culture's) and the Exit button's tip.
/// "Rewind"
pub const REPLAY_REWIND: u32 = 0x268;
/// "Back One Turn"
pub const REPLAY_BACK: u32 = 0x26c;
/// "Stop"
pub const REPLAY_STOP: u32 = 0x270;
/// "Play"
pub const REPLAY_PLAY: u32 = 0x274;
/// "Forward One Turn"
pub const REPLAY_FORWARD: u32 = 0x278;
/// "SUMMARY REPLAY"
pub const REPLAY_TITLE: u32 = 0x2e4;
/// "Current Date:"
pub const REPLAY_DATE: u32 = 0x2e8;
/// "View Histograph by"
pub const REPLAY_HISTOGRAPH_BY: u32 = 0x2dc;
/// "Show event location"
pub const REPLAY_SHOW_LOCATION: u32 = 0x2c8;
/// "Power"
pub const POWER: u32 = 0x744;
/// "Score"
pub const SCORE: u32 = 0x748;
/// "Victory Points"
pub const VICTORY_POINTS: u32 = 0x74c;
/// "Exit"
pub const EXIT_WORD: u32 = 0x6f0;
// The replay's events' rows, by the log's kinds (`crate::replay`'s
// Replay::Kind): "$CITY0 founded in $DATE1" and the others of a city and a
// wonder; a king killed; a princess captured, picked up and rescued; a
// victory point location secured and lost; a great leader; a golden age.
/// "$WONDER0 created in $DATE1"
pub const REPLAY_WONDER: u32 = 0x2cc;
/// "$CITY0 captured in $DATE1"
pub const REPLAY_CAPTURED: u32 = 0x2d0;
/// "$CITY0 destroyed in $DATE1"
pub const REPLAY_DESTROYED: u32 = 0x2d4;
/// "$CITY0 founded in $DATE1"
pub const REPLAY_FOUNDED: u32 = 0x2d8;
pub const REPLAY_KING_KILLED: u32 = 0xc80;
pub const REPLAY_PRINCESS_CAPTURED: u32 = 0xc84;
pub const REPLAY_PRINCESS_RESCUED: u32 = 0xc88;
pub const REPLAY_PRINCESS_PICKED_UP: u32 = 0xc8c;
pub const REPLAY_LOCATION_SECURED: u32 = 0xc90;
pub const REPLAY_LOCATION_LOST: u32 = 0xc94;
pub const REPLAY_GREAT_LEADER: u32 = 0xc98;
pub const REPLAY_GOLDEN_AGE: u32 = 0xc9c;

// The Historical Ranking's title ("HISTORICAL RANKING"), its heading
// ("History will remember you as:") and its 14 titles, "the Worthless" to
// "the Magnificent", a bulb each (`civ3_ui::screens::rank_view`).
pub const RANK_VIEW_TITLE: u32 = 0x950;
pub const RANK_VIEW_HEADING: u32 = 0x954;
pub const RANK_TITLES: u32 = 0x958;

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
pub const REMARKS_LOSING_ALLIANCE: u32 = 0x990;
pub const REMARKS_WINNING_ALLIANCE: u32 = 0x9a4;
pub const REMARKS_DEFEAT: u32 = 0x9b8;
pub const REMARKS_RETIREMENT: u32 = 0x9e0;
pub const REMARKS_BEATEN: u32 = 0xa08;
pub const REMARKS_PEACEFUL_VICTORY: u32 = 0xa30;
pub const REMARKS_ELIMINATED: u32 = 0xa58;
pub const REMARKS_NEVER_MET: u32 = 0xa68;
pub const REMARK_NEEDED_NO_ALLIES: u32 = 0xa70;
pub const REMARK_ASSIMILATED: u32 = 0xa74;
pub const REMARKS_SPACE_RACE: u32 = 0xa78;
pub const REMARKS_DOMINATION: u32 = 0xa80;
pub const REMARK_KILLED_OFF: u32 = 0xa88;
pub const REMARK_TOGETHER: u32 = 0xa8c;
pub const REMARKS_RETIRED_KILLER: u32 = 0xaa8;
pub const REMARKS_RETIRED_SURVIVOR: u32 = 0xab0;
