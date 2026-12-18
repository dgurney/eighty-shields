//! Bombardment, collateral damage, and automatic bombardment.

use civ3_base::x86::divide_error;
use civ3_engine::animation::Animation;
use civ3_engine::graphics::snippets::text_param_string;

use crate::battle_manager::BattleManager;
use crate::biq::unit_type::UnitPrototype;
use crate::city::city_queries::building_defence_bonus_at;
use crate::city::{City, CityRef};
use crate::map::TileRef;
use crate::map::map::{city_at, neighbor_offset};
use crate::map::map_queries::river_defence_bonus;
use crate::map::occupancy::holder_at;
use crate::net::multiplayer::is_multiplayer;
use crate::player::Leader;
use crate::source_literals::{
	STR_BOMB_FAILED, STR_BOMBARD_FAILED, STR_FACILITY_DESTROYED, STR_THEIR_BOMB_FAILED,
	STR_THEIR_BOMBARD_FAILED,
};
use crate::state::map::tile_at;
use crate::state::units::Stack;
use crate::state::{Cx, GameState, labels, player, scenario};
use crate::unit::animation_queue as mp;
use crate::unit::{Unit, UnitRef, find_unit};

mod source_literals {
	pub const STR_POP_DESTROYED: &[u8] = b"POPDESTROYED";
	pub const STR_THEIR_UNIT_BOMB_SUCCEEDED: &[u8] = b"THEIRUNITBOMBSUCEEDED";
	pub const STR_THEIR_UNIT_BOMBARD_SUCCEEDED: &[u8] = b"THEIRUNITBOMBARDSUCEEDED";
	pub const STR_UNIT_BOMB_SUCCEEDED: &[u8] = b"UNITBOMBSUCEEDED";
	pub const STR_UNIT_BOMBARD_SUCCEEDED: &[u8] = b"UNITBOMBARDSUCEEDED";
}

use source_literals::*;

/// What the original's caller passes for a place of "the neighbour".
const NEIGHBOUR: i32 = -500;
/// The kinds of a city's bombard.
const POPULATION: i32 = 0;
const TARGET_BUILDINGS: i32 = 1;
/// Pauses at the start of battle and after a hit, in milliseconds.
const START_PAUSE: i32 = 0x96;
const HIT_PAUSE: i32 = 0x12c;

/// The defence percentage of a tile against a bombard: its river's, for no
/// attacker's place, and its buildings', for no owner.
fn tile_bonus(gs: &mut GameState, x: i32, y: i32) -> i32 {
	let river = river_defence_bonus(gs, -1, -1, x, y);
	building_defence_bonus_at(gs, x, y, -1) + river
}

/// A defence of `base` behind the tile's bonuses, as a percentage of it.
fn defence_of(gs: &mut GameState, x: i32, y: i32, base: i32) -> i32 {
	((tile_bonus(gs, x, y) + 100) * base) / 100
}

/// The defence's chance of winning a round, out of 1024 and from 1 to
/// 1023, as the battle's odds give it.
fn chance_of(bombard: i32, defence: i32, function: &str) -> i32 {
	let total = bombard + defence;
	let scaled = ((defence as u32) << 10) as i32;
	if total == 0 || (scaled == i32::MIN && total == -1) {
		divide_error(function);
	}
	(scaled / total).clamp(1, 0x3ff)
}

fn draw(gs: &mut GameState, limit: u32) -> i32 {
	gs.game.random.draw(limit)
}
/// Whether the bombarder wins a round against a defence of that chance.
fn wins(gs: &mut GameState, chance: i32) -> bool {
	draw(gs, 0x400) >= chance
}
/// Whether it wins one of `rounds`.
fn wins_one(gs: &mut GameState, chance: i32, rounds: i32) -> bool {
	for _ in 0..rounds {
		if wins(gs, chance) {
			return true;
		}
	}
	false
}

fn screen_bit(cx: &Cx<'_>) -> u32 {
	let id = player(cx.gs, cx.ui.screen_player() as u32).id as u32;
	1 << (id & 31)
}

/// The players' grudges at an attack on one of a player's units or cities.
fn aggression(gs: &mut GameState, attacker: i32, victim: i32) {
	Leader::count_aggression(gs, attacker, victim, 1);
}
fn animate(cx: &mut Cx<'_>, unit: UnitRef, x: i32, y: i32, hit: bool) {
	Unit::draw_artillery_impact(cx, unit, x, y, hit);
}
fn message(cx: &mut Cx<'_>, x: i32, y: i32, key: &[u8]) {
	cx.ui.map_message(cx.gs, cx.es, x, y, key, 0);
}
fn text_param(cx: &mut Cx<'_>, index: u32, text: &[u8]) {
	text_param_string(cx.es, index, text, -1, -1);
}
fn on_screen(cx: &Cx<'_>, x: i32, y: i32) -> bool {
	cx.ui.tile_on_screen(cx.gs, x, y, 0, 0)
}
/// The screen redraws a tile the screen player has explored [guess: what
/// the flag does].
fn mark_seen(cx: &mut Cx<'_>, tile: TileRef) {
	if cx.gs.tiles[tile].explored & screen_bit(cx) != 0 {
		cx.ui.redraw_map();
	}
}

/// The failure of a bombard, told to its owner, or to the victim for one
/// that is not its own.
fn failed_key(gs: &GameState, unit: UnitRef, own: bool) -> &'static [u8] {
	let air = scenario::unit_type(gs, gs.units[unit].r#type).unit_class == UnitPrototype::AIR;
	match (own, air) {
		(true, true) => STR_BOMB_FAILED,
		(true, false) => STR_BOMBARD_FAILED,
		(false, true) => STR_THEIR_BOMB_FAILED,
		(false, false) => STR_THEIR_BOMBARD_FAILED,
	}
}

fn city_place(gs: &GameState, city: CityRef) -> (i32, i32) {
	let city_data = &gs.cities[city];
	(i32::from(city_data.x), i32::from(city_data.y))
}

impl Unit {
	/// Its automatic bombardment of bombard_x, bombard_y: of a target it may
	/// bombard there, held by no one or by an enemy, else it gives up its
	/// orders.
	pub fn ai_do_auto_bombard(cx: &mut Cx<'_>, unit: UnitRef) {
		let (x, y) = (cx.gs.units[unit].bombard_x, cx.gs.units[unit].bombard_y);
		// Held by no one, the tile's territory counts, a byte: the
		// original's test of -1 after it never passes.
		let mut holder = holder_at(cx.gs, x, y, -1, true);
		if holder == -1 {
			holder = i32::from(cx.gs.tiles[tile_at(cx.gs, x, y)].territory());
		}
		let owner = cx.gs.units[unit].owner;
		if Unit::valid_artillery_target(cx.gs, unit, x, y)
			&& player(cx.gs, owner as u32).at_war[holder as usize] != 0
		{
			Unit::bombard(cx, unit, x, y);
			return;
		}
		Unit::set_orders(cx, unit, Unit::NO_ORDERS);
	}
}

impl BattleManager {
	/// Bombardment and collateral damage: a roll of no unit misses.
	pub fn bombard_destroy_attack(
		gs: &mut GameState,
		unit: Option<UnitRef>,
		x: i32,
		y: i32,
	) -> bool {
		let Some(unit) = unit else {
			return false;
		};
		let prototype = scenario::unit_type(gs, gs.units[unit].r#type);
		if prototype.bombard_strength == 0 {
			return false;
		}
		let (strength, rounds) = (prototype.bombard_strength, prototype.rate_of_fire);
		let chance = chance_of(strength, defence_of(gs, x, y, 16), "fighter_bombard_roll");
		wins_one(gs, chance, rounds)
	}

	pub fn collateral_damage(cx: &mut Cx<'_>, attacker: UnitRef, defender: UnitRef) -> bool {
		let (x, y) = (cx.gs.units[defender].x, cx.gs.units[defender].y);
		if let Some(city) = city_at(cx.gs, x, y) {
			return BattleManager::city_artillery(cx, attacker, city, TARGET_BUILDINGS, 1);
		}
		if !Unit::can_pillage(cx.gs, attacker, x, y) {
			return false;
		}
		let strength = scenario::unit_type(cx.gs, cx.gs.units[attacker].r#type).bombard_strength;
		let chance = chance_of(
			strength,
			defence_of(cx.gs, x, y, 16),
			"fighter_collateral_damage",
		);
		if !wins(cx.gs, chance) {
			return false;
		}
		let owner = cx.gs.units[attacker].owner;
		Unit::destroy_tile_improvements(cx, attacker, false, x, y, owner);
		true
	}

	pub fn city_artillery(
		cx: &mut Cx<'_>,
		unit: UnitRef,
		city: CityRef,
		kind: i32,
		min_rate: i32,
	) -> bool {
		let prototype = scenario::unit_type(cx.gs, cx.gs.units[unit].r#type);
		let rounds = if prototype.rate_of_fire > min_rate {
			prototype.rate_of_fire
		} else {
			min_rate
		};
		let strength = prototype.bombard_strength;
		let (cx_, cy) = city_place(cx.gs, city);
		if kind == POPULATION {
			if cx.gs.cities[city].population.size > 1 {
				let base = cx.gs.scenario.rules.citizen_defence_bonus;
				let chance = chance_of(
					strength,
					defence_of(cx.gs, cx_, cy, base),
					"fighter_bombard_city",
				);
				if wins_one(cx.gs, chance, rounds) {
					let (owner, victim) =
						(cx.gs.units[unit].owner, i32::from(cx.gs.cities[city].owner));
					aggression(cx.gs, owner, victim);
					City::decrease_population(cx, city, 1, -1, false);
					if !is_multiplayer(cx.gs) {
						animate(cx, unit, cx_, cy, true);
					}
					let screen = cx.ui.screen_player();
					if cx.gs.units[unit].owner == screen
						|| i32::from(cx.gs.cities[city].owner) == screen
					{
						let name = cx.gs.cities[city].name.view().to_vec();
						text_param(cx, 0, &name);
						message(cx, cx_, cy, STR_POP_DESTROYED);
					}
					if on_screen(cx, cx_, cy) {
						let t = tile_at(cx.gs, cx_, cy);
						mark_seen(cx, t);
					}
					return true;
				}
			}
			if !is_multiplayer(cx.gs) {
				animate(cx, unit, cx_, cy, false);
			}
			let screen = cx.ui.screen_player();
			let owner = cx.gs.units[unit].owner;
			if owner != screen && i32::from(cx.gs.cities[city].owner) != screen {
				return true;
			}
			let key = failed_key(cx.gs, unit, owner == screen);
			message(cx, cx_, cy, key);
			return true;
		}
		if kind != TARGET_BUILDINGS {
			return false;
		}
		let base = cx.gs.scenario.rules.building_defence_bonus;
		let chance = chance_of(
			strength,
			defence_of(cx.gs, cx_, cy, base),
			"fighter_bombard_city",
		);
		if wins_one(cx.gs, chance, rounds) {
			let mut destroyed = false;
			let owner = cx.gs.units[unit].owner;
			if City::destroy_random_improvement(cx, city, owner) {
				let victim = i32::from(cx.gs.cities[city].owner);
				aggression(cx.gs, owner, victim);
				destroyed = true;
				animate(cx, unit, cx_, cy, true);
			}
			if on_screen(cx, cx_, cy) {
				let t = tile_at(cx.gs, cx_, cy);
				mark_seen(cx, t);
			}
			if destroyed {
				return true;
			}
		}
		animate(cx, unit, cx_, cy, false);
		if cx.gs.units[unit].owner != cx.ui.screen_player() {
			return true;
		}
		if scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).actions[1]
			& UnitPrototype::COLLATERAL_DAMAGE_ACTION
			!= 0
		{
			return true;
		}
		let key = failed_key(cx.gs, unit, true);
		message(cx, cx_, cy, key);
		true
	}

	pub fn artillery_attack(cx: &mut Cx<'_>, unit: UnitRef, direction: i32, x: i32, y: i32) {
		let (mut x, mut y) = (x, y);
		let (dx_storage, dy_storage) = neighbor_offset(direction);
		let (step_x, step_y) = (dx_storage, dy_storage);
		if is_multiplayer(cx.gs) && cx.ui.check_for_battles_in_tile(cx.gs, cx.es, x, y) {
			cx.es.temp_str[0] = 0;
			// A label the labels' table does not hold reads as empty, where
			// the original copies the text buffer's null.
			let notice = labels::get(cx.gs, cx.es, crate::labels::BOMBARD_IN_COMBAT)
				.unwrap_or_default()
				.to_vec();
			cx.es.temp_str.assign(&notice);
			let text = cx.es.temp_str.view().to_vec();
			cx.ui.log(cx.gs, cx.es, &text, x, y);
			return;
		}
		if x == NEIGHBOUR && y == NEIGHBOUR {
			let (ux, uy) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
			x = cx.gs.scenario.map.wrap_x(ux + step_x);
			y = cx.gs.scenario.map.wrap_y(uy + step_y);
		}
		let city = city_at(cx.gs, x, y);
		if let Some(city) = city {
			let mut nothing_destroyed: u8 = 0;
			let cls = scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).unit_class;
			if cls == UnitPrototype::LAND || cls == UnitPrototype::SEA {
				let (city_x, city_y) = city_place(cx.gs, city);
				let bonus = tile_bonus(cx.gs, city_x, city_y);
				let strength = if cls == UnitPrototype::LAND {
					City::bombard_defence(cx.gs, city)
				} else {
					City::naval_bombard_defence(cx.gs, city)
				};
				let defence = (strength * (bonus + 100)) / 100;
				if defence > 0 {
					let prototype = scenario::unit_type(cx.gs, cx.gs.units[unit].r#type);
					let (bombard, rounds) = (prototype.bombard_strength, prototype.rate_of_fire);
					let chance = chance_of(bombard, defence, "fighter_bombard_tile");
					if !wins_one(cx.gs, chance, rounds) {
						animate(cx, unit, x, y, false);
						return;
					}
					let (owner, victim) =
						(cx.gs.units[unit].owner, i32::from(cx.gs.cities[city].owner));
					aggression(cx.gs, owner, victim);
					let building = if cls == UnitPrototype::LAND {
						City::bombard_building(cx, city, Some(&mut nothing_destroyed))
					} else {
						City::naval_bombard_building(cx, city, Some(&mut nothing_destroyed))
					};
					animate(cx, unit, x, y, true);
					if nothing_destroyed == 0 {
						let screen = cx.ui.screen_player();
						if cx.gs.units[unit].owner == screen
							|| i32::from(cx.gs.cities[city].owner) == screen
						{
							let name = cx.gs.cities[city].name.view().to_vec();
							text_param(cx, 0, &name);
							let record = scenario::building(cx.gs, building).name.view().to_vec();
							text_param(cx, 1, &record);
							let (city_x, city_y) = city_place(cx.gs, city);
							message(cx, city_x, city_y, STR_FACILITY_DESTROYED);
						}
						return;
					}
				}
			} else if cls == UnitPrototype::AIR {
				let targets = BattleManager::num_enemies(cx.gs, unit, x, y);
				let kinds = 4 + u32::from(targets > 8) + u32::from(targets > 4);
				let kind = draw(cx.gs, kinds);
				if BattleManager::city_artillery(cx, unit, city, kind, 0) {
					return;
				}
			}
		}

		let sea_lethal = Unit::has_ability(cx.gs, unit, UnitPrototype::LETHAL_SEA as i32);
		let land_lethal = Unit::has_ability(cx.gs, unit, UnitPrototype::LETHAL_LAND as i32);
		let owner = cx.gs.units[unit].owner;
		let Some(defender) = BattleManager::best_artillery_defender(
			cx.gs,
			unit,
			x,
			y,
			owner,
			land_lethal,
			sea_lethal,
		) else {
			if let Some(city) = city {
				let kind = draw(cx.gs, 2);
				BattleManager::city_artillery(cx, unit, city, kind, 0);
			} else {
				animate(cx, unit, x, y, false);
			}
			return;
		};
		let shows = BattleManager::shows_battle(cx, unit, defender, false);
		let orders = cx.gs.units[defender].orders;
		if orders != Unit::FORTIFIED && orders != Unit::AIR_SUPERIORITY {
			Unit::set_orders(cx, defender, Unit::NO_ORDERS);
		}
		let mut chance = BattleManager::defender_ratio(cx.gs, unit, defender, true, false);
		if shows {
			cx.gs.units[defender].animating_action = 1;
			cx.ui.set_animating(false);
			if !is_multiplayer(cx.gs) {
				cx.ui.show_tile(cx.gs, cx.es, x, y);
			}
			cx.ui.collect_units(cx.gs, cx.es);
			if !is_multiplayer(cx.gs) {
				cx.ui.run_animations(cx.gs, cx.es);
				cx.ui.wait(cx.gs, cx.es, START_PAUSE, false);
			}
		}
		// A ship in a city defends at half the odds, (chance + 1) * 0.5 as the
		// original's x87 code truncates it.
		if city.is_some()
			&& scenario::unit_type(cx.gs, cx.gs.units[defender].r#type).unit_class
				== UnitPrototype::SEA
		{
			chance = (chance + 1) / 2;
		}

		let mut hit = false;
		let mut killed = false;
		let mut round = 0;
		while round < scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).rate_of_fire {
			round += 1;
			if !wins(cx.gs, chance) {
				continue;
			}
			let damage = cx.gs.units[defender].damage + 1;
			cx.gs.units[defender].damage = if damage < 0 { 0 } else { damage };
			hit = true;
			animate(cx, unit, x, y, true);
			if shows && !is_multiplayer(cx.gs) {
				cx.ui.wait(cx.gs, cx.es, HIT_PAUSE, false);
			}
			let left = Unit::max_hit_points(cx.gs, defender) - cx.gs.units[defender].damage;
			if left == 1 {
				let (owner, victim) = (cx.gs.units[unit].owner, cx.gs.units[defender].owner);
				aggression(cx.gs, owner, victim);
				// A defender without a defence, or one the bombarder is not
				// lethal against, keeps its last hit point.
				let cls = scenario::unit_type(cx.gs, cx.gs.units[defender].r#type).unit_class;
				if Unit::defence_strength(cx.gs, defender) <= 0
					|| (cls == UnitPrototype::LAND && !land_lethal)
					|| (cls == UnitPrototype::SEA && !sea_lethal)
				{
					break;
				}
			} else if left <= 0 {
				killed = true;
				break;
			}
		}
		if killed {
			if shows && BattleManager::shows_battle(cx, unit, defender, true) {
				if is_multiplayer(cx.gs) {
					let (id, owner) = (cx.gs.units[defender].id, cx.gs.units[unit].owner);
					let now = civ3_core::timer::milliseconds();
					mp::queue_animation(cx.gs, id, Animation::DEATH, owner, now, !0, !0, !0, 0);
				} else {
					cx.ui
						.play_unit(cx.gs, cx.es, defender, Animation::DEATH, false);
				}
			}
			Unit::score_kill(cx, unit, defender, false);
			let killer = cx.gs.units[unit].owner;
			if is_multiplayer(cx.gs) {
				let id = cx.gs.units[defender].id;
				cx.ui.send_kill_unit(cx.gs, cx.es, id, killer, 0, 0, 0, 0);
			} else {
				Unit::kill(
					cx, defender, killer, false, false, false, false, false, false,
				);
			}
		}
		// The despawned defender is read and written all the same: the
		// deferred deletion keeps it.
		let screen = cx.ui.screen_player();
		let (owner, victim) = (cx.gs.units[unit].owner, cx.gs.units[defender].owner);
		if hit {
			if owner == screen || victim == screen {
				let air = scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).unit_class
					== UnitPrototype::AIR;
				let own = owner == screen;
				let key = match (own, air) {
					(true, true) => STR_UNIT_BOMB_SUCCEEDED,
					(true, false) => STR_UNIT_BOMBARD_SUCCEEDED,
					(false, true) => STR_THEIR_UNIT_BOMB_SUCCEEDED,
					(false, false) => STR_THEIR_UNIT_BOMBARD_SUCCEEDED,
				};
				message(cx, x, y, key);
			}
		} else {
			animate(cx, unit, x, y, false);
			let screen = cx.ui.screen_player();
			let (owner, victim) = (cx.gs.units[unit].owner, cx.gs.units[defender].owner);
			if owner == screen || victim == screen {
				let key = failed_key(cx.gs, unit, owner == screen);
				message(cx, x, y, key);
			}
		}
		if shows {
			cx.gs.units[defender].animating_action = 0;
			cx.ui.set_animating(false);
		}
	}

	pub fn cruise_attack(cx: &mut Cx<'_>, unit: UnitRef, direction: i32) {
		let (dx_storage, dy_storage) = neighbor_offset(direction);
		let (ux, uy) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
		let x = cx.gs.scenario.map.wrap_x(ux + dx_storage);
		let y = cx.gs.scenario.map.wrap_y(uy + dy_storage);
		let owner = cx.gs.units[unit].owner;
		match BattleManager::best_artillery_defender(cx.gs, unit, x, y, owner, true, true) {
			None => {
				if let Some(city) = city_at(cx.gs, x, y) {
					let kind = draw(cx.gs, 2);
					BattleManager::city_artillery(cx, unit, city, kind, 0);
				}
			}
			Some(defender) => {
				let shows = BattleManager::shows_battle(cx, unit, defender, false);
				let orders = cx.gs.units[defender].orders;
				if orders != Unit::FORTIFIED && orders != Unit::AIR_SUPERIORITY {
					Unit::set_orders(cx, defender, Unit::NO_ORDERS);
				}
				let chance = BattleManager::defender_ratio(cx.gs, unit, defender, true, false);
				if shows {
					cx.gs.units[defender].animating_action = 1;
					cx.ui.set_animating(true);
					if !is_multiplayer(cx.gs) {
						cx.ui.show_tile(cx.gs, cx.es, x, y);
					}
					cx.ui.collect_units(cx.gs, cx.es);
					cx.ui.run_animations(cx.gs, cx.es);
				}
				// odds always returns 1..1023: the original's separate
				// zero-odds removal path cannot run.
				let mut hit = false;
				let mut killed = false;
				let mut round = 0;
				while round < scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).rate_of_fire {
					round += 1;
					if !wins(cx.gs, chance) {
						continue;
					}
					if shows {
						cx.ui.run_animations(cx.gs, cx.es);
						if !is_multiplayer(cx.gs) {
							cx.ui.wait(cx.gs, cx.es, START_PAUSE, false);
						}
					}
					let damage = cx.gs.units[defender].damage + 1;
					cx.gs.units[defender].damage = if damage < 0 { 0 } else { damage };
					hit = true;
					if !is_multiplayer(cx.gs) {
						animate(cx, unit, x, y, true);
					}
					if shows && !is_multiplayer(cx.gs) {
						cx.ui.wait(cx.gs, cx.es, 200, false);
					}
					if Unit::max_hit_points(cx.gs, defender) - cx.gs.units[defender].damage <= 0 {
						let (owner, victim) =
							(cx.gs.units[unit].owner, cx.gs.units[defender].owner);
						aggression(cx.gs, owner, victim);
						killed = true;
						break;
					}
				}
				if killed {
					if shows && BattleManager::shows_battle(cx, unit, defender, true) {
						if is_multiplayer(cx.gs) {
							let (id, owner) = (cx.gs.units[defender].id, cx.gs.units[unit].owner);
							let now = civ3_core::timer::milliseconds();
							mp::queue_animation(
								cx.gs,
								id,
								Animation::DEATH,
								owner,
								now,
								!0,
								!0,
								!0,
								0,
							);
						} else {
							cx.ui
								.play_unit(cx.gs, cx.es, defender, Animation::DEATH, false);
						}
					}
					let killer = cx.gs.units[unit].owner;
					if is_multiplayer(cx.gs) {
						let id = cx.gs.units[defender].id;
						cx.ui.send_kill_unit(cx.gs, cx.es, id, killer, 0, 0, 0, 0);
					} else {
						Unit::kill(
							cx, defender, killer, false, false, false, false, false, false,
						);
					}
				} else if !hit && !is_multiplayer(cx.gs) {
					animate(cx, unit, x, y, false);
				}
				if shows {
					cx.gs.units[defender].animating_action = 0;
					cx.ui.set_animating(true);
				}
			}
		}
		if is_multiplayer(cx.gs) {
			let id = cx.gs.units[unit].id;
			cx.ui.send_kill_unit(cx.gs, cx.es, id, 0, 0, 0, 0, 0);
		} else {
			Unit::kill(cx, unit, 0, false, false, false, false, false, false);
		}
	}

	pub fn charm_attack(cx: &mut Cx<'_>, unit: UnitRef, direction: i32) {
		let mut direction_slot_storage = direction;
		let (dx_storage, dy_storage) = neighbor_offset(direction);
		let (ux, uy) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
		let x = cx.gs.scenario.map.wrap_x(ux + dx_storage);
		let y = cx.gs.scenario.map.wrap_y(uy + dy_storage);
		if let Some(city) = city_at(cx.gs, x, y) {
			if !City::has_charm_barrier(cx.gs, city) {
				animate(cx, unit, x, y, false);
				return;
			}
			let kind = draw(cx.gs, 3);
			if BattleManager::city_artillery(cx, unit, city, kind, 0) {
				return;
			}
		}
		let owner = cx.gs.units[unit].owner;
		let mut stack = Stack {
			next: &mut direction_slot_storage,
		};
		let first = |stack: &mut Stack<'_>, gs: &GameState| {
			if gs.scenario.map.in_bounds(x, y) {
				stack.first(gs, tile_at(gs, x, y))
			} else {
				-1
			}
		};
		let target = |gs: &mut GameState, defending_unit: Option<UnitRef>| match defending_unit {
			Some(d) => {
				Unit::containing_army(gs, d).is_none()
					&& scenario::unit_type(gs, gs.units[d].r#type).unit_class == UnitPrototype::LAND
					&& Unit::is_visible_to(gs, d, owner, 1)
			}
			None => false,
		};
		let mut defender = None;
		let mut slot = first(&mut stack, cx.gs);
		while slot != -1 {
			let d = find_unit(&cx.gs.unit_list, slot);
			if target(cx.gs, d)
				&& let Some(d) = d
			{
				// These discarded queries include moves_left's civilization
				// callback.
				Unit::fortification_bonus(cx.gs, d);
				if defender.is_none() {
					defender = Some(d);
				}
			}
			slot = stack.after(cx.gs);
		}
		let Some(defender) = defender else {
			return;
		};
		BattleManager::shows_battle(cx, unit, defender, false);
		let mut slot = first(&mut stack, cx.gs);
		while slot != -1 {
			let d = find_unit(&cx.gs.unit_list, slot);
			if target(cx.gs, d)
				&& let Some(d) = d
			{
				Unit::fortification_bonus(cx.gs, d);
				let chance = BattleManager::defender_ratio(cx.gs, unit, d, true, false);
				let mut round = 0;
				while round < scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).rate_of_fire {
					if wins(cx.gs, chance) {
						cx.gs.units[d].charmed = 1;
					}
					round += 1;
				}
			}
			slot = stack.after(cx.gs);
		}
	}
}
