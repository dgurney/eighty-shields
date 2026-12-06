//! City and player culture accumulation and border expansion.

use civ3_base::literals::source::{float_100, float_half};
use civ3_base::string;
use civ3_base::x86::ftol;
use civ3_engine::graphics::snippets::text_param_string;

use crate::biq::building::Building;
use crate::city::city_queries::building_entry;
use crate::city::{City, CityRef};
use crate::interface::{Popup, PopupKind};
use crate::map::Map;
use crate::net::multiplayer::is_multiplayer;
use crate::player::player_names::leader_title;
use crate::player::{Culture, Player};
use crate::source_literals::float_0_51;
use crate::state::{Cx, GameState, player, scenario};

string!(str_culture_border = b"CULTUREBORDER");
string!(str_culture_border_over = b"CULTUREBORDEROVER");
string!(str_culture_border_verbose = b"CULTUREBORDERVERBOSE");

const catastrophic: i32 = 4;

fn points(gs: &mut GameState, city: CityRef, b: i32) -> i32 {
	let owner = i32::from(gs.cities[city].owner);
	Culture::building_points(gs, owner, b, city)
}

fn earns(gs: &mut GameState, city: CityRef, b: i32) -> bool {
	if !City::has_improvement(gs, city, b, true) {
		return false;
	}
	!City::improvement_obsolete(gs, city, b)
		|| scenario::building(gs, b).characteristics & Building::wonder != 0
}

fn add_income(gs: &mut GameState, city: CityRef) {
	gs.cities[city].culture_income = 0;
	let mut b = 0;
	while b < gs.scenario.building_count {
		if earns(gs, city, b) {
			let income = gs.cities[city].culture_income;
			let earned = points(gs, city, b);
			gs.cities[city].culture_income = (earned + income).max(0);
		}
		b += 1;
	}
}

impl City {
	/// The culture its buildings earn it a turn.
	pub fn recompute_culture_income(gs: &mut GameState, city: CityRef) {
		add_income(gs, city);
	}

	/// That income, then, but for a government of no culture or a xenophobic
	/// one's city of too few of its race, the culture of its buildings and
	/// its owner's in it gathered, and its cultural level recomputed.
	///
	/// A city without its buildings' entries gathers none in them, where
	/// the original writes through their null.
	pub fn update_culture(cx: &mut Cx<'_>, city: CityRef) {
		let gs = &mut *cx.gs;
		add_income(gs, city);
		let owner = i32::from(gs.cities[city].owner);
		let gov = scenario::government(gs, player(gs, owner as u32).government);
		if gov.corruption == catastrophic {
			return;
		}
		if gov.xenophobic != 0 {
			let race = player(gs, owner as u32).race as u32;
			let natives = City::count_citizens_of_race(gs, city, race as i32);
			let citizens = City::citizen_count(gs, city);
			if citizens > 0 {
				let share = f64::from(natives) / f64::from(citizens);
				if share < f64::from(*float_0_51.get()) {
					return;
				}
			}
		}
		let mut b = 0;
		while b < gs.scenario.building_count {
			if earns(gs, city, b) {
				let culture = building_entry(gs, city, b).map_or(0, |e| e.culture);
				let earned = points(gs, city, b);
				if let Some(e) = building_entry_mut(gs, city, b) {
					e.culture = earned + culture;
				}
			}
			b += 1;
		}
		let c = &mut gs.cities[city];
		let own = usize::from(c.owner);
		c.culture[own] = (c.culture[own] + c.culture_income).max(0);
		City::recompute_cultural_level(cx, city, false, false, false);
	}

	/// Its cultural level from its owner's culture in it (0x004b0c60): the
	/// first of the six whose culture, a power of the border factor, it has
	/// not; the borders recomputed and the map refreshed unless asked to keep
	/// them, its citizens put to work anew below the third level, and the
	/// screen's player told (the popup the first time) of a level its city
	/// gained or lost.
	pub fn recompute_cultural_level(
		cx: &mut Cx<'_>,
		city: CityRef,
		force: bool,
		quiet: bool,
		keep_borders: bool,
	) {
		let mut popup = Popup::new(cx, PopupKind::shared);
		cultural_level(cx, &mut popup, city, force, quiet, keep_borders);
		popup.release(cx);
	}
}

/// The body of recompute_cultural_level, with its game popup.
fn cultural_level(
	cx: &mut Cx<'_>,
	popup: &mut Popup,
	city: CityRef,
	force: bool,
	quiet: bool,
	keep_borders: bool,
) {
	const none: u32 = 0xFFFF_FFFF;
	const borders_told: u32 = 8;
	const most_levels: i32 = 6;
	let factor = cx.gs.scenario.rules.border_factor;
	let mut level = 1;
	let mut needed = factor;
	while level < most_levels {
		let c = &cx.gs.cities[city];
		if c.culture[usize::from(c.owner)] < needed {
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
	let x = i32::from(cx.gs.cities[city].x) as u32;
	let y = i32::from(cx.gs.cities[city].y) as u32;
	if !keep_borders {
		Map::recompute_borders(cx);
		cx.ui.refresh_map(cx.gs, cx.es, x as i32, y as i32, level);
	}
	if old <= 2 && level <= 2 {
		City::assign_citizens(cx.gs, city, 1);
	}
	let screen = cx.ui.screen_player();
	let owner = i32::from(cx.gs.cities[city].owner);
	if !force && !quiet && owner == screen {
		if level > old {
			let flags = player(cx.gs, screen as u32).flags;
			if flags & borders_told != 0 || is_multiplayer(cx.gs) {
				cx.ui.map_message(
					cx.gs,
					cx.es,
					x as i32,
					y as i32,
					str_culture_border.get(),
					1,
				);
			} else {
				let government = player(cx.gs, owner as u32).government;
				let gender = Player::leader_gender(cx.gs, owner);
				let title = leader_title(cx, government, gender).to_vec();
				text_param_string(cx.es, 0, &title, none as i32, none as i32);
				let name = cx.gs.cities[city].name.view().to_vec();
				text_param_string(cx.es, 1, &name, none as i32, none as i32);
				let networked = if is_multiplayer(cx.gs) {
					Popup::not_now
				} else {
					0
				};
				popup.text(cx, str_culture_border_verbose.get(), -1, None, networked);
				popup.show(cx);
				cx.gs.players[screen as usize].flags |= borders_told;
			}
		} else {
			cx.ui.map_message(
				cx.gs,
				cx.es,
				x as i32,
				y as i32,
				str_culture_border_over.get(),
				1,
			);
		}
	}
	let reach = if level > old { level } else { old };
	if cx
		.ui
		.tile_on_screen(cx.gs, x as i32, y as i32, -reach, -reach)
	{
		cx.ui.redraw_map();
	}
}

/// The city's entry of improvement b to write, none where it has none.
fn building_entry_mut(
	gs: &mut GameState,
	city: CityRef,
	b: i32,
) -> Option<&mut crate::city::BuildingEntry> {
	gs.cities[city]
		.buildings
		.entries
		.as_mut()?
		.get_mut(b as u32 as usize)
}

impl Culture {
	/// The turn's culture of its owner: none under a government of
	/// catastrophic corruption; else its cities' income of the turn, never
	/// below none, added to the total, never below none, and the total's
	/// level.
	pub fn add_turn(gs: &mut GameState, player: i32) {
		let p = gs.players[player as u32 as usize].culture.owner;
		let gov = crate::state::player(gs, p as u32).government;
		if scenario::government(gs, gov).corruption == catastrophic {
			return;
		}
		let mut per_turn = 0;
		let mut i = 0;
		while i <= gs.city_list.last {
			if let Some(city) = crate::state::find_city(gs, i)
				&& i32::from(gs.cities[city].owner) == p
			{
				per_turn += gs.cities[city].culture_income;
			}
			i += 1;
		}
		let level_of = |gs: &GameState, total: i32| gs.scenario.rules.culture_level(total);
		let culture = &mut gs.players[player as u32 as usize].culture;
		culture.per_turn = per_turn.max(0);
		let total = culture.total + culture.per_turn;
		culture.total = if total < 0 { 0 } else { total };
		let total = culture.total;
		let level = level_of(gs, total);
		gs.players[player as u32 as usize].culture.level = level;
	}
}

/// The CULT record of one culture over another's (stdcall, its first
/// argument not read): the record whose ratio_percent the ratio in a
/// hundred reaches, the highest of them, else the lowest record.
pub fn opinion(gs: &mut GameState, unused: u32, mine: i32, theirs: i32) -> i32 {
	let pct = f64::from(mine) * f64::from(*float_100.get()) / f64::from(theirs)
		+ f64::from(*float_half.get());
	let ratio = ftol(pct);
	let s = &gs.scenario;
	let mut best = -1;
	for i in 0..s.culture_count {
		let r = scenario::record(&s.cultures, i).ratio_percent;
		if best != -1 && r <= scenario::record(&s.cultures, best).ratio_percent {
			continue;
		}
		if ratio >= r {
			best = i;
		}
	}
	if best != -1 {
		return best;
	}
	best = s.lowest_culture_ratio_index;
	if best == -1 { 0 } else { best }
}
