//! An AI city's turn: the sale of the improvements that a better one
//! replaces (its slot 0x14), and its defence, drafts, rushes and upgrades of
//! its order (slot 0x18).

use crate::ai::ai_movement::strategy;
use crate::ai::ai_player::landmass_entry;
use crate::biq::government::GovernmentType;
use crate::city::{Citizen, City, CityOrder, CityRef};
use crate::map::map::neighbor_offset;
use crate::map::occupancy::{combat_occupier_at, count_units_at};
use crate::player::Leader;
use crate::state::units::Stack;
use crate::state::{Cx, GameState, find_unit, player, scenario};
use crate::unit::Unit;

fn government_of(gs: &GameState, owner: i32) -> &GovernmentType {
	scenario::government(gs, player(gs, owner as u32).government)
}

/// The fields of an improvement's record that `beats` weighs.
#[derive(Clone, Copy, Default)]
struct Weighed {
	flags: u32,
	production: i32,
	maintenance: i32,
	pollution: i32,
}

fn weighed(gs: &GameState, building_id: i32) -> Weighed {
	let building = scenario::building(gs, building_id);
	Weighed {
		flags: building.flags,
		production: building.production,
		maintenance: building.maintenance,
		pollution: building.pollution,
	}
}

/// Whether an improvement beats the best by production (`production`, 0 for
/// an obsolete one), then the lower maintenance, then the lower pollution.
fn beats(production: i32, r: Weighed, best: Weighed) -> bool {
	if production != best.production {
		return production > best.production;
	}
	if r.maintenance != best.maintenance {
		return r.maintenance < best.maintenance;
	}
	r.pollution < best.pollution
}

impl City {
	/// Its slot 0x18. Where an enemy holds a tile of its landmass near it
	/// (within 80 tiles, 48 where it has a defender of filter 3): its units of
	/// strategy 19 may upgrade, it drafts while it lacks defenders, builds its
	/// best defender (or attacker where its landmass has few of strategy 0)
	/// unless it has twice its cost in shields and a unit of filter 6, rushes
	/// its order as the government's hurrying lets it, and lets its defenders
	/// and attackers upgrade. Then it rushes a unit needed for a flag
	/// and builds the type its unit order upgrades to, and rushes an order
	/// that pays to rush, by the reason (city_hurry's argument) that it pays
	/// for.
	pub fn ai_base_manage(cx: &mut Cx<'_>, city: CityRef) {
		let (cx_, cy_) = {
			let city_data = &cx.gs.cities[city];
			(i32::from(city_data.x), i32::from(city_data.y))
		};
		let own = i32::from(cx.gs.cities[city].owner);
		let land = {
			let gs = &*cx.gs;
			gs.tiles[gs.scenario.map.tile_at(gs, cx_, cy_)].continent()
		};
		let sea = City::largest_adjacent_sea(cx.gs, city);
		let at = |gs: &mut GameState, filter: u32, a: i32, b: i32, d: i32| {
			count_units_at(gs, cx_, cy_, filter, a, b, d)
		};
		let wanted = |gs: &mut GameState| City::ai_min_defenders(gs, city);
		let turns =
			|gs: &mut GameState, order: &mut CityOrder| City::order_turns(gs, city, order, true);
		// Whether the government's hurrying by population (1) is held back by
		// the unhappiness that rushing left: `per` (or `with` where it has
		// entertainers) times the turns of unhappiness a citizen rushed leaves.
		let unrest = |gs: &mut GameState, with: i32, per: i32| {
			if government_of(gs, own).hurrying != 1 {
				return false;
			}
			let turns_left = gs.cities[city].rush_unhappy_turns;
			let penalty = gs.scenario.rules.hurry_turn_penalty;
			let entertainer = City::best_specialist_for(gs, city, 0);
			let has = City::num_specialists_of_type(gs, city, entertainer) != 0;
			turns_left >= (if has { with } else { per }) * penalty
		};
		// The units on its tile of a strategy, each told by its slot 0x44 that
		// it may upgrade.
		let upgrade = |cx: &mut Cx<'_>, s: i32| {
			if !cx.gs.scenario.map.in_bounds(cx_, cy_) {
				return;
			}
			let mut next = 0;
			let mut walk = Stack { next: &mut next };
			let tile = cx.gs.scenario.map.tile_at(cx.gs, cx_, cy_);
			let mut id = walk.first(cx.gs, tile);
			while id != -1 {
				if let Some(unit_ref) = find_unit(cx.gs, id) {
					let unit = &cx.gs.units[unit_ref];
					if unit.x == cx_ && unit.y == cy_ && strategy(cx.gs, unit.r#type, s) {
						Unit::ai_upgrade(cx, unit_ref);
					}
				}
				id = walk.after(cx.gs);
			}
		};

		let gs = &mut *cx.gs;
		let tiles = if at(gs, 3, 1, -1, -1) != 0 { 49 } else { 81 };
		let threat = (1..tiles).any(|k| {
			let (dx, dy) = neighbor_offset(k);
			let map = &gs.scenario.map;
			let x = map.wrap_x(cx_ + dx);
			let y = map.wrap_y(cy_ + dy);
			if !map.in_bounds(x, y) || gs.tiles[map.tile_at(gs, x, y)].continent() != land {
				return false;
			}
			let holder = combat_occupier_at(gs, x, y, own, true);
			if holder == -1 {
				return false;
			}
			let hostile = if gs.game.flags & 0x400 != 0 {
				holder != own
			} else {
				player(gs, own as u32).at_war[holder as usize] != 0
			};
			hostile && holder != 0
		});
		upgrade(cx, 19);
		if threat {
			while at(cx.gs, 3, 1, -1, -1) < wanted(cx.gs)
				&& City::can_draft_citizen(cx.gs, city, None)
				&& City::draft_citizen(cx, city)
			{}
			let mut best = City::ai_best_defensive_land_unit(cx.gs, city, false, true);
			if best != -1 {
				let defenders = if strategy(cx.gs, best, 1) {
					at(cx.gs, 3, 1, -1, -1)
				} else {
					at(cx.gs, 6, -1, 0, -1)
				};
				let mut build = defenders < wanted(cx.gs);
				if !build {
					let cities = landmass_entry(
						player(cx.gs, own as u32).cities_on_landmass.as_deref(),
						i32::from(land),
						0,
					);
					let attackers =
						Leader::ai_num_units_with_plan_on_continent(cx.gs, own, 0, i32::from(land));
					if attackers < cities * 2 + 1 {
						best = City::ai_best_offensive_land_unit(cx.gs, city);
						build = true;
					} else {
						build = defenders < wanted(cx.gs) + 1;
					}
				}
				if build && best != -1 {
					let shields = cx.gs.cities[city].shields;
					let cost = Leader::unit_cost(cx.gs, own, best, false);
					if shields < cost * 2 || at(cx.gs, 6, -1, 0, -1) == 0 {
						City::set_production(cx, city, City::UNIT, best, 0);
					}
				}
				let rush = defenders < wanted(cx.gs)
					|| (cx.gs.cities[city].shields > 0 && !unrest(cx.gs, 2, 8));
				if rush {
					let mut order = cx.gs.cities[city].order;
					if turns(cx.gs, &mut order) > 1 {
						City::hurry_production(cx, city, 1);
					}
				}
			}
			upgrade(cx, 1);
			upgrade(cx, 0);
		}

		let mut order = cx.gs.cities[city].order;
		if order.r#type == City::UNIT {
			let (mut flag_count, mut needs_flag_defenders, mut needs_flag_transports) = (0, 0, 0);
			if City::ai_needs_treasure_guards(
				cx.gs,
				city,
				&mut flag_count,
				&mut needs_flag_defenders,
				&mut needs_flag_transports,
			) && turns(cx.gs, &mut order) > 1
				&& City::ai_good_for_treasure_watch(cx.gs, None, order.id)
			{
				City::hurry_production(cx, city, 2);
			}
			let id = order.id;
			if !scenario::unit_type(cx.gs, id).has_ability(0xf)
				|| player(cx.gs, own as u32).golden_age_end != -1
			{
				let mut prototype = scenario::unit_type(cx.gs, id).upgrade_to;
				while prototype != -1 {
					if City::can_build_unit(cx.gs, city, prototype, true, false) {
						City::set_production(cx, city, City::UNIT, prototype, 0);
						break;
					}
					prototype = scenario::unit_type(cx.gs, prototype).upgrade_to;
				}
			}
		}

		if cx.gs.cities[city].shields_toward_order() <= 0 {
			return;
		}
		if unrest(cx.gs, 1, 4) {
			return;
		}
		let mut order = cx.gs.cities[city].order;
		let id = order.id;
		let r#type = order.r#type;
		if r#type == City::IMPROVEMENT {
			if scenario::building(cx.gs, id).flags & 2 != 0
				&& Leader::num_civs_at_war_with(cx.gs, own, true) > 0
				&& turns(cx.gs, &mut order) > 2
			{
				return City::hurry_production(cx, city, 8);
			}
			if scenario::building(cx.gs, id).culture > 0
				&& cx.gs.cities[city].culture_income == 0
				&& turns(cx.gs, &mut order) > 2
			{
				return City::hurry_production(cx, city, 4);
			}
			if City::requires_improvement_to_grow(cx.gs, city) == order.id
				&& turns(cx.gs, &mut order) > 3
			{
				return City::hurry_production(cx, city, 3);
			}
			if scenario::building(cx.gs, id).flags & 0x300000 != 0
				&& (!City::reaches_capital(cx.gs, city)
					|| cx.gs.cities[city].id == player(cx.gs, own as u32).capital)
				&& turns(cx.gs, &mut order) > 3
			{
				return City::hurry_production(cx, city, 5);
			}
			if scenario::building(cx.gs, id).culture > 0
				&& cx.gs.cities[city].culture_income <= scenario::building(cx.gs, id).culture * 2
				&& turns(cx.gs, &mut order) > 4
			{
				return City::hurry_production(cx, city, 4);
			}
			if scenario::building(cx.gs, id).happy > 0
				&& City::citizens_in_mood(cx.gs, city, Citizen::UNHAPPY) > 0
				&& turns(cx.gs, &mut order) > 4
			{
				return City::hurry_production(cx, city, 6);
			}
			let building = scenario::building(cx.gs, id);
			if building.flags & 0x16 == 0
				&& building.flags & 0x3800500 == 0
				&& building.culture <= 0
				&& building.production <= 0
				&& building.happy <= 0
			{
				return;
			}
			if turns(cx.gs, &mut order) <= 6 {
				return;
			}
			if government_of(cx.gs, own).hurrying == 2 {
				let mut reserve = player(cx.gs, own as u32).city_count * 16;
				let wonders = Leader::count_wonders_with_small_flag(cx.gs, own, 8, None);
				if wonders > 0 {
					reserve += 1000 / wonders;
				}
				let leader = player(cx.gs, own as u32);
				if leader.gold_rest + leader.gold_key <= reserve {
					return;
				}
			}
			return City::hurry_production(cx, city, 0);
		}
		if r#type != City::UNIT {
			return;
		}
		if strategy(cx.gs, id, 0) || strategy(cx.gs, id, 1) {
			let best = City::ai_best_defensive_land_unit(cx.gs, city, false, false);
			if best != order.id && best != -1 {
				return;
			}
			let defenders = at(cx.gs, 3, 1, -1, -1);
			if defenders >= wanted(cx.gs) {
				return;
			}
			if turns(cx.gs, &mut order) > if defenders <= 0 { 1 } else { 4 } {
				City::hurry_production(cx, city, 1);
			}
			return;
		}
		if strategy(cx.gs, id, 10) {
			if sea != cx.gs.scenario.map.largest_sea {
				return;
			}
			let gs = &mut *cx.gs;
			let transports = (0..=gs.unit_list.last).any(|i| {
				find_unit(gs, i).is_some_and(|u| {
					gs.units[u].owner == own
						&& strategy(gs, gs.units[u].r#type, 10)
						&& Unit::ai_water_continent(gs, u) == gs.scenario.map.largest_sea
				})
			});
			if transports {
				return;
			}
			if turns(cx.gs, &mut order) > 2 {
				City::hurry_production(cx, city, 7);
			}
			return;
		}
		if !strategy(cx.gs, id, 8) || sea != cx.gs.scenario.map.largest_sea {
			return;
		}
		let ships = Leader::ai_num_unprotected_units_with_plan_on_continent(cx.gs, own, 0xb, sea)
			+ Leader::ai_num_unprotected_units_with_plan_on_continent(cx.gs, own, 10, sea);
		if ships > 0 && turns(cx.gs, &mut order) > 1 {
			City::hurry_production(cx, city, 0);
		}
	}

	/// Its slot 0x14: of the improvements of flag 0x2000 (production), the
	/// best it has only from elsewhere (a wonder's), and those it has itself
	/// and may lose that do no better sold.
	pub fn ai_base_scrap(cx: &mut Cx<'_>, city: CityRef) {
		let count = cx.gs.scenario.building_count;
		let mut best = Weighed::default();
		for b in 0..count {
			let r = weighed(cx.gs, b);
			if r.flags & 0x2000 == 0
				|| !City::has_improvement(cx.gs, city, b, true)
				|| City::has_improvement(cx.gs, city, b, false)
			{
				continue;
			}
			let p = if City::improvement_obsolete(cx.gs, city, b) {
				0
			} else {
				r.production
			};
			if beats(p, r, best) {
				best = r;
			}
		}
		for b in 0..count {
			let r = weighed(cx.gs, b);
			if r.flags & 0x2000 == 0 || !City::has_unprotected_improvement(cx.gs, city, b) {
				continue;
			}
			let p = if City::improvement_obsolete(cx.gs, city, b) {
				0
			} else {
				r.production
			};
			if !beats(p, r, best) {
				City::sell_improvement(cx, city, b, 1);
			}
		}
	}
}
