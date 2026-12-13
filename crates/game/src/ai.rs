pub mod ai_air;
pub mod ai_city_sites;
pub mod ai_city_slots;
pub mod ai_city_turn;
pub mod ai_diplomacy;
pub mod ai_movement;
pub mod ai_naval;
pub mod ai_offers;
pub mod ai_player;
pub mod ai_production;
pub mod ai_units;
pub mod ai_workers;
pub mod player_ai;

use civ3_base::x86::divide_error;

use crate::map::Civ3World;

/// The place of the map's `i`th tile, as the AI's searches of the whole map
/// visit them: two columns to an index, the odd rows a column on. A map less
/// than two tiles wide faults as the original's division does; `function`
/// names the search.
pub(crate) fn map_tile_xy(map: &Civ3World, i: i32, function: &str) -> (i32, i32) {
	let half = map.width >> 1;
	if half == 0 {
		divide_error(function);
	}
	let y = i / half;
	(i % half * 2 + (y & 1), y)
}
