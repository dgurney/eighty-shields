//! A city's production and growth: the turns its order takes, changing its
//! order, completing a unit or a building, adding or removing an
//! improvement, and growing.
//!
//! Locals whose addresses the original passes (the order's type and id,
//! neighbor_offset's offsets, the date) are locals here. The text reader
//! and the Surface it constructs on its stack and destructs, which nothing
//! uses, touch nothing but themselves (a fresh surface's release has no
//! jgl surface, palette or link names to free, and a fresh reader's no
//! buffers), so they are left out, as are its exception frames, whose
//! handlers only unwinding runs.

use crate::game::Game;
use civ3_base::literals::source::STR_WONDERCHANGE;
use civ3_engine::graphics::snippets::{text_param_link, text_param_string};

use crate::audio_policy::update_build_music;
use crate::biq::building::{Building, civilopedia_kind};
use crate::biq::unit_type::UnitPrototype;
use crate::city::{City, CityRef, citizen_kind, entry_at};
use crate::game::GameDate;
use crate::interface::{NoticeAction, Popup, PopupEnd, PopupKind};
use crate::map::map::neighbor_offset;
use crate::net::multiplayer::is_multiplayer;
use crate::object_lifetimes::frame_place;
use crate::path_manager::PathManager;
use crate::player::Leader;
use crate::replay::ReplaySystem;
use crate::state::{Cx, GameState, find_city, map, player, scenario};
use crate::unit::Unit;

const STR_CITYPRODUCE: &[u8] = b"CITYPRODUCE";
const STR_MP_WONDER_COMPLETION: &[u8] = b"MP_WONDER_COMPLETION";
const STR_THEIR_SPACESHIP_PART: &[u8] = b"SUMMARY_THEIR_SPACESHIP_PART";
const STR_WONDERPRODUCE: &[u8] = b"WONDERPRODUCE";

const NONE: u32 = 0xFFFF_FFFF;
// The tiles of a city's area, neighbor_offset's first 21.
const AREA_TILES: i32 = 21;
// What an order is (City's order types).
const IMPROVEMENT: i32 = City::IMPROVEMENT;
const UNIT: i32 = City::UNIT;
// A player's counts of the improvements and units its cities build and the
// AI's weights of them, which an order adds to and takes from: one each,
// and 0x80 or 0x40 of a weight.
const ORDER_WEIGHT: i16 = 0x80;
const UNORDER_WEIGHT: i16 = 0x40;
const DONE_WEIGHT: i16 = 2;
// The largest city a city grows to.
const LARGEST_SIZE: i32 = 0xFF;
// The game's rules of a wonder's cost counting toward a score [guess].
const RULES_WONDER_SCORE: u32 = 0x26000;
// The replay's event of a wonder built.
const REPLAY_WONDER: u8 = 5;
// The text kind of a unit type's link.
const UNIT_LINK_KIND: i32 = 9;
// The mp object's pending message of a lost wonder [guess] (0x0074cfc4).
const MP_PENDING_LOST_WONDER: u32 = 0x10;
// The unit's state of going to a place (Unit::set_orders's).
const STATE_GO_TO: i32 = 0x10;
const AIR: i32 = UnitPrototype::AIR;
const MAX_EXPERIENCE: i32 = 3;

fn owner_of(gs: &GameState, city: CityRef) -> i32 {
	i32::from(gs.cities[city].owner)
}

fn building_name(gs: &GameState, building_id: i32) -> Vec<u8> {
	scenario::building(gs, building_id).name.view().to_vec()
}

fn city_name(gs: &GameState, city: CityRef) -> Vec<u8> {
	gs.cities[city].name.view().to_vec()
}

/// Whether a person plays the owner.
fn human(gs: &GameState, city: CityRef) -> bool {
	gs.game.human_players & (1u32 << (player(gs, owner_of(gs, city) as u32).id as u32 & 31)) != 0
}

fn on_screen_player(cx: &Cx<'_>, city: CityRef) -> bool {
	owner_of(cx.gs, city) == cx.ui.screen_player()
}

/// The order's type and id.
fn read_order(gs: &GameState, city: CityRef) -> (i32, i32) {
	let order = gs.cities[city].order;
	(order.r#type, order.id)
}

fn cost_now(gs: &mut GameState, city: CityRef) -> i32 {
	City::order_cost(gs, city)
}

/// The shields an order of the type costs its owner; `other` for one of no
/// type, which the original takes from an argument slot.
fn cost_of(gs: &mut GameState, city: CityRef, r#type: i32, id: i32, other: i32) -> i32 {
	let owner = owner_of(gs, city);
	match r#type {
		City::NOTHING => 0,
		IMPROVEMENT => Leader::improvement_cost(gs, owner, id, false),
		UNIT => Leader::unit_cost(gs, owner, id, false),
		_ => other,
	}
}

/// The shields the city keeps once an order is done: none where the order
/// now costs something, else what it costs (the original asks twice).
fn shields_left(gs: &mut GameState, city: CityRef) -> i32 {
	if cost_now(gs, city) > 0 {
		0
	} else {
		cost_now(gs, city)
	}
}

/// Whether a building turns shields into gold. A building past the
/// scenario's, an order's from an edited save, does not, where the original
/// reads past the records.
fn capitalization(gs: &GameState, building_id: i32) -> bool {
	gs.scenario
		.buildings
		.as_deref()
		.and_then(|r| r.get(building_id as u32 as usize))
		.is_some_and(|r| r.flags & Building::CAPITALIZATION != 0)
}

/// Whether the screen's player has the bit of the tile's bits, for a
/// redraw of the map.
fn screen_player_sees(cx: &Cx<'_>, bits: u32) -> bool {
	let id = player(cx.gs, cx.ui.screen_player() as u32).id;
	bits & (1u32 << (id as u32 & 31)) != 0
}

fn tile_on_screen(cx: &Cx<'_>, city: CityRef) -> bool {
	let city_data = &cx.gs.cities[city];
	cx.ui
		.tile_on_screen(cx.gs, i32::from(city_data.x), i32::from(city_data.y), 0, 0)
}

fn text_param(cx: &mut Cx<'_>, index: u32, text: &[u8]) {
	text_param_string(cx.es, index, text, NONE as i32, NONE as i32);
}

fn city_produce_message(cx: &mut Cx<'_>, city: CityRef, name: &[u8]) {
	let own = city_name(cx.gs, city);
	text_param(cx, 0, &own);
	text_param(cx, 1, name);
	let city_data = &cx.gs.cities[city];
	let (x, y) = (i32::from(city_data.x), i32::from(city_data.y));
	cx.ui.map_message(cx.gs, cx.es, x, y, STR_CITYPRODUCE, 1);
}

/// A building's text with its Civilopedia link.
fn link_param(cx: &mut Cx<'_>, index: u32, building_id: i32) {
	let name = building_name(cx.gs, building_id);
	let kind = civilopedia_kind(cx.gs, building_id as u32);
	let link = cx.ui.civilopedia_link(building_id, kind as i32) as u32;
	text_param_link(cx.es, index, &name, link as i32);
}

/// Whether the city's tile is seen by the screen's player by any of its
/// sights.
fn tile_seen(cx: &Cx<'_>, city: CityRef) -> bool {
	let city_data = &cx.gs.cities[city];
	let tile = &cx.gs.tiles[map::tile_at(cx.gs, i32::from(city_data.x), i32::from(city_data.y))];
	screen_player_sees(
		cx,
		tile.visible[0] | tile.visible[1] | tile.visible[2] | tile.visible_by_recon,
	)
}

/// The food its citizens eat and the food over, then its production,
/// commerce and happiness; the original counts the citizens who do not eat
/// (resisting) through the citizens' query, or inlined.
fn recompute_food(gs: &mut GameState, city: CityRef, inline_count: bool) {
	let food = gs.scenario.rules.food_per_citizen;
	let city_data = &gs.cities[city];
	let eaten = if city_data.status & 1 == 1 {
		city_data.tile_yields[0]
	} else {
		let size = city_data.population.size;
		let resisting = if inline_count {
			let mut n = 0;
			for i in 0..=city_data.citizens.last {
				if let Some(z) = city_data.citizens.object(i)
					&& gs.citizens[z].status != 0
				{
					n += 1;
				}
			}
			n
		} else {
			City::num_resisters(gs, city, NONE as i32)
		};
		(size - resisting) * food
	};
	let city_data = &mut gs.cities[city];
	city_data.yields[City::FOOD_EATEN as usize] = eaten;
	city_data.yields[City::FOOD_SURPLUS as usize] = city_data.tile_yields[0] - eaten;
	City::recompute_production(gs, city);
	City::recompute_commerce(gs, city);
	City::recompute_happiness(gs, city);
}

/// The yields of the tiles it works, as city_yield sums
/// them but for map_in_bounds' test of the tiles around, and of its own
/// where `own_by_call`.
fn sum_tiles(gs: &mut GameState, city: CityRef, own_by_call: bool) {
	gs.cities[city].tile_yields = [0; 3];
	let place = |gs: &GameState, n: i32| {
		let (dx, dy) = neighbor_offset(n);
		let map = &gs.scenario.map;
		let city_data = &gs.cities[city];
		(
			map.wrap_x(i32::from(city_data.x) + dx),
			map.wrap_y(i32::from(city_data.y) + dy),
		)
	};
	let add = |gs: &mut GameState, x: i32, y: i32| {
		for k in 0..3 {
			let v = City::square_yield(gs, city, k, x, y);
			gs.cities[city].tile_yields[k as usize] += v;
		}
	};
	let (x, y) = place(gs, 0);
	let map = &gs.scenario.map;
	let on = if own_by_call {
		map.in_bounds(x, y)
	} else {
		x >= 0 && x < map.width && y >= 0 && y < map.height
	};
	if on {
		add(gs, x, y);
	}
	for n in 1..AREA_TILES {
		let (x, y) = place(gs, n);
		if !gs.scenario.map.in_bounds(x, y)
			|| i32::from(gs.tiles[map::tile_at(gs, x, y)].city_area) != gs.cities[city].id
		{
			continue;
		}
		let (x, y) = place(gs, n);
		if gs.scenario.map.in_bounds(x, y) {
			add(gs, x, y);
		}
	}
}

/// The construction of its specialists (CTZN `construction`), of those
/// that do not resist.
fn construction(gs: &GameState, city: CityRef) -> i32 {
	let mut sum = 0;
	let city_data = &gs.cities[city];
	for i in 0..=city_data.citizens.last {
		if let Some(z) = city_data.citizens.object(i)
			&& gs.citizens[z].status == 0
		{
			sum += citizen_kind(gs, z).map_or(0, |kind| kind.construction);
		}
	}
	sum
}

impl City {
	/// The turns an order takes at its production, at least 1 (9999 without
	/// production), with `use_stored` from the shields it has toward its
	/// order (and an improvement's extra ones). Kind 1's production counts
	/// the construction of the city's specialists where the city's own order
	/// is an improvement; an order of no known kind costs its id. Rounded up.
	pub fn turns_to_build(
		gs: &mut GameState,
		city: CityRef,
		r#type: i32,
		id: i32,
		use_stored: bool,
	) -> i32 {
		let mut production = gs.cities[city].yields[City::SHIELDS_NET as usize];
		if production <= 0 {
			return 9999;
		}
		let mut cost = id;
		if r#type == City::NOTHING {
			cost = 0;
		} else if r#type == IMPROVEMENT {
			cost = cost_of(gs, city, r#type, id, id);
			let mut built = 0;
			if read_order(gs, city).0 == IMPROVEMENT {
				built = construction(gs, city);
			}
			production = (production + built).max(0);
		} else if r#type == UNIT {
			cost = cost_of(gs, city, r#type, id, id);
		}
		if use_stored {
			let city_data = &gs.cities[city];
			let extra = if city_data.order.r#type == IMPROVEMENT {
				city_data.extra_shields
			} else {
				0
			};
			cost -= (extra + city_data.shields).max(0);
		}
		let turns = civ3_base::x86::checked_div(cost, production, "City::turns_to_build");
		let rounded = turns + i32::from(cost > turns * production);
		if rounded < 1 { 1 } else { rounded }
	}

	/// Changes its order; `ask`'s byte has the screen's player confirm it,
	/// and the whole dword is the cost of an order of no known type.
	/// Changing the order keeps the shields up to the new order's cost, flags
	/// a capitalization, recomputes a mobilized owner's tiles, and moves the
	/// owner's counts and weights of what its cities build.
	///
	/// An order's id past the owner's counts is counted in none.
	pub fn set_production(cx: &mut Cx<'_>, city: CityRef, r#type: i32, id: i32, ask: u32) {
		let asked = ask as u8 != 0;
		let order = cx.gs.cities[city].order;
		if r#type != order.r#type || id != order.id {
			if on_screen_player(cx, city)
				&& asked
				&& !is_multiplayer(cx.gs)
				&& !City::confirm_production_switch(cx, city, r#type, id)
			{
				return;
			}
			let gs = &mut *cx.gs;
			let old = gs.cities[city].order;
			let (old_type, old_id) = (old.r#type, old.id);
			gs.cities[city].order.r#type = r#type;
			gs.cities[city].order.id = id;
			let mut counts = true;
			if r#type == IMPROVEMENT && capitalization(gs, id) {
				gs.cities[city].status |= City::CAPITALIZING;
			} else {
				gs.cities[city].status &= !City::CAPITALIZING;
				counts = r#type != City::NOTHING;
			}
			if counts {
				let shields = gs.cities[city].shields;
				let (current_type, current_id) = read_order(gs, city);
				let cost = cost_of(gs, city, current_type, current_id, ask as i32);
				if shields > cost {
					let (current_type, current_id) = read_order(gs, city);
					let cap = cost_of(gs, city, current_type, current_id, ask as i32);
					gs.cities[city].shields = if cap < cost_now(gs, city) {
						cap
					} else {
						cost_now(gs, city)
					};
				}
			}
			let owner = owner_of(gs, city);
			if player(gs, owner as u32).mobilized == 1 {
				gs.cities[city].tile_yields = [0; 3];
				City::working_tile_yield(gs, city, 0, true);
				for n in 1..AREA_TILES {
					if City::tile_in_area(gs, city, n) {
						City::working_tile_yield(gs, city, n, true);
					}
				}
				City::base_compute(gs, city);
				City::ai_employ_citizens(gs, city, false);
			}
			if (r#type == IMPROVEMENT && capitalization(gs, id))
				|| (old_type == IMPROVEMENT && capitalization(gs, old_id))
			{
				City::update_food_consumption(gs, city);
				City::recompute_production(gs, city);
				City::recompute_commerce(gs, city);
				City::recompute_happiness(gs, city);
			}
			let weighs = asked && human(gs, city);
			let owner_index = owner as u32 as usize;
			if old_type == IMPROVEMENT {
				if let Some(n) = entry_at(&mut gs.players[owner_index].improvements_ordered, old_id)
				{
					*n -= 1;
				}
				if weighs
					&& let Some(w) =
						entry_at(&mut gs.players[owner_index].improvement_weights, old_id)
				{
					*w -= UNORDER_WEIGHT;
				}
			} else if old_type == UNIT {
				if let Some(n) = entry_at(&mut gs.players[owner_index].units_ordered, old_id) {
					*n -= 1;
				}
				Leader::remove_unit_strategies(gs, owner, old_id, 1);
				if weighs
					&& let Some(w) = entry_at(&mut gs.players[owner_index].unit_weights, old_id)
				{
					*w -= UNORDER_WEIGHT;
				}
			}
			if r#type == IMPROVEMENT {
				if let Some(n) = entry_at(&mut gs.players[owner_index].improvements_ordered, id) {
					*n += 1;
				}
				if weighs
					&& let Some(w) = entry_at(&mut gs.players[owner_index].improvement_weights, id)
				{
					*w += ORDER_WEIGHT;
				}
				gs.cities[city].rally_x = -1;
				gs.cities[city].rally_y = -1;
				if scenario::building(gs, id).characteristics & Building::WONDER != 0 {
					cx.ui.show_traveler_report(cx.gs, cx.es, owner, id);
				}
			} else if r#type == UNIT {
				if let Some(n) = entry_at(&mut gs.players[owner_index].units_ordered, id) {
					*n += 1;
				}
				Leader::add_unit_strategies(gs, owner, id, 1);
				if weighs && let Some(w) = entry_at(&mut gs.players[owner_index].unit_weights, id) {
					*w += ORDER_WEIGHT;
				}
			}
		}
		if on_screen_player(cx, city) {
			cx.ui.city_changed(cx.gs, cx.es);
		}
	}

	/// Completes its unit where it has the shields. A unit that costs
	/// population waits for a city larger than its cost, but where the city's
	/// food runs short, the screen's player agrees (or asks to see the city),
	/// or an AI's other player makes it; its citizens are taken from the
	/// owner's race first, then from the others', the city razed where none
	/// are left. A unit goes to the city's rally point, an air unit rebasing
	/// there.
	pub fn spawn_unit_if_done(cx: &mut Cx<'_>, city: CityRef) {
		let id = read_order(cx.gs, city).1;
		let shields = cx.gs.cities[city].shields;
		let extra = cx.gs.cities[city].order_extra_shields();
		let cost = cost_of(cx.gs, city, UNIT, id, id);
		if (extra + shields).max(0) < cost {
			return;
		}
		if cx.gs.cities[city].population.size <= scenario::unit_type(cx.gs, id).population_cost {
			if cx.gs.cities[city].yields[City::FOOD_SURPLUS as usize] >= 1 {
				return;
			}
			if is_multiplayer(cx.gs) && human(cx.gs, city) {
				return;
			}
			if on_screen_player(cx, city) {
				let r = cx.ui.confirm_population_unit(cx.gs, cx.es, id, city);
				if r < 2 {
					if r == 1 {
						cx.gs.zoom_to_city = 1;
					}
					return;
				}
			} else if !human(cx.gs, city) {
				City::ai_base_reset(cx, city, false);
				return;
			}
		}
		cx.gs.cities[city].status &= !City::OUTSIDE_SHIELDS;
		cx.gs.cities[city].extra_shields = 0;
		let kept = shields_left(cx.gs, city);
		cx.gs.cities[city].shields = kept;
		let owner = owner_of(cx.gs, city);
		if human(cx.gs, city)
			&& let Some(w) = entry_at(&mut cx.gs.players[owner as usize].unit_weights, id)
		{
			*w += DONE_WEIGHT;
		}
		let city_data = &cx.gs.cities[city];
		let (x, y) = (i32::from(city_data.x), i32::from(city_data.y));
		if let Some(unit) = Leader::spawn_unit(
			cx,
			owner,
			id,
			x,
			y,
			NONE as i32,
			NONE as i32,
			0,
			0,
			NONE as i32,
		) {
			let experience = City::unit_experience(cx.gs, city, id).clamp(0, MAX_EXPERIENCE);
			cx.gs.units[unit].experience = experience;
			if scenario::unit_type(cx.gs, id).population_cost > 0 {
				if cx.gs.cities[city].food < 0 {
					cx.gs.cities[city].food = 0;
				}
				let pop_cost = scenario::unit_type(cx.gs, id).population_cost;
				let size = cx.gs.cities[city].population.size;
				let n = if pop_cost < size { pop_cost } else { size };
				let race = player(cx.gs, owner as u32).race;
				let mut removed = City::decrease_population(cx, city, n, race, false);
				if removed < n {
					for player_slot in 1..Leader::COUNT {
						let owner_now = u32::from(cx.gs.cities[city].owner);
						if player_slot as i32 > cx.gs.game.last_player || player_slot == owner_now {
							continue;
						}
						let race = player(cx.gs, player_slot).race;
						let r = City::decrease_population(cx, city, n - removed, race, false);
						if r <= 0 {
							continue;
						}
						removed += r;
						cx.gs.units[unit].race = race;
						if cx.gs.cities[city].population.size == 0 {
							let own = usize::from(cx.gs.cities[city].owner);
							cx.gs.players[player_slot as usize].relations[own]
								[Leader::ABANDONED_CITIES as usize] += 1;
						}
						if removed == n {
							break;
						}
					}
				}
				if cx.gs.cities[city].population.size == 0 {
					let was = owner_of(cx.gs, city);
					City::raze(cx, city, was, false);
					if on_screen_player(cx, city) && tile_on_screen(cx, city) && tile_seen(cx, city)
					{
						cx.ui.redraw_map();
					}
					let city_data = &cx.gs.cities[city];
					let t = map::tile_at(cx.gs, i32::from(city_data.x), i32::from(city_data.y));
					let landmass = cx.gs.tiles[t].continent();
					Leader::check_elimination(cx, was, i32::from(landmass), 0, false);
					return;
				}
			}
			let city_data = &cx.gs.cities[city];
			let (rx, ry) = (city_data.rally_x as i16, city_data.rally_y as i16);
			if rx != -1 && ry != -1 {
				let mut send = false;
				if scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).unit_class == AIR {
					if Unit::valid_rebase_target(cx.gs, unit, i32::from(rx), i32::from(ry)) {
						// The original traces "CityProd" here, through a function
						// that returns at once (debug_trace).
						let city_data = &cx.gs.cities[city];
						let (rx, ry) = (
							i32::from(city_data.rally_x as i16),
							i32::from(city_data.rally_y as i16),
						);
						Unit::rebase(cx, unit, rx, ry);
						send = is_multiplayer(cx.gs);
					}
				} else {
					Unit::set_orders(cx, unit, STATE_GO_TO);
					cx.gs.units[unit].goto_x = i32::from(rx);
					cx.gs.units[unit].goto_y = i32::from(ry);
					send = is_multiplayer(cx.gs);
				}
				if send {
					Unit::ai_take_turn(cx, unit);
					cx.ui.send_ai_action(cx.gs, cx.es, unit, 0);
				}
			}
		}
		if !City::next_in_queue(cx, city) {
			City::ai_base_reset(cx, city, true);
		}
		if !on_screen_player(cx, city) {
			return;
		}
		update_build_music(cx);
		if cx.gs.cities[city].governor & City::MANAGE_PRODUCTION == City::MANAGE_PRODUCTION
			|| cx.gs.game.preferences & Game::ASK_FOR_BUILD_ORDERS == 0
			|| is_multiplayer(cx.gs)
		{
			let name = scenario::unit_type(cx.gs, id).name.view().to_vec();
			city_produce_message(cx, city, &name);
		} else {
			City::show_production_popup(cx, city, UNIT, id);
		}
		if on_screen_player(cx, city) && tile_on_screen(cx, city) && tile_seen(cx, city) {
			cx.ui.redraw_map();
		}
	}

	/// Completes its improvement where it has the shields. A wonder another
	/// city built first makes a person's city choose again (and its player
	/// told: the changes' popup, or a network game's pending message), an
	/// AI's choose again unless it already has; an improvement it has or
	/// cannot build waits for the queue or a choice.
	pub fn add_building_if_done(cx: &mut Cx<'_>, city: CityRef) {
		let building_id = read_order(cx.gs, city).1;
		if scenario::building(cx.gs, building_id).characteristics & Building::WONDER != 0
			&& cx.gs.game.has_wonder_been_built(building_id) != 0
		{
			if !human(cx.gs, city) {
				City::ai_base_switch_longest(cx, city);
				let (order_type, order_id) = read_order(cx.gs, city);
				if order_type != IMPROVEMENT || order_id != building_id {
					City::base_production(cx, city);
				}
				return;
			}
			City::ai_base_change_longest(cx, city);
			if !on_screen_player(cx, city) {
				return;
			}
			if is_multiplayer(cx.gs) {
				let (order_type, order_id) = read_order(cx.gs, city);
				let id = cx.gs.cities[city].id;
				let mp = &mut cx.gs.mp_peer;
				mp.deferred_popup = MP_PENDING_LOST_WONDER;
				mp.deferred_args[0] = order_id;
				mp.deferred_args[1] = order_type;
				mp.deferred_args[2] = building_id;
				mp.deferred_args[3] = id;
				return;
			}
			let name = city_name(cx.gs, city);
			text_param(cx, 0, &name);
			link_param(cx, 0, building_id);
			let (order_type, order_id) = read_order(cx.gs, city);
			let (r#type, id) = (order_type, order_id);
			if r#type == IMPROVEMENT {
				link_param(cx, 1, id);
			} else if r#type == UNIT {
				let name = scenario::unit_type(cx.gs, id).name.view().to_vec();
				let link = cx.ui.civilopedia_link(id, UNIT_LINK_KIND) as u32;
				text_param_link(cx.es, 1, &name, link as i32);
			}
			let mut popup = Popup::new(cx, PopupKind::Own);
			popup.text(cx, STR_WONDERCHANGE, -1, None, 0);
			if popup.show(cx) as u32 == 0 {
				cx.gs.zoom_to_city = 1;
			}
			popup.end(cx, PopupEnd::Destroy);
			popup.release(cx);
			return;
		}
		let owner = owner_of(cx.gs, city);
		let can_build =
			|gs: &GameState| Leader::can_build_improvement(gs, owner, building_id, false);
		if !((!City::has_improvement(cx.gs, city, building_id, true) && can_build(cx.gs))
			|| (human(cx.gs, city)
				&& cx.gs.cities[city].governor & City::MANAGE_PRODUCTION
					!= City::MANAGE_PRODUCTION
				&& can_build(cx.gs))
			|| City::next_in_queue(cx, city))
		{
			City::ai_base_reset(cx, city, false);
			return;
		}
		let shields = cx.gs.cities[city].shields;
		let extra = if read_order(cx.gs, city).0 == IMPROVEMENT {
			cx.gs.cities[city].extra_shields
		} else {
			0
		};
		let cost = cost_of(cx.gs, city, IMPROVEMENT, building_id, building_id);
		if (shields + extra).max(0) < cost {
			return;
		}
		cx.gs.cities[city].status &= !City::OUTSIDE_SHIELDS;
		let kept = shields_left(cx.gs, city);
		cx.gs.cities[city].shields = kept;
		cx.gs.cities[city].extra_shields = 0;
		if human(cx.gs, city)
			&& let Some(w) = entry_at(
				&mut cx.gs.players[owner as usize].improvement_weights,
				building_id,
			) {
			*w += DONE_WEIGHT;
		}
		City::add_or_remove_improvement(cx, city, building_id, 1, 0);
		if !City::next_in_queue(cx, city) {
			City::ai_base_reset(cx, city, true);
		}
		let own = owner_of(cx.gs, city);
		if own == cx.ui.screen_player() {
			update_build_music(cx);
			if cx.gs.cities[city].governor & City::MANAGE_PRODUCTION == City::MANAGE_PRODUCTION
				|| is_multiplayer(cx.gs)
			{
				let name = building_name(cx.gs, building_id);
				city_produce_message(cx, city, &name);
			} else {
				City::show_production_popup(cx, city, IMPROVEMENT, building_id);
			}
			let city_data = &cx.gs.cities[city];
			let explored = cx.gs.tiles
				[map::tile_at(cx.gs, i32::from(city_data.x), i32::from(city_data.y))]
			.explored;
			if tile_on_screen(cx, city) && screen_player_sees(cx, explored) {
				cx.ui.redraw_map();
			}
		} else if scenario::building(cx.gs, building_id).characteristics & Building::WONDER != 0 {
			let mut popup = Popup::new(cx, PopupKind::Shared);
			let name = city_name(cx.gs, city);
			text_param(cx, 0, &name);
			let adjective = Leader::civ_adjective(cx.gs, own);
			text_param(cx, 1, &adjective);
			link_param(cx, 0, building_id);
			let network = if is_multiplayer(cx.gs) {
				Popup::NONBLOCKING
			} else {
				0
			};
			popup.text(cx, STR_WONDERPRODUCE, -1, None, network);
			popup.show(cx);
			popup.release(cx);
		} else if scenario::building(cx.gs, building_id).spaceship_part != -1
			&& player(cx.gs, cx.ui.screen_player() as u32).spy[own as usize] != 0
		{
			let noun = Leader::civ_noun(cx, own);
			text_param(cx, 0, &noun);
			let name = building_name(cx.gs, building_id);
			text_param(cx, 1, &name);
			cx.ui
				.notice(cx.gs, cx.es, STR_THEIR_SPACESHIP_PART, NoticeAction::None);
		}
	}

	/// Adds (`add` not 0) or removes an improvement, and what goes with it;
	/// `quiet`'s byte shows nothing, and its dword is passed to a free tech's
	/// unlocking. Adding a spaceship part counts it; the palace moves; a
	/// building that replaces others sells them, their shields kept where
	/// the city can; a wonder is recorded, its movie shown, its cost counted
	/// toward the score, and two free techs given where it gives them. Then,
	/// with removing, the trade network, the owner's improvements without
	/// building them and its economy, the city's tiles where the building
	/// changes their yields, its food, production, commerce and happiness,
	/// and its culture income.
	///
	/// A city without its buildings' entries records the building in none,
	/// where the original writes through their null; a building or part
	/// past the owner's counts is counted in none.
	pub fn add_or_remove_improvement(
		cx: &mut Cx<'_>,
		city: CityRef,
		building_id: i32,
		add: u32,
		quiet: u32,
	) {
		// A text reader and a surface the original makes in its frame and
		// never uses; the surface's constructor and destructor still run
		// around the rest (the reader's touch nothing).
		let unused_surface = cx.ui.frame_surface(cx.gs, cx.es);
		City::add_or_remove(cx, city, building_id, add, quiet);
		cx.ui.end_frame_surface(cx.gs, cx.es, unused_surface);
	}

	fn add_or_remove(cx: &mut Cx<'_>, city: CityRef, building_id: i32, add: u32, quiet: u32) {
		let owner = owner_of(cx.gs, city);
		let owner_index = owner as u32 as usize;
		if add != 0 {
			let part = scenario::building(cx.gs, building_id).spaceship_part;
			if part != -1 {
				if let Some(n) = entry_at(&mut cx.gs.players[owner_index].spaceship_parts, part) {
					*n += 1;
				}
				if quiet as u8 == 0 && on_screen_player(cx, city) && !is_multiplayer(cx.gs) {
					cx.ui.spaceship_changed(cx.gs, cx.es, false);
				}
				return;
			}
			if scenario::building(cx.gs, building_id).flags & Building::CENTER_OF_EMPIRE != 0 {
				let capital = find_city(cx.gs, player(cx.gs, owner as u32).capital);
				if let Some(capital) = capital
					&& City::has_improvement(cx.gs, capital, building_id, false)
				{
					City::add_or_remove_improvement(cx, capital, building_id, 0, 0);
				}
				Leader::move_capital_city(cx, owner, Some(city));
			}
			let gs = &mut *cx.gs;
			gs.cities[city].improvements.set(building_id, true);
			gs.cities[city].improvements_too.set(building_id, true);
			{
				// The turn's date, a local of the frame that ends here.
				let date = GameDate::new_at_turn(gs, frame_place(), gs.game.turn);
				let year = if date.year != 0 { date.year } else { 1 };
				let city_data = &mut gs.cities[city];
				let civ = i32::from(city_data.owner);
				if let Some(e) = city_data
					.buildings
					.entries
					.as_mut()
					.and_then(|e| e.get_mut(building_id as u32 as usize))
				{
					e.year = year;
					e.civ = civ;
					e.culture = 0;
				}
			}
			if let Some(n) = entry_at(&mut gs.players[owner_index].building_counts, building_id) {
				*n += 1;
			}
			let upkeep = gs.cities[city].upkeep;
			let maintenance = City::improvement_maintenance(gs, city, building_id);
			gs.cities[city].upkeep = maintenance + upkeep;
			let pollution = scenario::building(gs, building_id).pollution;
			gs.cities[city].pollution += pollution;
			let id = gs.cities[city].id;
			if scenario::building(gs, building_id).characteristics & Building::WONDER != 0 {
				gs.game.set_wonder_location(building_id, id);
				gs.game.set_wonder_built(building_id, 1);
				let city_data = &gs.cities[city];
				let (x, y) = (i32::from(city_data.x), i32::from(city_data.y));
				let name = building_name(gs, building_id);
				ReplaySystem::log_replay_event(gs, REPLAY_WONDER, owner, x, y, Some(&name), 0);
				if scenario::building(gs, building_id).wonder_flags
					& Building::PAYS_TRADE_MAINTENANCE
					!= 0
				{
					Leader::recompute_all_maintenance(gs, owner);
				}
			}
			if scenario::building(gs, building_id).characteristics & Building::SMALL_WONDER != 0
				&& let Some(at) = entry_at(
					&mut gs.players[owner_index].small_wonder_cities,
					building_id,
				) {
				*at = id;
			}
			if scenario::building(gs, building_id).flags & Building::REPLACES_OTHER_BUILDINGS != 0 {
				for other in 0..cx.gs.scenario.building_count {
					let gs = &*cx.gs;
					let other_building = scenario::building(gs, other);
					let replaced = other_building.flags & Building::REPLACES_OTHER_BUILDINGS != 0
						&& other != building_id
						&& City::has_improvement(gs, city, other, false)
						&& other_building.is_regular_improvement()
						&& other_building.flags
							& (Building::CENTER_OF_EMPIRE
								| Building::ALLOWS_CITY_LEVEL_2
								| Building::ALLOWS_CITY_LEVEL_3)
							== 0;
					if replaced {
						let gs = &mut *cx.gs;
						let gold = City::improvement_gold(gs, city, other);
						let pl = &mut gs.players[owner_index];
						let total = gold + pl.gold_rest + pl.gold_key;
						pl.set_treasury(total);
						if City::can_add_shields(gs, city) {
							let s = City::improvement_shields(gs, city, other);
							if s > 0 {
								let v = gs.cities[city].shields + s;
								gs.cities[city].shields = if v < cost_now(gs, city) {
									v
								} else {
									cost_now(gs, city)
								};
							}
						}
						City::add_or_remove_improvement(cx, city, other, 0, 0);
					}
				}
			}
			if !scenario::building(cx.gs, building_id).is_regular_improvement()
				&& quiet as u8 == 0
				&& on_screen_player(cx, city)
			{
				if is_multiplayer(cx.gs) {
					let mut popup = Popup::new(cx, PopupKind::Shared);
					let name = building_name(cx.gs, building_id);
					text_param(cx, 0, &name);
					let own = city_name(cx.gs, city);
					text_param(cx, 1, &own);
					popup.text(
						cx,
						STR_MP_WONDER_COMPLETION,
						NONE as i32,
						None,
						Popup::NONBLOCKING,
					);
					popup.show(cx);
					popup.release(cx);
				} else {
					cx.ui.wonder_movie(cx.gs, cx.es, building_id, city);
				}
			}
			if scenario::building(cx.gs, building_id).characteristics & Building::WONDER != 0 {
				let gs = &mut *cx.gs;
				if gs.game.flags & RULES_WONDER_SCORE != 0 {
					let multiplier = gs.game.victory_conditions[5];
					let cost = scenario::building(gs, building_id).cost;
					let pl = &mut gs.players[owner_index];
					pl.victory_points[0] += cost * multiplier;
					pl.victory_points_by_source[0] += cost * multiplier;
				}
				Leader::wonder_golden_age(cx, owner);
			}
			if scenario::building(cx.gs, building_id).wonder_flags & Building::TWO_FREE_ADVANCES
				!= 0
			{
				let mut last = -1;
				for _ in 0..2 {
					let start = player(cx.gs, owner as u32).research;
					let mut techs = cx.gs.scenario.tech_count;
					if start < 0 || start >= techs || techs <= 0 {
						continue;
					}
					let mut j = 0;
					while j < techs {
						let t = (j + start) % techs;
						if !Leader::tech_available(cx.gs, owner, t) || (last != -1 && last == t) {
							j += 1;
							techs = cx.gs.scenario.tech_count;
							continue;
						}
						last = t;
						// This wonder gives the advance without a civilization
						// source.
						let pl = &mut cx.gs.players[owner_index];
						pl.tech_acquired_pending = 0;
						pl.tech_acquired_first_source.data_mut()[0] = 0;
						pl.tech_acquired_second_source.data_mut()[0] = 0;
						pl.acquired_tech = -1;
						if is_multiplayer(cx.gs) {
							cx.ui
								.send_tech_achieved(cx.gs, cx.es, owner, t, 0, quiet as u8, 1);
						} else {
							Leader::tech_achieved(cx, owner, t, false, quiet, true);
						}
						break;
					}
				}
			}
		} else {
			let gs = &mut *cx.gs;
			gs.cities[city].improvements.set(building_id, false);
			if let Some(count) = entry_at(&mut gs.players[owner_index].building_counts, building_id)
				&& *count > 0
			{
				*count -= 1;
			}
			let upkeep = gs.cities[city].upkeep;
			let maintenance = City::improvement_maintenance(gs, city, building_id);
			gs.cities[city].upkeep = upkeep - maintenance;
			let pollution = scenario::building(gs, building_id).pollution;
			gs.cities[city].pollution -= pollution;
			if scenario::building(gs, building_id).characteristics & Building::WONDER != 0 {
				gs.game.set_wonder_location(building_id, NONE as i32);
			}
			if scenario::building(gs, building_id).characteristics & Building::SMALL_WONDER != 0
				&& let Some(at) = entry_at(
					&mut gs.players[owner_index].small_wonder_cities,
					building_id,
				) {
				*at = -1;
			}
			if scenario::building(gs, building_id).wonder_flags & Building::PAYS_TRADE_MAINTENANCE
				!= 0
			{
				Leader::recompute_all_maintenance(gs, owner);
			}
		}

		let bldg = scenario::building(cx.gs, building_id);
		if bldg.flags & (Building::ALLOWS_WATER_TRADE | Building::ALLOWS_AIR_TRADE) != 0
			|| bldg.wonder_flags & Building::SAFE_SEA_TRAVEL != 0
		{
			PathManager::modify_sea_air_net(cx, 0);
		}
		let gs = &mut *cx.gs;
		let bldg = scenario::building(gs, building_id);
		if bldg.gain_in_every_city != -1 || bldg.gain_on_continent != -1 {
			Leader::update_free_buildings(gs, owner);
			Leader::recompute_all_maintenance(gs, owner);
			Leader::all_city_yield(gs, owner);
		}
		let bldg = scenario::building(gs, building_id);
		if bldg.flags & Building::CENTER_OF_EMPIRE != 0
			|| bldg.small_wonder_flags & Building::REDUCES_CORRUPTION != 0
		{
			Leader::all_base_compute(gs, owner);
		}
		let bldg = scenario::building(gs, building_id);
		if bldg.flags & Building::WATER_YIELDS != 0
			|| bldg.wonder_flags & Building::TRADE_IN_TILES != 0
		{
			sum_tiles(gs, city, true);
			recompute_food(gs, city, false);
		}
		recompute_food(gs, city, true);
		if scenario::building(gs, building_id).culture > 0 {
			gs.cities[city].culture_income = 0;
			for other in 0..gs.scenario.building_count {
				if City::has_improvement(gs, city, other, true) {
					let tech = scenario::building(gs, other).obsolete_by;
					let skip = tech >= 0
						&& Leader::has_tech(gs, owner, tech)
						&& scenario::building(gs, other).characteristics & Building::WONDER == 0;
					if !skip {
						let income = gs.cities[city].culture_income;
						let points = crate::player::Culture::adjusted_building_culture_value(
							gs, owner, other, city,
						);
						let sum = points + income;
						gs.cities[city].culture_income = if sum <= 0 { 0 } else { sum };
					}
				}
			}
		}
	}

	/// Grows by `count` citizens of a race (the owner's for -1).
	pub fn add_population(gs: &mut GameState, city: CityRef, count: i32, race: i32) {
		let count = count.min(LARGEST_SIZE - gs.cities[city].population.size);
		let owner = owner_of(gs, city);
		let leader = player(gs, owner as u32);
		// On unclaimed land an AI city has no tiles to give its workers.
		// Each assignment starts over from scratch. Only the science
		// preference can depend on the previous specialists' output.
		let assign_together = gs.scenario_trade.is_some()
			&& owner != 0
			&& !human(gs, city)
			&& (leader.tax_rate <= leader.science_rate
				|| leader.research == -1
				|| leader.research == gs.scenario.tech_count);
		for i in 0..count {
			let (z, z_id) = gs.cities[city].citizens.add(&mut gs.citizens);
			let nationality = if race == -1 {
				player(gs, u32::from(gs.cities[city].owner)).race
			} else {
				race
			};
			let id = gs.cities[city].id;
			crate::city::Citizen::init(gs, z, z_id, id, nationality);
			gs.cities[city].population.size += 1;
			if assign_together && i + 1 < count {
				continue;
			}
			sum_tiles(gs, city, false);
			recompute_food(gs, city, false);
			City::ai_employ_citizens(gs, city, false);
		}
	}

	/// Its production's turn (0x004b9950). Making capitalization, it keeps
	/// no shields (or the negative cost of its order) and, its queue empty,
	/// the AI chooses its next order where its owner is not a person or its
	/// governor lets it. Else it adds its net shields toward its order, up to
	/// the order's cost; an improvement also gets its citizens' construction,
	/// and what is done is made. A city of no order has its extra shields
	/// dropped and the AI choose.
	pub fn base_production(cx: &mut Cx<'_>, city: CityRef) {
		if cx.gs.cities[city].status & City::CAPITALIZING != 0 {
			let kept = shields_left(cx.gs, city);
			cx.gs.cities[city].shields = kept;
			if City::next_in_queue(cx, city) {
				return;
			}
			if human(cx.gs, city)
				&& cx.gs.cities[city].governor & City::MANAGE_PRODUCTION != City::MANAGE_PRODUCTION
			{
				return;
			}
			City::ai_base_reset(cx, city, true);
			return;
		}
		let net = cx.gs.cities[city].yields[City::SHIELDS_NET as usize];
		if net > 0 {
			let gs = &mut *cx.gs;
			let total = gs.cities[city].shields + net;
			let (r#type, id) = read_order(gs, city);
			// The original's switch takes none (0, cost 0: 0x004b9a6a), an
			// improvement and a unit, and for any other kind reads a local
			// nothing set (0x004b9a6e). The game's own code makes no other
			// kind, but a save's city record gives it unchecked
			// (CityBase::read's first block); any other order kind costs
			// nothing.
			let cost = if r#type == IMPROVEMENT || r#type == UNIT {
				cost_of(gs, city, r#type, id, 0)
			} else {
				0
			};
			gs.cities[city].shields = if total < cost {
				total
			} else {
				cost_now(gs, city)
			};
		}
		match cx.gs.cities[city].order.r#type {
			City::NOTHING => {
				cx.gs.cities[city].extra_shields = 0;
				City::ai_base_reset(cx, city, false);
			}
			IMPROVEMENT => {
				let built = construction(cx.gs, city);
				cx.gs.cities[city].extra_shields += built;
				City::add_building_if_done(cx, city);
			}
			UNIT => City::spawn_unit_if_done(cx, city),
			_ => {}
		}
	}
}
