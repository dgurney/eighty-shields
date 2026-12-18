//! City and player culture accumulation and border expansion.

use civ3_base::literals::source::{FLOAT_100, FLOAT_HALF};
use civ3_base::x86::ftol;
use civ3_engine::graphics::snippets::text_param_string;

use crate::biq::building::Building;
use crate::city::city_queries::building_entry;
use crate::city::{City, CityRef};
use crate::interface::{Popup, PopupKind};
use crate::map::Civ3World;
use crate::net::multiplayer::is_multiplayer;
use crate::player::player_names::leader_title;
use crate::player::{Culture, Leader};
use crate::source_literals::FLOAT_0_51;
use crate::state::{Cx, GameState, player, scenario};

const STR_CULTURE_BORDER: &[u8] = b"CULTUREBORDER";
const STR_CULTURE_BORDER_OVER: &[u8] = b"CULTUREBORDEROVER";
const STR_CULTURE_BORDER_VERBOSE: &[u8] = b"CULTUREBORDERVERBOSE";

const CATASTROPHIC: i32 = 4;

fn points(gs: &mut GameState, city: CityRef, building_id: i32) -> i32 {
	let owner = i32::from(gs.cities[city].owner);
	Culture::adjusted_building_culture_value(gs, owner, building_id, city)
}

fn earns(gs: &mut GameState, city: CityRef, building_id: i32) -> bool {
	if !City::has_improvement(gs, city, building_id, true) {
		return false;
	}
	!City::improvement_obsolete(gs, city, building_id)
		|| scenario::building(gs, building_id).characteristics & Building::WONDER != 0
}

fn add_income(gs: &mut GameState, city: CityRef) {
	gs.cities[city].culture_income = 0;
	for building_id in 0..gs.scenario.building_count {
		if earns(gs, city, building_id) {
			let income = gs.cities[city].culture_income;
			let earned = points(gs, city, building_id);
			gs.cities[city].culture_income = (earned + income).max(0);
		}
	}
}

impl City {
	/// The culture its buildings earn it a turn.
	pub fn recompute_culture(gs: &mut GameState, city: CityRef) {
		add_income(gs, city);
	}

	/// That income, then, but for a government of no culture or a xenophobic
	/// one's city of too few of its race, the culture of its buildings and
	/// its owner's in it gathered, and its cultural level recomputed.
	///
	/// A city without its buildings' entries gathers none in them, where
	/// the original writes through their null.
	pub fn culture_upkeep(cx: &mut Cx<'_>, city: CityRef) {
		let gs = &mut *cx.gs;
		add_income(gs, city);
		let owner = i32::from(gs.cities[city].owner);
		let gov = scenario::government(gs, player(gs, owner as u32).government);
		if gov.corruption == CATASTROPHIC {
			return;
		}
		if gov.xenophobic != 0 {
			let race = player(gs, owner as u32).race;
			let natives = City::count_citizens_of_race(gs, city, race);
			let citizens = City::citizen_count(gs, city);
			if citizens > 0 {
				let share = f64::from(natives) / f64::from(citizens);
				if share < f64::from(FLOAT_0_51) {
					return;
				}
			}
		}
		for building_id in 0..gs.scenario.building_count {
			if earns(gs, city, building_id) {
				let culture = building_entry(gs, city, building_id).map_or(0, |e| e.culture);
				let earned = points(gs, city, building_id);
				if let Some(e) = building_entry_mut(gs, city, building_id) {
					e.culture = earned + culture;
				}
			}
		}
		let city_data = &mut gs.cities[city];
		let own = usize::from(city_data.owner);
		city_data.culture[own] = (city_data.culture[own] + city_data.culture_income).max(0);
		City::recompute_borders(cx, city, false, false, false);
	}

	/// Its cultural level from its owner's culture in it (0x004b0c60): the
	/// first of the six whose culture, a power of the border factor, it has
	/// not; the borders recomputed and the map refreshed unless asked to keep
	/// them, its citizens put to work anew below the third level, and the
	/// screen's player told (the popup the first time) of a level its city
	/// gained or lost.
	pub fn recompute_borders(
		cx: &mut Cx<'_>,
		city: CityRef,
		force: bool,
		quiet: bool,
		keep_borders: bool,
	) {
		let mut popup = Popup::new(cx, PopupKind::Shared);
		cultural_level(cx, &mut popup, city, force, quiet, keep_borders);
		popup.release(cx);
	}
}

/// The body of recompute_borders, with its game popup.
fn cultural_level(
	cx: &mut Cx<'_>,
	popup: &mut Popup,
	city: CityRef,
	force: bool,
	quiet: bool,
	keep_borders: bool,
) {
	const BORDERS_TOLD: u32 = 8;
	const MOST_LEVELS: i32 = 6;
	let factor = cx.gs.scenario.rules.border_factor;
	let mut level = 1;
	let mut needed = factor;
	while level < MOST_LEVELS {
		let city_data = &cx.gs.cities[city];
		if city_data.culture[usize::from(city_data.owner)] < needed {
			break;
		}
		level += 1;
		needed = (needed as u32).wrapping_mul(factor as u32) as i32;
	}
	let old = cx.gs.cities[city].culture_level;
	if !force && level == old {
		return;
	}
	cx.gs.cities[city].culture_level = level;
	let x = i32::from(cx.gs.cities[city].x);
	let y = i32::from(cx.gs.cities[city].y);
	if !keep_borders {
		Civ3World::do_city_territory(cx);
		cx.ui.refresh_map(cx.gs, cx.es, x, y, level);
	}
	if old <= 2 && level <= 2 {
		City::ai_employ_citizens(cx.gs, city, true);
	}
	let screen = cx.ui.screen_player();
	let owner = i32::from(cx.gs.cities[city].owner);
	if !force && !quiet && owner == screen {
		if level > old {
			let flags = player(cx.gs, screen as u32).flags;
			if flags & BORDERS_TOLD != 0 || is_multiplayer(cx.gs) {
				cx.ui.map_message(cx.gs, cx.es, x, y, STR_CULTURE_BORDER, 1);
			} else {
				let government = player(cx.gs, owner as u32).government;
				let gender = Leader::leader_gender(cx.gs, owner);
				let title = leader_title(cx, government, gender).to_vec();
				text_param_string(cx.es, 0, &title, -1, -1);
				let name = cx.gs.cities[city].name.view().to_vec();
				text_param_string(cx.es, 1, &name, -1, -1);
				let networked = if is_multiplayer(cx.gs) {
					Popup::NONBLOCKING
				} else {
					0
				};
				popup.text(cx, STR_CULTURE_BORDER_VERBOSE, -1, None, networked);
				popup.show(cx);
				cx.gs.players[screen as usize].flags |= BORDERS_TOLD;
			}
		} else {
			cx.ui
				.map_message(cx.gs, cx.es, x, y, STR_CULTURE_BORDER_OVER, 1);
		}
	}
	let reach = level.max(old);
	if cx.ui.tile_on_screen(cx.gs, x, y, -reach, -reach) {
		cx.ui.redraw_map();
	}
}

/// The city's entry of improvement b to write, none where it has none.
fn building_entry_mut(
	gs: &mut GameState,
	city: CityRef,
	building_id: i32,
) -> Option<&mut crate::city::BuildingEntry> {
	gs.cities[city]
		.buildings
		.entries
		.as_mut()?
		.get_mut(building_id as u32 as usize)
}

impl Culture {
	/// The turn's culture of its owner: none under a government of
	/// catastrophic corruption; else its cities' income of the turn, never
	/// below none, added to the total, never below none, and the total's
	/// level.
	pub fn culture_upkeep(gs: &mut GameState, player: i32) {
		let p = gs.players[player as u32 as usize].culture.owner;
		let gov = crate::state::player(gs, p as u32).government;
		if scenario::government(gs, gov).corruption == CATASTROPHIC {
			return;
		}
		let per_turn: i32 = (0..=gs.city_list.last)
			.filter_map(|i| crate::state::find_city(gs, i))
			.filter(|&city| i32::from(gs.cities[city].owner) == p)
			.map(|city| gs.cities[city].culture_income)
			.sum();
		let culture = &mut gs.players[player as u32 as usize].culture;
		culture.per_turn = per_turn.max(0);
		culture.total = (culture.total + culture.per_turn).max(0);
		let total = culture.total;
		let level = gs.scenario.rules.culture_level(total);
		gs.players[player as u32 as usize].culture.level = level;
	}
}

/// The CULT record of one culture over another's (stdcall, its first
/// argument not read): the record whose ratio_percent the ratio in a
/// hundred reaches, the highest of them, else the lowest record.
pub fn opinion(gs: &GameState, mine: i32, theirs: i32) -> i32 {
	let pct = f64::from(mine) * f64::from(FLOAT_100) / f64::from(theirs) + f64::from(FLOAT_HALF);
	let ratio = ftol(pct);
	let scenario = &gs.scenario;
	let ratio_of = |i: i32| scenario::record(scenario.cultures.as_deref(), i).ratio_percent;
	let mut best = None;
	for i in 0..scenario.culture_count {
		let r = ratio_of(i);
		if ratio >= r && best.is_none_or(|best| r > ratio_of(best)) {
			best = Some(i);
		}
	}
	best.unwrap_or(match scenario.lowest_culture_ratio_index {
		-1 => 0,
		lowest => lowest,
	})
}
