//! A player's money: the treasury, its cities' income, the units' and
//! improvements' maintenance, the rates under a government's cap, and the
//! net of a turn that the low-treasury warning takes.
//!
//! The treasury is two fields whose sum is the gold, split anew at each
//! change by timeGetTime, which the original calls at each split.

use civ3_base::x86::bit;
use civ3_engine::graphics::snippets::text_param_string;

use crate::biq::building::Building;
use crate::city::{City, CityRef, TradeBenefit};
use crate::interface::{Popup, PopupKind};
use crate::net::multiplayer::is_multiplayer;
use crate::player::Leader;
use crate::player::player_queries::{cities_of, units};
use crate::state::{Cx, GameState, find_city, game, player, scenario};
use crate::unit::Unit;

const STR_NOSUPPORT: &[u8] = b"NOSUPPORT";

const NONE: u32 = 0xFFFF_FFFF;
// The splits of the treasury: of a positive treasury, by its own size, of
// none, by this.
const SPLIT_NONE: u32 = 0xd431;
const SPLIT_OFFSET: i32 = 0x3039;
const SPLIT_NONE_OFFSET: i32 = 0x8235;
// The wonders' interest on the treasury: one in 20 of the gold for each, at
// most 50.
const INTEREST_DIVISOR: i32 = 20;
const INTEREST_CAP: i32 = 50;
// A city's order of an improvement, and the status bit that says it builds
// capitalization (as city_set_production sets it).
const ORDER_IMPROVEMENT: i32 = City::IMPROVEMENT;
const STATUS_CAPITALIZING: u32 = 0x20;
// The rates' sum, in tenths.
const RATES_TOTAL: i32 = 10;

fn id_of(gs: &GameState, player: i32) -> i32 {
	gs.players[player as usize].id
}

/// Whether the city in the list's slot is the player's.
fn owned(gs: &GameState, id: i32, city: CityRef) -> bool {
	i32::from(gs.cities[city].owner) == id
}

/// Each of its cities, the list's last slot read anew after each.
fn each_city(gs: &mut GameState, id: i32, mut f: impl FnMut(&mut GameState, CityRef)) {
	let mut i = 0;
	while i <= gs.city_list.last {
		if let Some(city) = find_city(gs, i)
			&& owned(gs, id, city)
		{
			f(gs, city);
		}
		i += 1;
	}
}

fn sum_cities(gs: &GameState, id: i32, field: impl Fn(&City) -> i32) -> i32 {
	cities_of(gs, id).map(|city| field(&gs.cities[city])).sum()
}

/// A government's support of a player's units, as unit_support gives it:
/// the gold a unit beyond it costs a turn, and the units it keeps for free.
pub struct Support {
	pub cost: i32,
	pub free: i32,
}

fn support_of(gs: &GameState, player: i32, gov: i32) -> Support {
	let g = scenario::government(gs, gov);
	if g.free_units == -1 {
		return Support { cost: 0, free: 0 };
	}
	let size_of = |level: usize| gs.scenario.rules.city_level_max_size[level];
	let mut free = g.free_units;
	for city in cities_of(gs, player) {
		let size = gs.cities[city].population.size;
		free += if size > size_of(1) {
			g.free_units_per_metropolis
		} else if size > size_of(0) {
			g.free_units_per_city
		} else {
			g.free_units_per_town
		};
	}
	Support {
		cost: g.unit_cost,
		free: free.max(0),
	}
}

/// The units a government supports for free, with an AI's of its
/// difficulty.
fn free_units(gs: &GameState, player: i32, gov: i32) -> i32 {
	let id = id_of(gs, player);
	let mut free = support_of(gs, id, gov).free;
	if !game::player_is_human(gs, id) {
		let d = scenario::difficulty(gs, gs.game.difficulty);
		free +=
			d.bonus_per_city * gs.players[player as usize].city_count + d.additional_free_support;
	}
	free
}

/// Its units that pay no maintenance: of another race than its own, or of a
/// type that needs no support.
fn free_of_maintenance(gs: &GameState, player: i32) -> i32 {
	let (id, race) = (id_of(gs, player), gs.players[player as usize].race);
	units(gs)
		.filter(|u| {
			u.owner == id
				&& (u.race != race || scenario::unit_type(gs, u.r#type).requires_support == 0)
		})
		.count() as i32
}

/// The gold of a turn that units beyond those supported cost, none if they
/// cost nothing.
fn unit_costs(gs: &GameState, player: i32, gov: i32) -> i32 {
	let pl = &gs.players[player as usize];
	if pl.city_count == 0 {
		return 0;
	}
	let cost = support_of(gs, pl.id, gov).cost;
	((pl.unit_count - free_units(gs, player, gov) - free_of_maintenance(gs, player)) * cost).max(0)
}

// The parts of a turn's money that several functions inline: its cities'
// commerce with their corruption, their specialists' gold, their
// improvements' upkeep under a government that charges it, and what it pays
// the players in the game, by their ids.

fn commerce(gs: &GameState, id: i32) -> i32 {
	sum_cities(gs, id, |c| {
		c.yields[City::COMMERCE_NET as usize] + c.yields[City::CORRUPTION as usize]
	})
}

fn specialists_gold(gs: &mut GameState, id: i32) -> i32 {
	let mut sum = 0;
	each_city(gs, id, |gs, city| {
		sum += City::specialist_benefit(gs, city, TradeBenefit::Tax, false);
	});
	sum
}

fn upkeep(gs: &GameState, id: i32, gov: i32) -> i32 {
	if scenario::government(gs, gov).requires_maintenance == 0 {
		return 0;
	}
	sum_cities(gs, id, |c| c.upkeep)
}

fn paid_to_others(gs: &GameState, player_slot: i32) -> i32 {
	let paid = &gs.players[player_slot as usize].gold_per_turn_paid;
	(1..Leader::COUNT)
		.filter(|&q| gs.game.active_players & bit(player(gs, q).id) != 0)
		.map(|q| paid[q as usize])
		.sum()
}

/// What the players in the game pay `player_slot`, by their deals.
fn paid_to(gs: &GameState, player_slot: i32) -> i32 {
	let id = id_of(gs, player_slot);
	(1..Leader::COUNT)
		.map(|q| player(gs, q))
		.filter(|other| gs.game.active_players & bit(other.id) != 0)
		.map(|other| other.gold_per_turn_paid[id as usize])
		.sum()
}

/// The wonders' interest on the treasury.
fn interest(wonders: i32, treasury: i32) -> i32 {
	((wonders * treasury) / INTEREST_DIVISOR).min(INTEREST_CAP)
}

impl Leader {
	/// The treasury set, none for less.
	pub fn set_treasury(&mut self, amount: i32) {
		(self.gold_key, self.gold_rest) = split_treasury(amount);
	}

	/// While a city builds capitalization (BLDG flag 0x80000), its status
	/// bit 0x20 is set, else cleared; then its science goes to the research
	/// and its gold to the treasury.
	pub fn city_gold_and_science(gs: &mut GameState, player: i32) {
		let id = id_of(gs, player);
		let mut i = 0;
		while i <= gs.city_list.last {
			let city = find_city(gs, i);
			i += 1;
			let Some(city) = city.filter(|&city| owned(gs, id, city)) else {
				continue;
			};
			let order = gs.cities[city].order;
			let flagged = order.r#type == ORDER_IMPROVEMENT
				&& scenario::building(gs, order.id).flags & Building::CAPITALIZATION != 0;
			let city_data = &mut gs.cities[city];
			city_data.status = if flagged {
				city_data.status | STATUS_CAPITALIZING
			} else {
				city_data.status & !STATUS_CAPITALIZING
			};
			let bulbs = gs.players[player as usize].research_bulbs;
			gs.players[player as usize].research_bulbs =
				City::commerce_benefit(gs, city, TradeBenefit::Science, false) + bulbs;
			let income = City::commerce_benefit(gs, city, TradeBenefit::Tax, false);
			let leader = &mut gs.players[player as usize];
			leader.set_treasury(income + leader.treasury());
		}
	}

	/// Its cities' specialists' gold.
	pub fn gold_from_tax_collectors(gs: &mut GameState, player: i32) -> i32 {
		let id = id_of(gs, player);
		specialists_gold(gs, id)
	}

	/// Its cities' corruption. The original leaves the player in ecx, which a
	/// caller reads.
	pub fn total_corruption(gs: &GameState, player: i32) -> i32 {
		let id = id_of(gs, player);
		sum_cities(gs, id, |c| c.yields[City::CORRUPTION as usize])
	}

	/// The gold it pays the players in the game a turn.
	pub fn payment_to_other_civs(gs: &GameState, player: i32) -> i32 {
		paid_to_others(gs, player)
	}

	/// The net of its next turn: its cities' gold, what the players in the
	/// game pay it, its cities' commerce and corruption, and the wonders'
	/// interest, less what it pays the players in the game, its cities'
	/// science, luxury and corruption, and its units' and improvements'
	/// maintenance under its government.
	pub fn net_gold_per_turn(gs: &mut GameState, player: i32) -> i32 {
		let id = id_of(gs, player);
		let yields = commerce(gs, id);
		let paid_to_it = paid_to(gs, player);
		let mut income = Leader::gold_from_tax_collectors(gs, player) + paid_to_it;
		income += yields;
		let wonders =
			Leader::count_wonders_with_small_flag(gs, player, Building::TREASURY_INTEREST, None);
		income += interest(wonders, gs.players[player as usize].treasury());
		let science_yield = sum_cities(gs, id, |c| c.yields[City::SCIENCE as usize]);
		let luxury = sum_cities(gs, id, |c| c.yields[City::LUXURY as usize]);
		let corruption = sum_cities(gs, id, |c| c.yields[City::CORRUPTION as usize]);
		let gov = gs.players[player as usize].government;
		let units = Leader::unit_support_cost(gs, player, gov);
		let improvements = Leader::city_maintenance_cost(gs, player, gov);
		let paid_to_others = &gs.players[player as usize].gold_per_turn_paid;
		let paid: i32 = (1..Leader::COUNT)
			.filter(|&q| crate::player::player::in_game(gs, q as i32))
			.map(|q| paid_to_others[q as usize])
			.sum();
		income - paid - (science_yield + luxury + improvements + corruption + units)
	}

	/// Its units a government keeps for free, with an AI's of its
	/// difficulty.
	pub fn units_supported_for_free(gs: &GameState, player: i32, gov: i32) -> i32 {
		free_units(gs, player, gov)
	}

	/// Its units that pay no maintenance (of another race, or of a type
	/// needing no support).
	pub fn maintenance_free_units(gs: &GameState, player: i32) -> i32 {
		free_of_maintenance(gs, player)
	}

	/// The support left over its units, none where they need more than it
	/// has.
	pub fn extra_free_units(gs: &GameState, player: i32, gov: i32) -> i32 {
		let spare = free_of_maintenance(gs, player) + free_units(gs, player, gov)
			- gs.players[player as usize].unit_count;
		spare.max(0)
	}

	/// The gold its units cost a turn beyond those it keeps for free.
	pub fn unit_support_cost(gs: &GameState, player: i32, gov: i32) -> i32 {
		unit_costs(gs, player, gov)
	}

	/// The units' gold of a turn from the treasury. Where it is short, the
	/// treasury empties, and at a difficulty above the first the unit its
	/// slot 0x34 picks goes, which the screen's player is told of
	/// (NOSUPPORT).
	pub fn check_support(cx: &mut Cx<'_>, player: i32) {
		let mut popup = Popup::new(cx, PopupKind::Shared);
		check_support(cx, &mut popup, player);
		popup.release(cx);
	}

	/// Its cities' upkeep under a government that charges it.
	pub fn city_maintenance_cost(gs: &GameState, player: i32, gov: i32) -> i32 {
		let id = id_of(gs, player);
		upkeep(gs, id, gov)
	}

	/// Its cities' upkeep recomputed: each improvement it has, not obsolete.
	pub fn recompute_all_maintenance(gs: &mut GameState, player: i32) {
		let id = id_of(gs, player);
		each_city(gs, id, |gs, city| {
			gs.cities[city].upkeep = 0;
			for building_id in 0..gs.scenario.building_count {
				if City::has_improvement(gs, city, building_id, false)
					&& !City::improvement_obsolete(gs, city, building_id)
				{
					let cost = City::improvement_maintenance(gs, city, building_id);
					gs.cities[city].upkeep += cost;
				}
			}
		});
	}

	/// From a city the game's random number picks, the first of its own, in
	/// the list's order round from there, that gives up a building.
	pub fn destroy_random_improvement(cx: &mut Cx<'_>, player: i32) -> bool {
		let id = id_of(cx.gs, player);
		let count = (cx.gs.city_list.last + 1) as u32;
		let start = (cx.gs.game.random.draw(count) as u32 & 0xFFFF) as i32;
		let mut i = 0;
		while i <= cx.gs.city_list.last {
			let n = cx.gs.city_list.last + 1;
			if let Some(city) = find_city(cx.gs, (i + start) % n)
				&& owned(cx.gs, id, city)
				&& City::destroy_random_improvement(cx, city, id)
			{
				return true;
			}
			i += 1;
		}
		false
	}

	/// Each rate above the government's cap comes down to it, the cities
	/// recomputed after each; then the rates, if short of the whole, rise in
	/// the order tax, science, luxury, each to the cap, a tenth at a time
	/// with the cities recomputed.
	pub fn rate_upkeep(gs: &mut GameState, player: i32) {
		let player_index = player as usize;
		let cap = scenario::government(gs, gs.players[player_index].government).rate_cap;
		let rates: [fn(&mut Leader) -> &mut i32; 3] = [
			|pl| &mut pl.luxury_rate,
			|pl| &mut pl.science_rate,
			|pl| &mut pl.tax_rate,
		];
		for rate_of in rates {
			let rate = rate_of(&mut gs.players[player_index]);
			if *rate > cap {
				*rate = cap;
				Leader::all_base_compute(gs, player);
			}
		}
		let pl = &gs.players[player_index];
		let sum = pl.luxury_rate + pl.science_rate + pl.tax_rate;
		for _ in sum..RATES_TOTAL {
			let pl = &mut gs.players[player_index];
			if pl.tax_rate < cap {
				pl.tax_rate += 1;
			} else if pl.science_rate < cap {
				pl.science_rate += 1;
			} else if pl.luxury_rate < cap {
				pl.luxury_rate += 1;
			} else {
				return;
			}
			let id = pl.id;
			each_city(gs, id, City::base_compute);
		}
	}

	/// Its cities' yields recomputed, by city_base_compute.
	pub fn all_base_compute(gs: &mut GameState, player: i32) {
		let id = id_of(gs, player);
		each_city(gs, id, City::base_compute);
	}

	/// Its cities' yields recomputed, by
	/// City::city_yield.
	pub fn all_city_yield(gs: &mut GameState, player: i32) {
		let id = id_of(gs, player);
		each_city(gs, id, City::city_yield);
	}

	/// Its cities' commerce, corruption included (its GNP).
	pub fn total_map_commerce(gs: &GameState, player: i32) -> i32 {
		let id = id_of(gs, player);
		commerce(gs, id)
	}

	/// Its gross income of a turn: its cities' commerce, what the players in
	/// the game pay it, its cities' gold, and the wonders' interest.
	pub fn total_income_per_turn(gs: &mut GameState, player: i32) -> i32 {
		let id = id_of(gs, player);
		let paid_to_it = paid_to(gs, player);
		let income = commerce(gs, id) + paid_to_it + specialists_gold(gs, id);
		let wonders =
			Leader::count_wonders_with_small_flag(gs, player, Building::TREASURY_INTEREST, None);
		interest(wonders, gs.players[player as usize].treasury()) + income
	}

	/// What it pays a turn: its units' and improvements' maintenance under
	/// its government, and what it pays the players in the game.
	pub fn treasury_expenses_per_turn(gs: &GameState, player: i32) -> i32 {
		let gov = gs.players[player as usize].government;
		let units = unit_costs(gs, player, gov);
		let id = id_of(gs, player);
		paid_to_others(gs, player) + upkeep(gs, id, gov) + units
	}
}

/// The body of Leader::check_support, with the game's popup.
fn check_support(cx: &mut Cx<'_>, popup: &mut Popup, player: i32) {
	let leader = &cx.gs.players[player as usize];
	let gov = leader.government;
	if leader.city_count == 0 {
		return;
	}
	// The cost as units_maintenance has it, from the counts it is made of,
	// as the original asks for them.
	let cost = support_of(cx.gs, leader.id, gov).cost;
	let units = leader.unit_count;
	let mut owed = (units
		- Leader::maintenance_free_units(cx.gs, player)
		- Leader::units_supported_for_free(cx.gs, player, gov))
		* cost;
	if owed <= 0 {
		return;
	}
	let treasury = cx.gs.players[player as usize].treasury();
	if owed > treasury {
		owed = treasury;
		if cx.gs.players[player as usize].difficulty >= 1
			&& let Some(u) = Leader::ai_pick_unit_to_disband(cx.gs, player)
		{
			if cx.ui.screen_player() == cx.gs.players[player as usize].id {
				let unit = &cx.gs.units[u];
				let name = if unit.name.view().is_empty() {
					scenario::unit_type(cx.gs, unit.r#type).name.view().to_vec()
				} else {
					unit.name.view().to_vec()
				};
				text_param_string(cx.es, 1, &name, NONE as i32, NONE as i32);
				let flag = if is_multiplayer(cx.gs) {
					Popup::NONBLOCKING
				} else {
					0
				};
				popup.text(cx, STR_NOSUPPORT, -1, None, flag);
				popup.show(cx);
			}
			if is_multiplayer(cx.gs) {
				let id = cx.gs.units[u].id;
				cx.ui.send_kill_unit(cx.gs, cx.es, id, 0, 0, 0, 0, 0);
			} else {
				Unit::kill(cx, u, 0, false, false, false, false, false, false);
			}
		}
	}
	let leader = &mut cx.gs.players[player as usize];
	leader.set_treasury(leader.gold_key - owed + leader.gold_rest);
}

/// The treasury's split, which every change of the original's makes
/// inline: `total` (none for less) as its key and rest fields, by
/// timeGetTime.
pub fn split_treasury(total: i32) -> (i32, i32) {
	let total = total.max(0);
	let time = civ3_core::timer::milliseconds();
	let k = if total > 0 {
		(time % total as u32) as i32 - SPLIT_OFFSET
	} else {
		(time % SPLIT_NONE) as i32 - SPLIT_NONE_OFFSET
	};
	(k, total - k)
}

/// A government's support of `player`'s units: the gold a unit beyond it
/// costs a turn, and the units it keeps for free (its own and for each of
/// the player's cities by its size, at least none).
pub fn unit_support(gs: &GameState, player: i32, gov: i32) -> Support {
	support_of(gs, player, gov)
}
