//! What the victory status screen's files share
//! (`screens::victory_status*`, `screens::histograph`): its labels, the
//! civilizations it shows, the alliances' entries of its counts, and its
//! texts' helpers.

use civ3_engine::regions::WindowId;
use civ3_game::game::Game;
use civ3_game::net::multiplayer::is_multiplayer;

use crate::state::UiCx;
use crate::victory_status::VictoryStatus;

/// Text\labels.txt's #LABELS that the screen shows, by their byte offset in
/// the labels' table.
pub mod label {
	/// "Culture", a page
	pub const culture: u32 = 0x648;
	/// "BC", "AD", after the graph's years
	pub const bc: u32 = 0x4a8;
	pub const ad: u32 = 0x4ac;
	/// "Exit", the close button's tooltip
	pub const exit: u32 = 0x6f0;
	/// "HISTOGRAPH"
	pub const histograph: u32 = 0x730;
	/// "SCORE"
	pub const histograph_score: u32 = 0x734;
	/// "Show", before the pages' picker
	pub const show: u32 = 0x740;
	/// "Power", a page
	pub const power: u32 = 0x744;
	/// "Score", a page
	pub const score: u32 = 0x748;
	/// "Victory Points", a page in their games
	pub const victory_points: u32 = 0x74c;
	/// "Victory Status", the first page
	pub const victory_status: u32 = 0x750;
	// The side of the score's pages, from "Summary:" to "World Ranking:",
	// and of the victory points' (the labels after them).
	/// "Current Turn:"
	pub const current_turn_score: u32 = 0x760;
	/// "Your Score:"
	pub const your_score: u32 = 0x764;
	pub const summary: u32 = 0x768;
	pub const happy: u32 = 0x76c;
	pub const content: u32 = 0x770;
	pub const territory: u32 = 0x774;
	pub const future_techs: u32 = 0x778;
	pub const ranking: u32 = 0x780;
	// "Points by Location:" to "Points by Conquest:", then the screen
	// player's and the world's: the victory points' page.
	pub const by_location: u32 = 0x784;
	pub const by_capture: u32 = 0x788;
	pub const by_wonder: u32 = 0x78c;
	pub const by_advance: u32 = 0x790;
	pub const by_kill: u32 = 0x794;
	pub const by_conquest: u32 = 0x798;
	pub const your_points: u32 = 0x79c;
	pub const world_points: u32 = 0x7a0;
	// What each page's value is: power, culture, the averaged score and
	// this turn's.
	pub const about_power: u32 = 0x7a4;
	pub const about_culture: u32 = 0x7a8;
	pub const about_score: u32 = 0x7ac;
	pub const about_turn_score: u32 = 0x7b0;
	// The first page's title, header and columns, then each victory's
	// rows, from "CIV III: CONQUESTS -- VICTORY STATUS SCREEN" to "Kings
	// left:".
	pub const title: u32 = 0xcd0;
	pub const condition: u32 = 0xcd4;
	pub const to_win: u32 = 0xcd8;
	pub const rivals: u32 = 0xcdc;
	pub const top_rival: u32 = 0xce0;
	pub const domination: u32 = 0xce4;
	pub const world_population: u32 = 0xce8;
	pub const own_population: u32 = 0xcec;
	pub const world_area: u32 = 0xcf0;
	pub const own_area: u32 = 0xcf4;
	pub const cultural: u32 = 0xcf8;
	pub const one_city: u32 = 0xcfc;
	pub const entire_civilization: u32 = 0xd00;
	pub const score_row: u32 = 0xd04;
	pub const tie_breaker: u32 = 0xd08;
	pub const current_score: u32 = 0xd0c;
	pub const points_row: u32 = 0xd10;
	pub const limit: u32 = 0xd14;
	pub const current_points: u32 = 0xd18;
	pub const space_race: u32 = 0xd1c;
	pub const parts_built: u32 = 0xd20;
	pub const diplomatic: u32 = 0xd24;
	pub const elected: u32 = 0xd28;
	pub const united_nations_built_by: u32 = 0xd2c;
	pub const no_one: u32 = 0xd30;
	pub const conquest: u32 = 0xd34;
	pub const eliminate: u32 = 0xd38;
	pub const rivals_alive: u32 = 0xd3c;
	pub const time_limits: u32 = 0xd40;
	pub const wonder: u32 = 0xd44;
	pub const total_to_build: u32 = 0xd48;
	pub const wonders_built: u32 = 0xd4c;
	pub const built_by_rivals: u32 = 0xd50;
	pub const turns: u32 = 0xd54;
	pub const turns_in_game: u32 = 0xd58;
	pub const current_turn: u32 = 0xd5c;
	pub const instant_elimination: u32 = 0xd60;
	pub const elimination: u32 = 0xd64;
	pub const lose_cities: u32 = 0xd68;
	pub const cities_lost: u32 = 0xd6c;
	pub const regicide: u32 = 0xd70;
	pub const lose_one_king: u32 = 0xd74;
	pub const lose_all_kings: u32 = 0xd78;
	pub const kings_left: u32 = 0xd7c;
}

// Game::flags: the victories and losses the game has, as the setup's rules
// give them (`civ3_game::victory`'s).
pub const allows_domination: u32 = 0x1;
pub const allows_space_race: u32 = 0x2;
pub const allows_diplomatic: u32 = 0x4;
pub const allows_conquest: u32 = 0x8;
pub const allows_culture: u32 = 0x10;
pub const allows_wonders: u32 = 0x10000;
/// The losses: of cities (elimination), of the kings (regicide, and all of
/// them for 0x1000), any of them headed by "INSTANT ELIMINATION".
pub const elimination_games: u32 = 0x400;
pub const regicide_games: u32 = 0x1800;
pub const all_kings_games: u32 = 0x1000;
pub const instant_losses: u32 = 0x1c00;
/// The games of victory points (the score's histograph page is theirs),
/// and their points of the victory locations and of captured units.
pub const point_games: u32 = 0x26000;
pub const location_points: u32 = 0x2000;
pub const capture_points: u32 = 0x24000;
/// The wonder flag of the United Nations, whose builder the diplomatic row
/// names.
pub const united_nations: u32 = 0x2000;
// Game::unknown_340, the setup's victory conditions: the cities a player
// may lose, the culture of a city's victory, the domination's percentages
// of the land and of the population.
pub const cities_to_lose: usize = 0;
pub const city_culture_to_win: usize = 1;
pub const domination_land: usize = 3;
pub const domination_population: usize = 4;
/// The terrain type of a lake, which the domination counts as land.
pub const lake: i32 = 0xb;
/// The entries of the counts: the players' 32, then an alliance's at 32
/// and its number (1 to 4), 37 in all.
pub const alliance_base: usize = 32;
pub const entry_count: usize = 37;
/// The debug bit that shows every civilization outside a network game.
pub const debug_see_all: u32 = 4;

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
pub fn shown(cx: &mut UiCx<'_>, id: WindowId, p: i32) -> bool {
	if !is_multiplayer(cx.gs) && Game::has_debug_bit(cx.gs, debug_see_all) {
		return true;
	}
	let sp = cx.ui.screen_player();
	cx.ui.windows.part::<VictoryStatus>(id).game_over != 0
		|| p == sp
		|| cx.gs.players[sp as usize].contact[p as usize] & 1 != 0
}

/// A label's text, as the text buffer's check_ptr gives it (the buffer's
/// own, or none).
pub fn label_text(cx: &UiCx<'_>, offset: u32) -> Option<Vec<u8>> {
	civ3_game::state::labels::get(cx.gs, cx.es, offset).map(<[u8]>::to_vec)
}
