//! An AI city's turn: the sale of the improvements that a better one
//! replaces (its slot 0x14), and its defence, drafts, rushes and upgrades of
//! its order (slot 0x18).

use crate::ai::ai_movement::strategy;
use crate::ai::ai_player::landmass_entry;
use crate::biq::government::Government;
use crate::city::{City, CityOrder, CityRef};
use crate::map::map::neighbor_offset;
use crate::map::occupancy::{combat_occupier_at, count_units_at};
use crate::player::Player;
use crate::state::units::Stack;
use crate::state::{Cx, GameState, find_unit, player, scenario};
use crate::unit::Unit;

fn government_of(gs: &GameState, owner: i32) -> &Government {
	scenario::government(gs, player(gs, owner as u32).government)
}

/// The fields of an improvement's record that `beats` weighs.
#[derive(Clone, Copy)]
struct Weighed {
	flags: u32,
	production: i32,
	maintenance: i32,
	pollution: i32,
}

fn weighed(gs: &GameState, b: i32) -> Weighed {
	let r = scenario::building(gs, b);
	Weighed {
		flags: r.flags,
		production: r.production,
		maintenance: r.maintenance,
		pollution: r.pollution,
	}
}

/// Whether an improvement beats the best by production (0 for an obsolete
/// one), then the lower maintenance, then the lower pollution.
fn beats(
	production: i32,
	r: Weighed,
	best_production: i32,
	best_maintenance: i32,
	best_pollution: i32,
) -> bool {
	if production != best_production {
		return production > best_production;
	}
	if r.maintenance != best_maintenance {
		return r.maintenance < best_maintenance;
	}
	r.pollution < best_pollution
}

impl City {
	/// Its slot 0x18. Where an enemy holds a tile of its landmass near it
	/// (within 80 tiles, 48 where it has a defender of filter 3): its units of
	/// strategy 19 may upgrade, it drafts while it lacks defenders, builds its
	/// best defender (or attacker where its landmass has few of strategy 0)
	/// unless it has twice its cost in shields and a unit of filter 6, rushes
	/// its order as the government's hurrying lets it, and lets its defenders
	/// and attackers upgrade. Then it rushes a unit that slot 0x68 asks for
	/// and builds the type its unit order upgrades to, and rushes an order
	/// that pays to rush, by the reason (city_hurry's argument) that it pays
	/// for.
	pub fn ai_manage(cx: &mut Cx<'_>, city: CityRef) {
		let mut walk_storage: i32 = 0;
		let mut dy: i32 = 0;
		let mut dx: i32 = 0;
		let mut order = CityOrder::default();
		let (cx_, cy_) = {
			let c = &cx.gs.cities[city];
			(i32::from(c.x), i32::from(c.y))
		};
		let own = i32::from(cx.gs.cities[city].owner);
		let land = {
			let gs = &*cx.gs;
			gs.tiles[gs.scenario.map.tile_at(gs, cx_, cy_)].get_landmass()
		};
		let sea = City::largest_adjacent_sea(cx.gs, city);
		let at = |gs: &mut GameState, filter: u32, a: i32, b: i32, d: i32| {
			count_units_at(gs, cx_, cy_, filter, a, b, d)
		};
		let wanted = |gs: &mut GameState| City::defenders_wanted(gs, city);
		let turns =
			|gs: &mut GameState, order: &mut CityOrder| City::order_turns(gs, city, order, true);
		let read_order = |gs: &GameState, order: &mut CityOrder| {
			order.r#type = gs.cities[city].order.r#type;
			order.id = gs.cities[city].order.id;
		};
		// Whether the government's hurrying by population (1) is held back by
		// the unhappiness that rushing left: `per` (or `with` where it has
		// entertainers) times the turns of unhappiness a citizen rushed leaves.
		let unrest = |gs: &mut GameState, with: i32, per: i32| {
			if government_of(gs, own).hurrying != 1 {
				return false;
			}
			let turns_left = gs.cities[city].rush_unhappy_turns;
			let penalty = gs.scenario.rules.hurry_turn_penalty;
			let entertainer = City::best_specialist(gs, city, 0);
			let has = City::specialists_of(gs, city, entertainer) as u32 != 0;
			turns_left >= (if has { with } else { per }) * penalty
		};
		// The units on its tile of a strategy, each told by its slot 0x44 that
		// it may upgrade.
		let upgrade = |cx: &mut Cx<'_>, walk_storage: &mut i32, s: i32| {
			if !cx.gs.scenario.map.in_bounds(cx_, cy_) {
				return;
			}
			let mut walk = Stack { next: walk_storage };
			let tile = cx.gs.scenario.map.tile_at(cx.gs, cx_, cy_);
			let mut id = walk.first(cx.gs, tile);
			while id != -1 {
				if let Some(u) = find_unit(cx.gs, id) {
					let unit = &cx.gs.units[u];
					if unit.x == cx_ && unit.y == cy_ && strategy(cx.gs, unit.r#type, s) {
						Unit::ai_upgrade(cx, u);
					}
				}
				id = walk.after(cx.gs);
			}
		};

		let mut threat = false;
		{
			let gs = &mut *cx.gs;
			let tiles = if at(gs, 3, 1, -1, -1) != 0 { 49 } else { 81 };
			for k in 1..tiles {
				neighbor_offset(k, &mut dx, &mut dy);
				let map = &gs.scenario.map;
				let x = map.wrap_x(cx_ + dx);
				let y = map.wrap_y(cy_ + dy);
				if x < 0 || x >= map.width || y < 0 || y >= map.height {
					continue;
				}
				if gs.tiles[map.tile_at(gs, x, y)].get_landmass() != land {
					continue;
				}
				let holder = combat_occupier_at(gs, x, y, own, true);
				if holder == -1 {
					continue;
				}
				let hostile = if gs.game.flags & 0x400 != 0 {
					holder != own
				} else {
					player(gs, own as u32).at_war[holder as usize] != 0
				};
				if hostile && holder != 0 {
					threat = true;
				}
			}
		}
		upgrade(cx, &mut walk_storage, 19);
		if threat {
			while at(cx.gs, 3, 1, -1, -1) < wanted(cx.gs) {
				if !City::can_draft(cx.gs, city, None) {
					break;
				}
				if !City::draft(cx, city) {
					break;
				}
			}
			let mut best = City::best_defender(cx.gs, city, 0, 1);
			if best != -1 {
				let defenders = if strategy(cx.gs, best, 1) {
					at(cx.gs, 3, 1, -1, -1)
				} else {
					at(cx.gs, 6, -1, 0, -1)
				};
				let mut build = defenders < wanted(cx.gs);
				if !build {
					let cities = landmass_entry(
						&player(cx.gs, own as u32).cities_on_landmass,
						i32::from(land),
						0,
					);
					let attackers =
						Player::strategy_units_on(cx.gs, own, 0, i32::from(land)) as u32 as i32;
					if attackers < cities * 2 + 1 {
						best = City::best_attacker(cx.gs, city);
						build = true;
					} else {
						build = defenders < wanted(cx.gs) + 1;
					}
				}
				if build && best != -1 {
					let shields = cx.gs.cities[city].shields;
					let cost = Player::unit_cost(cx.gs, own, best, false);
					if shields < cost * 2 || at(cx.gs, 6, -1, 0, -1) == 0 {
						City::set_production(cx, city, City::unit, best, 0);
					}
				}
				let mut rush = true;
				if defenders >= wanted(cx.gs) {
					if cx.gs.cities[city].shields <= 0 {
						rush = false;
					} else if unrest(cx.gs, 2, 8) {
						rush = false;
					}
				}
				if rush {
					read_order(cx.gs, &mut order);
					if turns(cx.gs, &mut order) > 1 {
						City::hurry(cx, city, 1);
					}
				}
			}
			upgrade(cx, &mut walk_storage, 1);
			upgrade(cx, &mut walk_storage, 0);
		}

		read_order(cx.gs, &mut order);
		if order.r#type == City::unit {
			let mut ask_count: i32 = 0;
			let mut ask_a: u8 = 0;
			let mut ask_b: u8 = 0;
			if City::flag_needs(cx.gs, city, &mut ask_count, &mut ask_a, &mut ask_b) != 0
				&& turns(cx.gs, &mut order) > 1
				&& City::counts_unit(cx.gs, city, None, order.id) != 0
			{
				City::hurry(cx, city, 2);
			}
			let id = order.id;
			if !scenario::unit_type(cx.gs, id).has_ability(0xf)
				|| player(cx.gs, own as u32).golden_age_end != -1
			{
				let mut u = scenario::unit_type(cx.gs, id).upgrade_to;
				while u != -1 {
					if City::can_build_unit(cx.gs, city, u, true, 0, 0) {
						City::set_production(cx, city, City::unit, u, 0);
						break;
					}
					u = scenario::unit_type(cx.gs, u).upgrade_to;
				}
			}
		}

		if cx.gs.cities[city].shields_toward_order() <= 0 {
			return;
		}
		if unrest(cx.gs, 1, 4) {
			return;
		}
		read_order(cx.gs, &mut order);
		let id = order.id;
		let r#type = order.r#type;
		if r#type == City::improvement {
			if scenario::building(cx.gs, id).flags & 2 != 0
				&& Player::war_count(cx.gs, own, true) > 0
				&& turns(cx.gs, &mut order) > 2
			{
				return City::hurry(cx, city, 8);
			}
			if scenario::building(cx.gs, id).culture > 0
				&& cx.gs.cities[city].culture_income == 0
				&& turns(cx.gs, &mut order) > 2
			{
				return City::hurry(cx, city, 4);
			}
			if City::requires_improvement_to_grow(cx.gs, city) == order.id
				&& turns(cx.gs, &mut order) > 3
			{
				return City::hurry(cx, city, 3);
			}
			if scenario::building(cx.gs, id).flags & 0x300000 != 0
				&& (!City::reaches_capital(cx.gs, city)
					|| cx.gs.cities[city].id == player(cx.gs, own as u32).capital)
				&& turns(cx.gs, &mut order) > 3
			{
				return City::hurry(cx, city, 5);
			}
			if scenario::building(cx.gs, id).culture > 0
				&& cx.gs.cities[city].culture_income <= scenario::building(cx.gs, id).culture * 2
				&& turns(cx.gs, &mut order) > 4
			{
				return City::hurry(cx, city, 4);
			}
			if scenario::building(cx.gs, id).happy > 0
				&& City::citizens_in_mood(cx.gs, city, 2) > 0
				&& turns(cx.gs, &mut order) > 4
			{
				return City::hurry(cx, city, 6);
			}
			let b = scenario::building(cx.gs, id);
			if b.flags & 0x16 == 0
				&& b.flags & 0x3800500 == 0
				&& b.culture <= 0
				&& b.production <= 0
				&& b.happy <= 0
			{
				return;
			}
			if turns(cx.gs, &mut order) <= 6 {
				return;
			}
			if government_of(cx.gs, own).hurrying == 2 {
				let mut reserve = player(cx.gs, own as u32).city_count * 16;
				let wonders = Player::count_wonders_with_small_flag(cx.gs, own, 8, None);
				if wonders > 0 {
					reserve += 1000 / wonders;
				}
				let p = player(cx.gs, own as u32);
				if p.gold_rest + p.gold_key <= reserve {
					return;
				}
			}
			return City::hurry(cx, city, 0);
		}
		if r#type != City::unit {
			return;
		}
		if strategy(cx.gs, id, 0) || strategy(cx.gs, id, 1) {
			let best = City::best_defender(cx.gs, city, 0, 0);
			if best != order.id && best != -1 {
				return;
			}
			let defenders = at(cx.gs, 3, 1, -1, -1);
			if defenders >= wanted(cx.gs) {
				return;
			}
			if turns(cx.gs, &mut order) > if defenders <= 0 { 1 } else { 4 } {
				City::hurry(cx, city, 1);
			}
			return;
		}
		if strategy(cx.gs, id, 10) {
			if sea != cx.gs.scenario.map.largest_sea {
				return;
			}
			if cx.gs.unit_list.last >= 0 {
				let mut ships = 0;
				for i in 0..=cx.gs.unit_list.last {
					let Some(u) = find_unit(cx.gs, i) else {
						continue;
					};
					if cx.gs.units[u].owner != own || !strategy(cx.gs, cx.gs.units[u].r#type, 10) {
						continue;
					}
					let there = cx.gs.scenario.map.largest_sea;
					if Unit::adjacent_sea(cx.gs, u) == there {
						ships += 1;
					}
				}
				if ships != 0 {
					return;
				}
			}
			if turns(cx.gs, &mut order) > 2 {
				City::hurry(cx, city, 7);
			}
			return;
		}
		if !strategy(cx.gs, id, 8) || sea != cx.gs.scenario.map.largest_sea {
			return;
		}
		let ships = Player::units_of_strategy_on(cx.gs, own, 0xb, sea)
			+ Player::units_of_strategy_on(cx.gs, own, 10, sea);
		if ships > 0 && turns(cx.gs, &mut order) > 1 {
			City::hurry(cx, city, 0);
		}
	}

	/// Its slot 0x14: of the improvements of flag 0x2000 (production), the
	/// best it has only from elsewhere (a wonder's), and those it has itself
	/// and may lose that do no better sold.
	pub fn sell_replaced(cx: &mut Cx<'_>, city: CityRef) {
		let count = cx.gs.scenario.building_count;
		let (mut production, mut maintenance, mut pollution) = (0, 0, 0);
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
			if !beats(p, r, production, maintenance, pollution) {
				continue;
			}
			production = r.production;
			maintenance = r.maintenance;
			pollution = r.pollution;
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
			if !beats(p, r, production, maintenance, pollution) {
				City::sell_improvement(cx, city, b, 1);
			}
		}
	}
}
