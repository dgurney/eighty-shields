//! What the victory status screen's files share
//! (`screens::victory_status*`, `screens::histograph`): its labels, the
//! civilizations it shows, the alliances' entries of its counts, and its
//! texts' helpers.

use civ3_engine::regions::WindowId;
use civ3_game::game::Game;
use civ3_game::net::multiplayer::is_multiplayer;

use crate::state::UiCx;
use crate::victory_status::HistographView;

/// Text\labels.txt's #LABELS that the screen shows, by their byte offset in
/// the labels' table.
pub mod label {
	/// "Culture", a page
	pub const CULTURE: u32 = 0x648;
	/// "BC", "AD", after the graph's years
	pub const BC: u32 = 0x4a8;
	pub const AD: u32 = 0x4ac;
	/// "Exit", the close button's tooltip
	pub const EXIT: u32 = 0x6f0;
	/// "HISTOGRAPH"
	pub const HISTOGRAPH: u32 = 0x730;
	/// "SCORE"
	pub const HISTOGRAPH_SCORE: u32 = 0x734;
	/// "Show", before the pages' picker
	pub const SHOW: u32 = 0x740;
	/// "Power", a page
	pub const POWER: u32 = 0x744;
	/// "Score", a page
	pub const SCORE: u32 = 0x748;
	/// "Victory Points", a page in their games
	pub const VICTORY_POINTS: u32 = 0x74c;
	/// "Victory Status", the first page
	pub const VICTORY_STATUS: u32 = 0x750;
	// The side of the score's pages, from "Summary:" to "World Ranking:",
	// and of the victory points' (the labels after them).
	/// "Current Turn:"
	pub const CURRENT_TURN_SCORE: u32 = 0x760;
	/// "Your Score:"
	pub const YOUR_SCORE: u32 = 0x764;
	pub const SUMMARY: u32 = 0x768;
	pub const HAPPY: u32 = 0x76c;
	pub const CONTENT: u32 = 0x770;
	pub const TERRITORY: u32 = 0x774;
	pub const FUTURE_TECHS: u32 = 0x778;
	pub const RANKING: u32 = 0x780;
	// "Points by Location:" to "Points by Conquest:", then the screen
	// player's and the world's: the victory points' page.
	pub const BY_LOCATION: u32 = 0x784;
	pub const BY_CAPTURE: u32 = 0x788;
	pub const BY_WONDER: u32 = 0x78c;
	pub const BY_ADVANCE: u32 = 0x790;
	pub const BY_KILL: u32 = 0x794;
	pub const BY_CONQUEST: u32 = 0x798;
	pub const YOUR_POINTS: u32 = 0x79c;
	pub const WORLD_POINTS: u32 = 0x7a0;
	// What each page's value is: power, culture, the averaged score and
	// this turn's.
	pub const ABOUT_POWER: u32 = 0x7a4;
	pub const ABOUT_CULTURE: u32 = 0x7a8;
	pub const ABOUT_SCORE: u32 = 0x7ac;
	pub const ABOUT_TURN_SCORE: u32 = 0x7b0;
	// The first page's title, header and columns, then each victory's
	// rows, from "CIV III: CONQUESTS -- VICTORY STATUS SCREEN" to "Kings
	// left:".
	pub const TITLE: u32 = 0xcd0;
	pub const CONDITION: u32 = 0xcd4;
	pub const TO_WIN: u32 = 0xcd8;
	pub const RIVALS: u32 = 0xcdc;
	pub const TOP_RIVAL: u32 = 0xce0;
	pub const DOMINATION: u32 = 0xce4;
	pub const WORLD_POPULATION: u32 = 0xce8;
	pub const OWN_POPULATION: u32 = 0xcec;
	pub const WORLD_AREA: u32 = 0xcf0;
	pub const OWN_AREA: u32 = 0xcf4;
	pub const CULTURAL: u32 = 0xcf8;
	pub const ONE_CITY: u32 = 0xcfc;
	pub const ENTIRE_CIVILIZATION: u32 = 0xd00;
	pub const SCORE_ROW: u32 = 0xd04;
	pub const TIE_BREAKER: u32 = 0xd08;
	pub const CURRENT_SCORE: u32 = 0xd0c;
	pub const POINTS_ROW: u32 = 0xd10;
	pub const LIMIT: u32 = 0xd14;
	pub const CURRENT_POINTS: u32 = 0xd18;
	pub const SPACE_RACE: u32 = 0xd1c;
	pub const PARTS_BUILT: u32 = 0xd20;
	pub const DIPLOMATIC: u32 = 0xd24;
	pub const ELECTED: u32 = 0xd28;
	pub const UNITED_NATIONS_BUILT_BY: u32 = 0xd2c;
	pub const NO_ONE: u32 = 0xd30;
	pub const CONQUEST: u32 = 0xd34;
	pub const ELIMINATE: u32 = 0xd38;
	pub const RIVALS_ALIVE: u32 = 0xd3c;
	pub const TIME_LIMITS: u32 = 0xd40;
	pub const WONDER: u32 = 0xd44;
	pub const TOTAL_TO_BUILD: u32 = 0xd48;
	pub const WONDERS_BUILT: u32 = 0xd4c;
	pub const BUILT_BY_RIVALS: u32 = 0xd50;
	pub const TURNS: u32 = 0xd54;
	pub const TURNS_IN_GAME: u32 = 0xd58;
	pub const CURRENT_TURN: u32 = 0xd5c;
	pub const INSTANT_ELIMINATION: u32 = 0xd60;
	pub const ELIMINATION: u32 = 0xd64;
	pub const LOSE_CITIES: u32 = 0xd68;
	pub const CITIES_LOST: u32 = 0xd6c;
	pub const REGICIDE: u32 = 0xd70;
	pub const LOSE_ONE_KING: u32 = 0xd74;
	pub const LOSE_ALL_KINGS: u32 = 0xd78;
	pub const KINGS_LEFT: u32 = 0xd7c;
}

// Game::flags: the victories and losses the game has, as the setup's rules
// give them (`civ3_game::victory`'s).
pub const ALLOWS_DOMINATION: u32 = 0x1;
pub const ALLOWS_SPACE_RACE: u32 = 0x2;
pub const ALLOWS_DIPLOMATIC: u32 = 0x4;
pub const ALLOWS_CONQUEST: u32 = 0x8;
pub const ALLOWS_CULTURE: u32 = 0x10;
pub const ALLOWS_WONDERS: u32 = 0x10000;
/// The losses: of cities (elimination), of the kings (regicide, and all of
/// them for 0x1000), any of them headed by "INSTANT ELIMINATION".
pub const ELIMINATION_GAMES: u32 = 0x400;
pub const REGICIDE_GAMES: u32 = 0x1800;
pub const ALL_KINGS_GAMES: u32 = 0x1000;
pub const INSTANT_LOSSES: u32 = 0x1c00;
/// The games of victory points (the score's histograph page is theirs),
/// and their points of the victory locations and of captured units.
pub const POINT_GAMES: u32 = 0x26000;
pub const LOCATION_POINTS: u32 = 0x2000;
pub const CAPTURE_POINTS: u32 = 0x24000;
/// The wonder flag of the United Nations, whose builder the diplomatic row
/// names.
pub const UNITED_NATIONS: u32 = 0x2000;
// Game::victory_conditions, the setup's victory conditions: the cities a player
// may lose, the culture of a city's victory, the domination's percentages
// of the land and of the population.
pub const CITIES_TO_LOSE: usize = 0;
pub const CITY_CULTURE_TO_WIN: usize = 1;
pub const DOMINATION_LAND: usize = 3;
pub const DOMINATION_POPULATION: usize = 4;
/// The terrain type of a lake, which the domination counts as land.
pub const LAKE: i32 = 0xb;
/// The entries of the counts: the players' 32, then an alliance's at 32
/// and its number (1 to 4), 37 in all.
pub const ALLIANCE_BASE: usize = 32;
pub const ENTRY_COUNT: usize = 37;
/// The debug bit that shows every civilization outside a network game.
pub const DEBUG_SEE_ALL: u32 = 4;

/// Whether the scenario's alliances win together (its alliances, and their
/// victory's kind not 0).
pub fn alliances_win(cx: &UiCx<'_>) -> bool {
	let setup = &cx.gs.scenario.game_setup;
	setup.has_alliances() && setup.alliance_victory_type != 0
}

pub fn alliance_of(cx: &UiCx<'_>, race: i32) -> i32 {
	cx.gs.scenario.game_setup.civ_alliance(race)
}

/// An alliance's name (the scenario's GAME record's).
pub fn alliance_name(cx: &UiCx<'_>, alliance: i32) -> Vec<u8> {
	cx.gs.scenario.game_setup.alliance_names[alliance as usize]
		.view()
		.to_vec()
}

/// Whether the screen shows the player: all of them where the debug bit is
/// set outside a network game (the original's inlined game_has_debug_bit,
/// which asks is_multiplayer again and clears the network's bits), or once
/// the game is over, else the screen's player and those it has met.
pub fn shown(cx: &mut UiCx<'_>, id: WindowId, player: i32) -> bool {
	if !is_multiplayer(cx.gs) && Game::has_debug_bit(cx.gs, DEBUG_SEE_ALL) {
		return true;
	}
	let sp = cx.ui.screen_player();
	cx.ui.windows.part::<HistographView>(id).game_over != 0
		|| player == sp
		|| cx.gs.players[sp as usize].contact[player as usize] & 1 != 0
}

/// A label's text, as the text buffer's check_ptr gives it (the buffer's
/// own, or none).
pub fn label_text(cx: &UiCx<'_>, offset: u32) -> Option<Vec<u8>> {
	civ3_game::state::labels::get(cx.gs, cx.es, offset).map(<[u8]>::to_vec)
}
