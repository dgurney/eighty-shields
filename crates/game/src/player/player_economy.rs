//! A player's money: the treasury, its cities' income, the units' and
//! improvements' maintenance, the rates under a government's cap, and the
//! net of a turn that the low-treasury warning takes.
//!
//! The treasury is two fields whose sum is the gold, split anew at each
//! change by timeGetTime, which the original calls at each split.

use civ3_base::string;
use civ3_base::x86::bit;
use civ3_engine::graphics::snippets::text_param_string;

use crate::biq::building::Building;
use crate::city::{City, CityRef};
use crate::interface::{Popup, PopupKind};
use crate::net::multiplayer::is_multiplayer;
use crate::player::Player;
use crate::state::{Cx, GameState, find_city, game, player, scenario};
use crate::unit::Unit;

string!(str_nosupport = b"NOSUPPORT");

const none: u32 = 0xFFFF_FFFF;
// The splits of the treasury: of a positive treasury, by its own size, of
// none, by this.
const split_none: u32 = 0xd431;
const split_offset: i32 = 0x3039;
const split_none_offset: i32 = 0x8235;
// The wonders' interest on the treasury: one in 20 of the gold for each, at
// most 50.
const treasury_interest: u32 = 8;
const interest_divisor: i32 = 20;
const interest_cap: i32 = 50;
// The commerce of a city's science and gold (net_commerce's kinds).
const science: i32 = 1;
const gold_kind: i32 = 2;
// A city's order of an improvement, and the status bit that says it builds
// capitalization (as city_set_production sets it).
const order_improvement: i32 = City::improvement;
const status_capitalizing: u32 = 0x20;
// The rates' sum, in tenths.
const rates_total: i32 = 10;

fn id_of(gs: &GameState, player: i32) -> i32 {
	gs.players[player as usize].id
}

/// Whether the city in the list's slot is the player's.
fn owns(gs: &GameState, id: i32, city: Option<CityRef>) -> bool {
	city.is_some_and(|c| i32::from(gs.cities[c].owner) == id)
}

/// Each of its cities, the list's last slot read anew after each.
fn each_city(gs: &mut GameState, id: i32, mut f: impl FnMut(&mut GameState, CityRef)) {
	let mut i = 0;
	while i <= gs.city_list.last {
		let city = find_city(gs, i);
		if owns(gs, id, city) {
			f(gs, city.unwrap());
		}
		i += 1;
	}
}

fn sum_cities(gs: &mut GameState, id: i32, field: impl Fn(&City) -> i32) -> i32 {
	let mut sum = 0;
	each_city(gs, id, |gs, city| sum += field(&gs.cities[city]));
	sum
}

/// A government's support of a player's units, as unit_support gives it:
/// the gold a unit beyond it costs a turn, and the units it keeps for free.
struct Support {
	cost: i32,
	free: i32,
}

fn support_of(gs: &GameState, player: i32, gov: i32) -> Support {
	let g = scenario::government(gs, gov);
	let mut free = g.free_units;
	let mut cost = g.unit_cost;
	if free == -1 {
		cost = 0;
	} else {
		let size_of = |level: usize| gs.scenario.rules.city_level_max_size[level];
		let mut i = 0;
		while i <= gs.city_list.last {
			if let Some(city) = find_city(gs, i)
				&& u32::from(gs.cities[city].owner) == player as u32
			{
				let size = gs.cities[city].population.size;
				let support = if size > size_of(1) {
					g.free_units_per_metropolis
				} else if size > size_of(0) {
					g.free_units_per_city
				} else {
					g.free_units_per_town
				};
				free += support;
			}
			i += 1;
		}
	}
	Support {
		cost,
		free: if free < 0 { 0 } else { free },
	}
}

/// The units a government supports for free, with an AI's of its
/// difficulty.
fn free_units(gs: &GameState, p: i32, gov: i32) -> i32 {
	let id = id_of(gs, p);
	let mut free = support_of(gs, id, gov).free;
	if !game::player_is_human(gs, id) {
		let d = scenario::difficulty(gs, gs.game.difficulty);
		free =
			free + d.bonus_per_city * gs.players[p as usize].city_count + d.additional_free_support;
	}
	free
}

/// Its units that pay no maintenance: of another race than its own, or of a
/// type that needs no support.
fn free_of_maintenance(gs: &GameState, p: i32) -> i32 {
	let (id, race) = (id_of(gs, p), gs.players[p as usize].race);
	let mut count = 0;
	let mut i = 0;
	while i <= gs.unit_list.last {
		if let Some(u) = gs.unit_list.object(i) {
			let u = &gs.units[u];
			if u.owner == id
				&& (u.race != race || scenario::unit_type(gs, u.r#type).requires_support == 0)
			{
				count += 1;
			}
		}
		i += 1;
	}
	count
}

/// The gold of a turn that units beyond those supported cost, none if they
/// cost nothing.
fn unit_costs(gs: &GameState, p: i32, gov: i32) -> i32 {
	let pl = &gs.players[p as usize];
	if pl.city_count == 0 {
		return 0;
	}
	let cost = support_of(gs, pl.id, gov).cost;
	((pl.unit_count - free_units(gs, p, gov) - free_of_maintenance(gs, p)) * cost).max(0)
}

// The parts of a turn's money that several functions inline: its cities'
// commerce with their corruption, their specialists' gold, their
// improvements' upkeep under a government that charges it, and what it pays
// the players in the game, by their ids.

fn commerce(gs: &mut GameState, id: i32) -> i32 {
	sum_cities(gs, id, |c| {
		c.yields[City::commerce_net as usize] + c.yields[City::corruption as usize]
	})
}

fn specialists_gold(gs: &mut GameState, id: i32) -> i32 {
	let mut sum = 0;
	each_city(gs, id, |gs, city| {
		sum += City::specialist_commerce(gs, city, gold_kind, false);
	});
	sum
}

fn upkeep(gs: &mut GameState, id: i32, gov: i32) -> i32 {
	if scenario::government(gs, gov).requires_maintenance == 0 {
		return 0;
	}
	sum_cities(gs, id, |c| c.upkeep)
}

fn paid_to_others(gs: &GameState, p: i32) -> i32 {
	let mut sum = 0;
	for q in 1..Player::count {
		if gs.game.player_bits & bit(player(gs, q).id) != 0 {
			sum += gs.players[p as usize].unknown_e30[q as usize];
		}
	}
	sum
}

/// What the players in the game pay `p`, by their deals.
fn paid_to(gs: &GameState, p: i32) -> i32 {
	let id = id_of(gs, p);
	let mut paid_to_it = 0;
	for q in 1..Player::count {
		if gs.game.player_bits & bit(player(gs, q).id) != 0 {
			paid_to_it += player(gs, q).unknown_e30[id as usize];
		}
	}
	paid_to_it
}

/// The wonders' interest on the treasury.
fn interest(wonders: i32, treasury: i32) -> i32 {
	((wonders * treasury) / interest_divisor).min(interest_cap)
}

impl Player {
	/// The treasury set, none for less.
	pub fn set_treasury(&mut self, amount: i32) {
		split_treasury(&mut self.gold_key, &mut self.gold_rest, amount);
	}

	/// While a city builds capitalization (BLDG flag 0x80000), its status
	/// bit 0x20 is set, else cleared; then its science goes to the research
	/// and its gold to the treasury.
	pub fn collect_income(gs: &mut GameState, player: i32) {
		let id = id_of(gs, player);
		let mut i = 0;
		while i <= gs.city_list.last {
			let city = find_city(gs, i);
			i += 1;
			if !owns(gs, id, city) {
				continue;
			}
			let city = city.unwrap();
			let order = gs.cities[city].order;
			let flagged = order.r#type == order_improvement
				&& scenario::building(gs, order.id).flags & Building::capitalization != 0;
			let c = &mut gs.cities[city];
			c.status = if flagged {
				c.status | status_capitalizing
			} else {
				c.status & !status_capitalizing
			};
			let bulbs = gs.players[player as usize].research_bulbs;
			gs.players[player as usize].research_bulbs =
				City::net_commerce(gs, city, science, false) + bulbs;
			let income = City::net_commerce(gs, city, gold_kind, false);
			let p = &mut gs.players[player as usize];
			p.set_treasury(income + p.treasury());
		}
	}

	/// Its cities' specialists' gold.
	pub fn cities_gold(gs: &mut GameState, player: i32) -> i32 {
		let id = id_of(gs, player);
		specialists_gold(gs, id)
	}

	/// Its cities' corruption. The original leaves the player in ecx, which a
	/// caller reads.
	pub fn cities_corruption(gs: &mut GameState, player: i32) -> i32 {
		let id = id_of(gs, player);
		sum_cities(gs, id, |c| c.yields[City::corruption as usize])
	}

	/// The gold it pays the players in the game a turn.
	pub fn gold_paid(gs: &mut GameState, player: i32) -> i32 {
		paid_to_others(gs, player)
	}

	/// The net of its next turn: its cities' gold, what the players in the
	/// game pay it, its cities' commerce and corruption, and the wonders'
	/// interest, less what it pays the players in the game, its cities'
	/// science, luxury and corruption, and its units' and improvements'
	/// maintenance under its government.
	pub fn compute_income(gs: &mut GameState, player: i32) -> i32 {
		let id = id_of(gs, player);
		let yields = commerce(gs, id);
		let paid_to_it = paid_to(gs, player);
		let mut income = Player::cities_gold(gs, player) + paid_to_it;
		income += yields;
		let wonders = Player::count_wonders_with_small_flag(gs, player, treasury_interest, None);
		income += interest(wonders, gs.players[player as usize].treasury());
		let science_yield = sum_cities(gs, id, |c| c.yields[City::science as usize]);
		let luxury = sum_cities(gs, id, |c| c.yields[City::luxury as usize]);
		let corruption = sum_cities(gs, id, |c| c.yields[City::corruption as usize]);
		let gov = gs.players[player as usize].government;
		let units = Player::units_maintenance(gs, player, gov);
		let gov = gs.players[player as usize].government;
		let improvements = Player::improvements_maintenance(gs, player, gov);
		let mut paid = 0;
		for q in 1..Player::count {
			if crate::player::player::in_game(gs, q as i32) {
				paid += gs.players[player as usize].unknown_e30[q as usize];
			}
		}
		income - paid - (science_yield + luxury + improvements + corruption + units)
	}

	/// Its units a government keeps for free, with an AI's of its
	/// difficulty.
	pub fn free_unit_count(gs: &mut GameState, player: i32, gov: i32) -> i32 {
		free_units(gs, player, gov)
	}

	/// Its units that pay no maintenance (of another race, or of a type
	/// needing no support).
	pub fn maintenance_free_units(gs: &mut GameState, player: i32) -> i32 {
		free_of_maintenance(gs, player)
	}

	/// The support left over its units, none where they need more than it
	/// has.
	pub fn spare_unit_support(gs: &mut GameState, player: i32, gov: i32) -> i32 {
		let spare = free_of_maintenance(gs, player) + free_units(gs, player, gov)
			- gs.players[player as usize].unit_count;
		if spare < 0 { 0 } else { spare }
	}

	/// The gold its units cost a turn beyond those it keeps for free.
	pub fn units_maintenance(gs: &mut GameState, player: i32, gov: i32) -> i32 {
		unit_costs(gs, player, gov)
	}

	/// The units' gold of a turn from the treasury. Where it is short, the
	/// treasury empties, and at a difficulty above the first the unit its
	/// slot 0x34 picks goes, which the screen's player is told of
	/// (NOSUPPORT).
	pub fn pay_unit_maintenance(cx: &mut Cx<'_>, player: i32) {
		let mut popup = Popup::new(cx, PopupKind::shared);
		pay_unit_maintenance(cx, &mut popup, player);
		popup.release(cx);
	}

	/// Its cities' upkeep under a government that charges it.
	pub fn improvements_maintenance(gs: &mut GameState, player: i32, gov: i32) -> i32 {
		let id = id_of(gs, player);
		upkeep(gs, id, gov)
	}

	/// Its cities' upkeep recomputed: each improvement it has, not obsolete.
	pub fn recompute_maintenance(gs: &mut GameState, player: i32) {
		let id = id_of(gs, player);
		each_city(gs, id, |gs, city| {
			gs.cities[city].upkeep = 0;
			let mut b = 0;
			while b < gs.scenario.building_count {
				if City::has_improvement(gs, city, b, false)
					&& !City::improvement_obsolete(gs, city, b)
				{
					let cost = City::improvement_maintenance(gs, city, b);
					gs.cities[city].upkeep += cost;
				}
				b += 1;
			}
		});
	}

	/// From a city the game's random number picks, the first of its own, in
	/// the list's order round from there, that gives up a building.
	pub fn sell_improvement(cx: &mut Cx<'_>, player: i32) -> bool {
		let id = id_of(cx.gs, player);
		let count = (cx.gs.city_list.last + 1) as u32;
		let start = (cx.gs.game.random.draw(count) as u32) & 0xFFFF;
		let mut i = 0;
		while i <= cx.gs.city_list.last {
			let n = cx.gs.city_list.last + 1;
			let city = find_city(cx.gs, ((i as u32).wrapping_add(start) as i32) % n);
			if owns(cx.gs, id, city) && City::destroy_building(cx, city.unwrap(), id) {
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
	pub fn limit_rates(gs: &mut GameState, player: i32) {
		let p = player as usize;
		let cap = scenario::government(gs, gs.players[p].government).rate_cap;
		for which in 0..3 {
			let pl = &mut gs.players[p];
			let rate = match which {
				0 => &mut pl.luxury_rate,
				1 => &mut pl.science_rate,
				_ => &mut pl.tax_rate,
			};
			if *rate > cap {
				*rate = cap;
				Player::recompute_economy(gs, player);
			}
		}
		let pl = &gs.players[p];
		let mut sum = pl.luxury_rate + pl.science_rate + pl.tax_rate;
		while sum < rates_total {
			let pl = &mut gs.players[p];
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
			each_city(gs, id, |gs, city| City::recompute_food_and_yields(gs, city));
			sum += 1;
		}
	}

	/// Its cities' yields recomputed, by city_recompute_food_and_yields.
	pub fn recompute_economy(gs: &mut GameState, player: i32) {
		let id = id_of(gs, player);
		each_city(gs, id, |gs, city| City::recompute_food_and_yields(gs, city));
	}

	/// Its cities' yields recomputed, by
	/// cities::recompute_yields_and_happiness.
	pub fn recompute_gains(gs: &mut GameState, player: i32) {
		let id = id_of(gs, player);
		each_city(gs, id, |gs, city| {
			City::recompute_yields_and_happiness(gs, city)
		});
	}

	/// Its cities' commerce, corruption included (its GNP).
	pub fn gnp(gs: &mut GameState, player: i32) -> i32 {
		let id = id_of(gs, player);
		commerce(gs, id)
	}

	/// Its gross income of a turn: its cities' commerce, what the players in
	/// the game pay it, its cities' gold, and the wonders' interest.
	pub fn total_income(gs: &mut GameState, player: i32) -> i32 {
		let id = id_of(gs, player);
		let paid_to_it = paid_to(gs, player);
		let income = commerce(gs, id) + paid_to_it + specialists_gold(gs, id);
		let wonders = Player::count_wonders_with_small_flag(gs, player, treasury_interest, None);
		interest(wonders, gs.players[player as usize].treasury()) + income
	}

	/// What it pays a turn: its units' and improvements' maintenance under
	/// its government, and what it pays the players in the game.
	pub fn expenses(gs: &mut GameState, player: i32) -> i32 {
		let gov = gs.players[player as usize].government;
		let units = unit_costs(gs, player, gov);
		let id = id_of(gs, player);
		paid_to_others(gs, player) + upkeep(gs, id, gov) + units
	}
}

/// The body of Player::pay_unit_maintenance, with the game's popup.
fn pay_unit_maintenance(cx: &mut Cx<'_>, popup: &mut Popup, player: i32) {
	let p = &cx.gs.players[player as usize];
	let gov = p.government;
	if p.city_count == 0 {
		return;
	}
	// The cost as units_maintenance has it, from the counts it is made of,
	// as the original asks for them.
	let cost = support_of(cx.gs, p.id, gov).cost;
	let units = p.unit_count;
	let owed = (units
		- Player::maintenance_free_units(cx.gs, player)
		- Player::free_unit_count(cx.gs, player, gov))
		* cost;
	if owed <= 0 {
		return;
	}
	let mut owed = owed;
	let treasury = cx.gs.players[player as usize].treasury();
	if owed > treasury {
		owed = treasury;
		if cx.gs.players[player as usize].difficulty >= 1
			&& let Some(u) = Player::unit_to_disband(cx.gs, player)
		{
			if cx.ui.screen_player() == cx.gs.players[player as usize].id {
				let unit = &cx.gs.units[u];
				let name = if !unit.name.view().is_empty() {
					unit.name.view().to_vec()
				} else {
					scenario::unit_type(cx.gs, unit.r#type).name.view().to_vec()
				};
				text_param_string(cx.es, 1, &name, none as i32, none as i32);
				let flag = if is_multiplayer(cx.gs) {
					Popup::not_now
				} else {
					0
				};
				popup.text(cx, str_nosupport.get(), -1, None, flag);
				popup.show(cx);
			}
			if is_multiplayer(cx.gs) {
				let id = cx.gs.units[u].id;
				cx.ui.despawn(cx.gs, cx.es, id, 0, 0, 0, 0, 0);
			} else {
				Unit::despawn(cx, u, 0, false, false, false, false, false, false);
			}
		}
	}
	let p = &mut cx.gs.players[player as usize];
	p.set_treasury(p.gold_key - owed + p.gold_rest);
}

/// The treasury's split, which every change of the original's makes
/// inline: `total` (none for less) into the two fields, by timeGetTime.
/// The fields are a player's own or another's at the players_ globals.
pub fn split_treasury(key: &mut i32, rest: &mut i32, total: i32) {
	let total = if total < 0 { 0 } else { total };
	let time = civ3_core::timer::milliseconds();
	let k = if total > 0 {
		(time % total as u32) as i32 - split_offset
	} else {
		(time % split_none) as i32 - split_none_offset
	};
	*key = k;
	*rest = total - k;
}

/// A government's support of `player`'s units: the gold a unit beyond it
/// costs a turn into `cost`, and the units it keeps for free (its own and
/// for each of the player's cities by its size, at least none) into
/// `free`.
pub fn unit_support(gs: &mut GameState, player: i32, gov: i32, cost: &mut i32, free: &mut i32) {
	let s = support_of(gs, player, gov);
	*cost = s.cost;
	*free = s.free;
}
