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

use civ3_base::literals::source::str_wonderchange;
use civ3_base::string;
use civ3_engine::graphics::snippets::{text_param_link, text_param_string};

use crate::audio_policy::map_music_next_track;
use crate::biq::building::{Building, civilopedia_kind};
use crate::biq::unit_type::UnitType;
use crate::city::{City, CityRef, citizen_kind, entry_at};
use crate::game::Date;
use crate::interface::{NoticeAction, Popup, PopupEnd, PopupKind};
use crate::map::map::neighbor_offset;
use crate::net::multiplayer::is_multiplayer;
use crate::object_lifetimes::frame_place;
use crate::player::Player;
use crate::replay::Replay;
use crate::state::{Cx, GameState, find_city, map, player, scenario};
use crate::trade_net::TradeNet;
use crate::unit::Unit;

string!(str_cityproduce = b"CITYPRODUCE");
string!(str_mp_wonder_completion = b"MP_WONDER_COMPLETION");
string!(str_their_spaceship_part = b"SUMMARY_THEIR_SPACESHIP_PART");
string!(str_wonderproduce = b"WONDERPRODUCE");

const none: u32 = 0xFFFF_FFFF;
// The tiles of a city's area, neighbor_offset's first 21.
const area_tiles: i32 = 21;
// What an order is (City's order types).
const improvement: i32 = City::improvement;
const unit: i32 = City::unit;
// Bits of a city's status: its order's shields count toward capitalization
// [likely], and its shields wait for a hurried order [guess]; and of its
// governor's: it does not ask the player before an order is done [guess].
const status_capitalizing: u32 = 0x20;
const status_10: u32 = 0x10;
const governor_10: u32 = 0x10;
// A player's counts of the improvements and units its cities build and the
// AI's weights of them, which an order adds to and takes from: one each,
// and 0x80 or 0x40 of a weight.
const order_weight: i16 = 0x80;
const unorder_weight: i16 = 0x40;
const done_weight: i16 = 2;
// The largest city a city grows to.
const largest_size: i32 = 0xFF;
// The game's preference that a completed order shows its advisor [guess].
const preference_advisor: u32 = 0x10000;
// The game's rules of a wonder's cost counting toward a score [guess].
const rules_wonder_score: u32 = 0x26000;
// The replay's event of a wonder built.
const replay_wonder: u8 = 5;
// The text kind of a unit type's link.
const unit_link_kind: i32 = 9;
// The mp object's pending message of a lost wonder [guess] (0x0074cfc4).
const mp_pending_lost_wonder: u32 = 0x10;
// The unit's state of going to a place (Unit::set_state's).
const state_go_to: i32 = 0x10;
const air: i32 = UnitType::air;
const max_experience: i32 = 3;

fn owner_of(gs: &GameState, city: CityRef) -> i32 {
	i32::from(gs.cities[city].owner)
}

fn building_name(gs: &GameState, b: i32) -> Vec<u8> {
	scenario::building(gs, b).name.view().to_vec()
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

/// The order's type and id, through the city's getter.
fn read_order(gs: &GameState, city: CityRef, r#type: &mut i32, id: &mut i32) {
	gs.cities[city].get_order(Some(r#type), Some(id));
}

fn cost_now(gs: &mut GameState, city: CityRef) -> i32 {
	City::order_cost(gs, city)
}

/// The shields an order of the type costs its owner; `other` for one of no
/// type, which the original takes from an argument slot.
fn cost_of(gs: &mut GameState, city: CityRef, r#type: i32, id: i32, other: i32) -> i32 {
	let owner = owner_of(gs, city);
	match r#type {
		City::nothing => 0,
		improvement => Player::improvement_cost(gs, owner, id, false),
		unit => Player::unit_cost(gs, owner, id, false),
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
fn capitalization(gs: &GameState, b: i32) -> bool {
	gs.scenario
		.buildings
		.as_deref()
		.and_then(|r| r.get(b as u32 as usize))
		.is_some_and(|r| r.flags & Building::capitalization != 0)
}

/// Whether the screen's player has the bit of the tile's bits, for a
/// redraw of the map.
fn screen_player_sees(cx: &Cx<'_>, bits: u32) -> bool {
	let id = player(cx.gs, cx.ui.screen_player() as u32).id;
	bits & (1u32 << (id as u32 & 31)) != 0
}

fn tile_on_screen(cx: &Cx<'_>, city: CityRef) -> bool {
	let c = &cx.gs.cities[city];
	cx.ui
		.tile_on_screen(cx.gs, i32::from(c.x), i32::from(c.y), 0, 0)
}

fn text_param(cx: &mut Cx<'_>, index: u32, text: &[u8]) {
	text_param_string(cx.es, index, text, none as i32, none as i32);
}

fn city_produce_message(cx: &mut Cx<'_>, city: CityRef, name: &[u8]) {
	let own = city_name(cx.gs, city);
	text_param(cx, 0, &own);
	text_param(cx, 1, name);
	let c = &cx.gs.cities[city];
	let (x, y) = (i32::from(c.x), i32::from(c.y));
	cx.ui
		.map_message(cx.gs, cx.es, x, y, str_cityproduce.get(), 1);
}

/// A building's text with its Civilopedia link.
fn link_param(cx: &mut Cx<'_>, index: u32, b: i32) {
	let name = building_name(cx.gs, b);
	let kind = civilopedia_kind(cx.gs, b as u32);
	let link = cx.ui.civilopedia_link(b, kind as i32) as u32;
	text_param_link(cx.es, index, &name, link as i32);
}

/// Whether the city's tile is seen by the screen's player by any of its
/// sights.
fn tile_seen(cx: &Cx<'_>, city: CityRef) -> bool {
	let c = &cx.gs.cities[city];
	let t = &cx.gs.tiles[map::tile_at(cx.gs, i32::from(c.x), i32::from(c.y))];
	screen_player_sees(
		cx,
		t.visible[0] | t.visible[1] | t.visible[2] | t.visible_by_recon,
	)
}

/// The food its citizens eat and the food over, then its production,
/// commerce and happiness; the original counts the citizens who do not eat
/// (resisting) through the citizens' query, or inlined.
fn recompute_food(gs: &mut GameState, city: CityRef, inline_count: bool) {
	let food = gs.scenario.rules.food_per_citizen;
	let c = &gs.cities[city];
	let eaten = if c.status & 1 == 1 {
		c.tile_yields[0]
	} else {
		let size = c.population.size;
		let resisting = if inline_count {
			let mut n = 0;
			let mut i = 0;
			while i <= c.citizens.last {
				if let Some(z) = c.citizens.object(i)
					&& gs.citizens[z].status != 0
				{
					n += 1;
				}
				i += 1;
			}
			n
		} else {
			City::resisting_citizens(gs, city, none as i32)
		};
		(size - resisting) * food
	};
	let c = &mut gs.cities[city];
	c.yields[City::food_eaten as usize] = eaten;
	c.yields[City::food_surplus as usize] = c.tile_yields[0] - eaten;
	City::recompute_production(gs, city);
	City::recompute_commerce(gs, city);
	City::recompute_happiness(gs, city);
}

/// The yields of the tiles it works, as recompute_yields_and_happiness sums
/// them but for map_in_bounds' test of the tiles around, and of its own
/// where `own_by_call`.
fn sum_tiles(gs: &mut GameState, city: CityRef, own_by_call: bool) {
	gs.cities[city].tile_yields = [0; 3];
	let place = |gs: &GameState, n: i32| {
		let (mut dx, mut dy) = (0, 0);
		neighbor_offset(n, &mut dx, &mut dy);
		let m = &gs.scenario.map;
		let c = &gs.cities[city];
		(m.wrap_x(i32::from(c.x) + dx), m.wrap_y(i32::from(c.y) + dy))
	};
	let add = |gs: &mut GameState, x: i32, y: i32| {
		for k in 0..3 {
			let v = City::tile_yield_at(gs, city, k, x, y);
			gs.cities[city].tile_yields[k as usize] += v;
		}
	};
	let (x, y) = place(gs, 0);
	let m = &gs.scenario.map;
	let on = if own_by_call {
		m.in_bounds(x, y)
	} else {
		x >= 0 && x < m.width && y >= 0 && y < m.height
	};
	if on {
		add(gs, x, y);
	}
	for n in 1..area_tiles {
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
	let c = &gs.cities[city];
	let mut i = 0;
	while i <= c.citizens.last {
		if let Some(z) = c.citizens.object(i)
			&& gs.citizens[z].status == 0
		{
			sum += citizen_kind(gs, z).map_or(0, |kind| kind.construction);
		}
		i += 1;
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
		let (mut current_type, mut current_id) = (0, 0);
		let mut production = gs.cities[city].yields[City::shields_net as usize];
		if production <= 0 {
			return 9999;
		}
		let mut cost = id;
		if r#type == City::nothing {
			cost = 0;
		} else if r#type == improvement {
			cost = cost_of(gs, city, r#type, id, id);
			read_order(gs, city, &mut current_type, &mut current_id);
			let mut built = 0;
			if current_type == improvement {
				built = construction(gs, city);
			}
			production = (production + built).max(0);
		} else if r#type == unit {
			cost = cost_of(gs, city, r#type, id, id);
		}
		if use_stored {
			let c = &gs.cities[city];
			let extra = if c.order.r#type == improvement {
				c.extra_shields
			} else {
				0
			};
			cost -= (extra + c.shields).max(0);
		}
		let turns = civ3_base::x86::checked_div(cost, production, "City::turns_to_build");
		let rounded = turns + i32::from(cost > turns * production);
		if rounded < 1 { 1 } else { rounded }
	}

	/// Changes its order; `ask`'s byte has the screen's player confirm it,
	/// and the whole dword is the cost of an order of no known type.
	/// Changing the order keeps the shields up to the new order's cost, flags
	/// a capitalization, recomputes a mobilized owner's tiles, and moves the
	/// owner's counts and weights of what its cities build. The order's type
	/// and id are read back into a local and the id's argument slot.
	///
	/// An order's id past the owner's counts is counted in none.
	pub fn set_production(cx: &mut Cx<'_>, city: CityRef, r#type: i32, id: i32, ask: u32) {
		let mut id_slot = id;
		let mut current_type = 0;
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
			if r#type == improvement && capitalization(gs, id) {
				gs.cities[city].status |= status_capitalizing;
			} else {
				gs.cities[city].status &= !status_capitalizing;
				counts = r#type != City::nothing;
			}
			if counts {
				let shields = gs.cities[city].shields;
				read_order(gs, city, &mut current_type, &mut id_slot);
				let cost = cost_of(gs, city, current_type, id_slot, ask as i32);
				if shields > cost {
					read_order(gs, city, &mut current_type, &mut id_slot);
					let cap = cost_of(gs, city, current_type, id_slot, ask as i32);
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
				City::add_or_remove_tile_yield(gs, city, 0, true);
				for n in 1..area_tiles {
					if City::tile_in_area(gs, city, n) {
						City::add_or_remove_tile_yield(gs, city, n, true);
					}
				}
				City::recompute_food_and_yields(gs, city);
				City::assign_citizens(gs, city, 0);
			}
			if (r#type == improvement && capitalization(gs, id))
				|| (old_type == improvement && capitalization(gs, old_id))
			{
				City::update_food_consumption(gs, city);
				City::recompute_production(gs, city);
				City::recompute_commerce(gs, city);
				City::recompute_happiness(gs, city);
			}
			let weighs = asked && human(gs, city);
			let p = owner as u32 as usize;
			if old_type == improvement {
				if let Some(n) = entry_at(&mut gs.players[p].improvements_ordered, old_id) {
					*n -= 1;
				}
				if weighs && let Some(w) = entry_at(&mut gs.players[p].improvement_weights, old_id)
				{
					*w -= unorder_weight;
				}
			} else if old_type == unit {
				if let Some(n) = entry_at(&mut gs.players[p].units_ordered, old_id) {
					*n -= 1;
				}
				Player::remove_unit_strategies(gs, owner, old_id, 1);
				if weighs && let Some(w) = entry_at(&mut gs.players[p].unit_weights, old_id) {
					*w -= unorder_weight;
				}
			}
			if r#type == improvement {
				if let Some(n) = entry_at(&mut gs.players[p].improvements_ordered, id) {
					*n += 1;
				}
				if weighs && let Some(w) = entry_at(&mut gs.players[p].improvement_weights, id) {
					*w += order_weight;
				}
				gs.cities[city].rally_x = -1;
				gs.cities[city].rally_y = -1;
				if scenario::building(gs, id).characteristics & Building::wonder != 0 {
					cx.ui.wonder_started(cx.gs, cx.es, owner, id);
				}
			} else if r#type == unit {
				if let Some(n) = entry_at(&mut gs.players[p].units_ordered, id) {
					*n += 1;
				}
				Player::add_unit_strategies(gs, owner, id, 1);
				if weighs && let Some(w) = entry_at(&mut gs.players[p].unit_weights, id) {
					*w += order_weight;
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
		let (mut order_type, mut order_id) = (0, 0);
		read_order(cx.gs, city, &mut order_type, &mut order_id);
		let id = order_id;
		let shields = cx.gs.cities[city].shields;
		let extra = cx.gs.cities[city].order_extra_shields();
		let cost = cost_of(cx.gs, city, unit, id, id);
		if (extra + shields).max(0) < cost {
			return;
		}
		if cx.gs.cities[city].population.size <= scenario::unit_type(cx.gs, id).population_cost {
			if cx.gs.cities[city].yields[City::food_surplus as usize] >= 1 {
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
				City::ai_set_production(cx, city, 0);
				return;
			}
		}
		cx.gs.cities[city].status &= !status_10;
		cx.gs.cities[city].extra_shields = 0;
		let kept = shields_left(cx.gs, city);
		cx.gs.cities[city].shields = kept;
		let owner = owner_of(cx.gs, city);
		if human(cx.gs, city)
			&& let Some(w) = entry_at(&mut cx.gs.players[owner as usize].unit_weights, id)
		{
			*w += done_weight;
		}
		let c = &cx.gs.cities[city];
		let (x, y) = (i32::from(c.x), i32::from(c.y));
		if let Some(u) = Player::spawn_unit(
			cx,
			owner,
			id,
			x,
			y,
			none as i32,
			none as i32,
			0,
			0,
			none as i32,
		) {
			let experience = City::unit_experience(cx.gs, city, id).clamp(0, max_experience);
			cx.gs.units[u].experience = experience;
			if scenario::unit_type(cx.gs, id).population_cost > 0 {
				if cx.gs.cities[city].food < 0 {
					cx.gs.cities[city].food = 0;
				}
				let pop_cost = scenario::unit_type(cx.gs, id).population_cost;
				let size = cx.gs.cities[city].population.size;
				let n = if pop_cost < size { pop_cost } else { size };
				let race = player(cx.gs, owner as u32).race;
				let mut removed = City::remove_population(cx, city, n, race, false);
				if removed < n {
					for p in 1..Player::count {
						let owner_now = u32::from(cx.gs.cities[city].owner);
						if p as i32 > cx.gs.game.last_player || p == owner_now {
							continue;
						}
						let race = player(cx.gs, p).race;
						let r = City::remove_population(cx, city, n - removed, race, false);
						if r <= 0 {
							continue;
						}
						removed += r;
						cx.gs.units[u].race = race;
						if cx.gs.cities[city].population.size == 0 {
							let own = usize::from(cx.gs.cities[city].owner);
							cx.gs.players[p as usize].relations[own]
								[Player::abandoned_cities as usize] += 1;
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
					let c = &cx.gs.cities[city];
					let t = map::tile_at(cx.gs, i32::from(c.x), i32::from(c.y));
					let landmass = cx.gs.tiles[t].get_landmass();
					Player::check_elimination(cx, was, i32::from(landmass), 0, false);
					return;
				}
			}
			let c = &cx.gs.cities[city];
			let (rx, ry) = (c.rally_x as i16, c.rally_y as i16);
			if rx != -1 && ry != -1 {
				let mut send = false;
				if scenario::unit_type(cx.gs, cx.gs.units[u].r#type).unit_class == air {
					if Unit::check_rebase_target(cx.gs, u, i32::from(rx), i32::from(ry)) {
						// The original traces "CityProd" here, through a function
						// that returns at once (debug_trace).
						let c = &cx.gs.cities[city];
						let (rx, ry) = (i32::from(c.rally_x as i16), i32::from(c.rally_y as i16));
						Unit::rebase(cx, u, rx, ry);
						send = is_multiplayer(cx.gs);
					}
				} else {
					Unit::set_state(cx, u, state_go_to);
					cx.gs.units[u].goto_x = i32::from(rx);
					cx.gs.units[u].goto_y = i32::from(ry);
					send = is_multiplayer(cx.gs);
				}
				if send {
					Unit::take_turn(cx, u);
					cx.ui.send_unit(cx.gs, cx.es, u, 0);
				}
			}
		}
		if !City::next_in_queue(cx, city) {
			City::ai_set_production(cx, city, 1);
		}
		if !on_screen_player(cx, city) {
			return;
		}
		map_music_next_track(cx);
		if cx.gs.cities[city].governor & governor_10 == governor_10
			|| cx.gs.game.preferences & preference_advisor == 0
			|| is_multiplayer(cx.gs)
		{
			let name = scenario::unit_type(cx.gs, id).name.view().to_vec();
			city_produce_message(cx, city, &name);
		} else {
			City::show_production_done(cx, city, unit, id);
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
		let (mut order_type, mut order_id) = (0, 0);
		read_order(cx.gs, city, &mut order_type, &mut order_id);
		let b = order_id;
		if scenario::building(cx.gs, b).characteristics & Building::wonder != 0
			&& cx.gs.game.wonder_built(b) != 0
		{
			if !human(cx.gs, city) {
				City::take_wonder(cx, city);
				read_order(cx.gs, city, &mut order_type, &mut order_id);
				if order_type != improvement || order_id != b {
					City::do_production(cx, city);
				}
				return;
			}
			City::build_costliest(cx, city);
			if !on_screen_player(cx, city) {
				return;
			}
			if is_multiplayer(cx.gs) {
				read_order(cx.gs, city, &mut order_type, &mut order_id);
				let id = cx.gs.cities[city].id;
				let mp = &mut cx.gs.mp_object;
				mp.deferred_popup = mp_pending_lost_wonder;
				mp.deferred_args[0] = order_id;
				mp.deferred_args[1] = order_type;
				mp.deferred_args[2] = b;
				mp.deferred_args[3] = id;
				return;
			}
			let name = city_name(cx.gs, city);
			text_param(cx, 0, &name);
			link_param(cx, 0, b);
			read_order(cx.gs, city, &mut order_type, &mut order_id);
			let (r#type, id) = (order_type, order_id);
			if r#type == improvement {
				link_param(cx, 1, id);
			} else if r#type == unit {
				let name = scenario::unit_type(cx.gs, id).name.view().to_vec();
				let link = cx.ui.civilopedia_link(id, unit_link_kind) as u32;
				text_param_link(cx.es, 1, &name, link as i32);
			}
			let mut popup = Popup::new(cx, PopupKind::own);
			popup.text(cx, str_wonderchange.get(), -1, None, 0);
			if popup.show(cx) as u32 == 0 {
				cx.gs.zoom_to_city = 1;
			}
			popup.end(cx, PopupEnd::destroy);
			popup.release(cx);
			return;
		}
		let owner = owner_of(cx.gs, city);
		let can_build =
			|gs: &GameState| Player::can_build_improvement(gs, owner, b, false) as u8 != 0;
		if !((!City::has_improvement(cx.gs, city, b, true) && can_build(cx.gs))
			|| (human(cx.gs, city)
				&& cx.gs.cities[city].governor & governor_10 != governor_10
				&& can_build(cx.gs))
			|| City::next_in_queue(cx, city))
		{
			City::ai_set_production(cx, city, 0);
			return;
		}
		let shields = cx.gs.cities[city].shields;
		read_order(cx.gs, city, &mut order_type, &mut order_id);
		let extra = if order_type == improvement {
			cx.gs.cities[city].extra_shields
		} else {
			0
		};
		let cost = cost_of(cx.gs, city, improvement, b, b);
		if (shields + extra).max(0) < cost {
			return;
		}
		cx.gs.cities[city].status &= !status_10;
		let kept = shields_left(cx.gs, city);
		cx.gs.cities[city].shields = kept;
		cx.gs.cities[city].extra_shields = 0;
		if human(cx.gs, city)
			&& let Some(w) = entry_at(&mut cx.gs.players[owner as usize].improvement_weights, b)
		{
			*w += done_weight;
		}
		City::add_or_remove_improvement(cx, city, b, 1, 0);
		if !City::next_in_queue(cx, city) {
			City::ai_set_production(cx, city, 1);
		}
		let own = owner_of(cx.gs, city);
		if own == cx.ui.screen_player() {
			map_music_next_track(cx);
			if cx.gs.cities[city].governor & governor_10 == governor_10 || is_multiplayer(cx.gs) {
				let name = building_name(cx.gs, b);
				city_produce_message(cx, city, &name);
			} else {
				City::show_production_done(cx, city, improvement, b);
			}
			let c = &cx.gs.cities[city];
			let explored =
				cx.gs.tiles[map::tile_at(cx.gs, i32::from(c.x), i32::from(c.y))].explored;
			if tile_on_screen(cx, city) && screen_player_sees(cx, explored) {
				cx.ui.redraw_map();
			}
		} else if scenario::building(cx.gs, b).characteristics & Building::wonder != 0 {
			let mut popup = Popup::new(cx, PopupKind::shared);
			let name = city_name(cx.gs, city);
			text_param(cx, 0, &name);
			let adjective = Player::civ_adjective(cx.gs, own);
			text_param(cx, 1, &adjective);
			link_param(cx, 0, b);
			let network = if is_multiplayer(cx.gs) {
				Popup::not_now
			} else {
				0
			};
			popup.text(cx, str_wonderproduce.get(), -1, None, network);
			popup.show(cx);
			popup.release(cx);
		} else if scenario::building(cx.gs, b).spaceship_part != -1
			&& player(cx.gs, cx.ui.screen_player() as u32).spy[own as usize] != 0
		{
			let noun = Player::civ_noun(cx, own);
			text_param(cx, 0, &noun);
			let name = building_name(cx.gs, b);
			text_param(cx, 1, &name);
			cx.ui.notice(
				cx.gs,
				cx.es,
				str_their_spaceship_part.get(),
				NoticeAction::none,
			);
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
	pub fn add_or_remove_improvement(cx: &mut Cx<'_>, city: CityRef, b: i32, add: u32, quiet: u32) {
		// A text reader and a surface the original makes in its frame and
		// never uses; the surface's constructor and destructor still run
		// around the rest (the reader's touch nothing).
		let unused_surface = cx.ui.frame_surface(cx.gs, cx.es);
		City::add_or_remove(cx, city, b, add, quiet);
		cx.ui.end_frame_surface(cx.gs, cx.es, unused_surface);
	}

	fn add_or_remove(cx: &mut Cx<'_>, city: CityRef, b: i32, add: u32, quiet: u32) {
		let owner = owner_of(cx.gs, city);
		let p = owner as u32 as usize;
		if add != 0 {
			let part = scenario::building(cx.gs, b).spaceship_part;
			if part != -1 {
				if let Some(n) = entry_at(&mut cx.gs.players[p].spaceship_parts, part) {
					*n += 1;
				}
				if quiet as u8 == 0 && on_screen_player(cx, city) && !is_multiplayer(cx.gs) {
					cx.ui.spaceship_changed(cx.gs, cx.es, false);
				}
				return;
			}
			if scenario::building(cx.gs, b).flags & Building::center_of_empire != 0 {
				let capital = find_city(cx.gs, player(cx.gs, owner as u32).capital);
				if let Some(capital) = capital
					&& City::has_improvement(cx.gs, capital, b, false)
				{
					City::add_or_remove_improvement(cx, capital, b, 0, 0);
				}
				Player::set_capital(cx, owner, Some(city));
			}
			let gs = &mut *cx.gs;
			gs.cities[city].improvements.set(b, true);
			gs.cities[city].improvements_too.set(b, true);
			{
				// The turn's date, a local of the frame that ends here.
				let date = Date::new_at_turn(gs, frame_place(), gs.game.turn);
				let year = if date.year != 0 { date.year } else { 1 };
				let c = &mut gs.cities[city];
				let civ = i32::from(c.owner);
				if let Some(e) = c
					.buildings
					.entries
					.as_mut()
					.and_then(|e| e.get_mut(b as u32 as usize))
				{
					e.year = year;
					e.civ = civ;
					e.culture = 0;
				}
			}
			if let Some(n) = entry_at(&mut gs.players[p].building_counts, b) {
				*n += 1;
			}
			let upkeep = gs.cities[city].upkeep;
			let maintenance = City::improvement_maintenance(gs, city, b);
			gs.cities[city].upkeep = maintenance + upkeep;
			let pollution = scenario::building(gs, b).pollution;
			gs.cities[city].pollution += pollution;
			let id = gs.cities[city].id;
			if scenario::building(gs, b).characteristics & Building::wonder != 0 {
				gs.game.set_wonder_city(b, id);
				gs.game.set_wonder_built(b, 1);
				let c = &gs.cities[city];
				let (x, y) = (i32::from(c.x), i32::from(c.y));
				let name = building_name(gs, b);
				Replay::add(gs, replay_wonder, owner, x, y, Some(&name), 0);
				if scenario::building(gs, b).wonder_flags & Building::pays_trade_maintenance != 0 {
					Player::recompute_maintenance(gs, owner);
				}
			}
			if scenario::building(gs, b).characteristics & Building::small_wonder != 0
				&& let Some(at) = entry_at(&mut gs.players[p].small_wonder_cities, b)
			{
				*at = id;
			}
			if scenario::building(gs, b).flags & Building::replaces_other_buildings != 0 {
				let mut other = 0;
				while other < cx.gs.scenario.building_count {
					let gs = &*cx.gs;
					let o = scenario::building(gs, other);
					let replaced = o.flags & Building::replaces_other_buildings != 0
						&& other != b
						&& City::has_improvement(gs, city, other, false)
						&& o.characteristics & (Building::wonder | Building::small_wonder) == 0
						&& o.flags
							& (Building::center_of_empire
								| Building::allows_city_level_2
								| Building::allows_city_level_3)
							== 0;
					if replaced {
						let gs = &mut *cx.gs;
						let gold = City::improvement_gold(gs, city, other);
						let pl = &mut gs.players[p];
						let total = gold + pl.gold_rest + pl.gold_key;
						pl.set_treasury(total);
						if City::can_take_outside_shields(gs, city, 0) {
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
					other += 1;
				}
			}
			let kinds = scenario::building(cx.gs, b).characteristics;
			if kinds & (Building::wonder | Building::small_wonder) != 0
				&& quiet as u8 == 0
				&& on_screen_player(cx, city)
			{
				if is_multiplayer(cx.gs) {
					let mut popup = Popup::new(cx, PopupKind::shared);
					let name = building_name(cx.gs, b);
					text_param(cx, 0, &name);
					let own = city_name(cx.gs, city);
					text_param(cx, 1, &own);
					popup.text(
						cx,
						str_mp_wonder_completion.get(),
						none as i32,
						None,
						Popup::not_now,
					);
					popup.show(cx);
					popup.release(cx);
				} else {
					cx.ui.wonder_movie(cx.gs, cx.es, b, city);
				}
			}
			if scenario::building(cx.gs, b).characteristics & Building::wonder != 0 {
				let gs = &mut *cx.gs;
				if gs.game.flags & rules_wonder_score != 0 {
					let multiplier = gs.game.unknown_340[5];
					let cost = scenario::building(gs, b).cost;
					let pl = &mut gs.players[p];
					pl.victory_points[0] += cost * multiplier;
					pl.unknown_15b8[0] += cost * multiplier;
				}
				Player::wonder_golden_age(cx, owner);
			}
			if scenario::building(cx.gs, b).wonder_flags & Building::two_free_advances != 0 {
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
						if !Player::can_research(cx.gs, owner, t) || (last != -1 && last == t) {
							j += 1;
							techs = cx.gs.scenario.tech_count;
							continue;
						}
						last = t;
						// This wonder gives the advance without a civilization
						// source.
						let pl = &mut cx.gs.players[p];
						pl.tech_acquired_pending = 0;
						pl.tech_acquired_first_source.data_mut()[0] = 0;
						pl.tech_acquired_second_source.data_mut()[0] = 0;
						pl.acquired_tech = -1;
						if is_multiplayer(cx.gs) {
							cx.ui
								.unlock_technology(cx.gs, cx.es, owner, t, 0, quiet as u8, 1);
						} else {
							Player::unlock_technology(cx, owner, t, 0, quiet, 1);
						}
						break;
					}
				}
			}
		} else {
			let gs = &mut *cx.gs;
			gs.cities[city].improvements.set(b, false);
			if let Some(count) = entry_at(&mut gs.players[p].building_counts, b)
				&& *count > 0
			{
				*count -= 1;
			}
			let upkeep = gs.cities[city].upkeep;
			let maintenance = City::improvement_maintenance(gs, city, b);
			gs.cities[city].upkeep = upkeep - maintenance;
			let pollution = scenario::building(gs, b).pollution;
			gs.cities[city].pollution -= pollution;
			if scenario::building(gs, b).characteristics & Building::wonder != 0 {
				gs.game.set_wonder_city(b, none as i32);
			}
			if scenario::building(gs, b).characteristics & Building::small_wonder != 0
				&& let Some(at) = entry_at(&mut gs.players[p].small_wonder_cities, b)
			{
				*at = -1;
			}
			if scenario::building(gs, b).wonder_flags & Building::pays_trade_maintenance != 0 {
				Player::recompute_maintenance(gs, owner);
			}
		}

		let bldg = scenario::building(cx.gs, b);
		if bldg.flags & (Building::allows_water_trade | Building::allows_air_trade) != 0
			|| bldg.wonder_flags & Building::safe_sea_travel != 0
		{
			TradeNet::recompute_city_connections(cx, 0);
		}
		let gs = &mut *cx.gs;
		let bldg = scenario::building(gs, b);
		if bldg.gain_in_every_city != -1 || bldg.gain_on_continent != -1 {
			Player::recompute_auto_improvements(gs, owner);
			Player::recompute_maintenance(gs, owner);
			Player::recompute_gains(gs, owner);
		}
		let bldg = scenario::building(gs, b);
		if bldg.flags & Building::center_of_empire != 0
			|| bldg.small_wonder_flags & Building::reduces_corruption != 0
		{
			Player::recompute_economy(gs, owner);
		}
		let bldg = scenario::building(gs, b);
		if bldg.flags & Building::water_yields != 0
			|| bldg.wonder_flags & Building::trade_in_tiles != 0
		{
			sum_tiles(gs, city, true);
			recompute_food(gs, city, false);
		}
		recompute_food(gs, city, true);
		if scenario::building(gs, b).culture > 0 {
			gs.cities[city].culture_income = 0;
			let mut other = 0;
			while other < gs.scenario.building_count {
				if City::has_improvement(gs, city, other, true) {
					let tech = scenario::building(gs, other).obsolete_by;
					let skip = tech >= 0
						&& Player::has_tech(gs, owner, tech)
						&& scenario::building(gs, other).characteristics & Building::wonder == 0;
					if !skip {
						let income = gs.cities[city].culture_income;
						let points =
							crate::player::Culture::building_points(gs, owner, other, city);
						let sum = points + income;
						gs.cities[city].culture_income = if sum <= 0 { 0 } else { sum };
					}
				}
				other += 1;
			}
		}
	}

	/// Grows by `count` citizens of a race (the owner's for -1): each joins
	/// the list, and the city's yields and happiness are recomputed, as
	/// recompute_yields_and_happiness does but for its tests of the tiles and
	/// its count of the citizens who do not eat. The new citizen's id is a
	/// local.
	pub fn add_population(gs: &mut GameState, city: CityRef, count: i32, race: i32) {
		for _ in 0..count {
			if gs.cities[city].population.size >= largest_size {
				return;
			}
			let mut z_id = 0;
			let c = &mut gs.cities[city];
			let Some(z) = c.citizens.add(&mut gs.citizens, Some(&mut z_id)) else {
				continue;
			};
			let nationality = if race == -1 {
				player(gs, u32::from(gs.cities[city].owner)).race
			} else {
				race
			};
			let id = gs.cities[city].id;
			crate::city::Citizen::init(gs, z, z_id, id, nationality);
			let c = &mut gs.cities[city];
			let size = c.population.size;
			c.population.size = if size + 1 >= i32::MAX {
				i32::MAX
			} else {
				size + 1
			};
			sum_tiles(gs, city, false);
			recompute_food(gs, city, false);
			City::assign_citizens(gs, city, 0);
		}
	}

	/// Its production's turn (0x004b9950). Making capitalization, it keeps
	/// no shields (or the negative cost of its order) and, its queue empty,
	/// the AI chooses its next order where its owner is not a person or its
	/// governor lets it. Else it adds its net shields toward its order, up to
	/// the order's cost; an improvement also gets its citizens' construction,
	/// and what is done is made. A city of no order has its extra shields
	/// dropped and the AI choose. The order is read into locals.
	pub fn do_production(cx: &mut Cx<'_>, city: CityRef) {
		let (mut type_at, mut id_at) = (0, 0);
		if cx.gs.cities[city].status & status_capitalizing != 0 {
			let kept = shields_left(cx.gs, city);
			cx.gs.cities[city].shields = kept;
			if City::next_in_queue(cx, city) {
				return;
			}
			if human(cx.gs, city) && cx.gs.cities[city].governor & governor_10 != governor_10 {
				return;
			}
			City::ai_set_production(cx, city, 1);
			return;
		}
		let net = cx.gs.cities[city].yields[City::shields_net as usize];
		if net > 0 {
			let gs = &mut *cx.gs;
			let total = gs.cities[city].shields + net;
			read_order(gs, city, &mut type_at, &mut id_at);
			// The original's switch takes none (0, cost 0: 0x004b9a6a), an
			// improvement and a unit, and for any other kind reads a local
			// nothing set (0x004b9a6e). The game's own code makes no other
			// kind, but a save's city record gives it unchecked
			// (CityBase::read's first block); any other order kind costs
			// nothing.
			let (r#type, id) = (type_at, id_at);
			let cost = if r#type == improvement || r#type == unit {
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
			City::nothing => {
				cx.gs.cities[city].extra_shields = 0;
				City::ai_set_production(cx, city, 0);
			}
			improvement => {
				let built = construction(cx.gs, city);
				cx.gs.cities[city].extra_shields += built;
				City::add_building_if_done(cx, city);
			}
			unit => City::spawn_unit_if_done(cx, city),
			_ => {}
		}
	}
}
