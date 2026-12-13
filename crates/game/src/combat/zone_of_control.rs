//! The zone of control (C3X's Fighter_apply_zone_of_control), a free
//! attack on moving units.

use civ3_base::x86::divide_error;
use civ3_engine::animation::Animation;

use crate::audio_policy::play_civ_sound;
use crate::battle_manager::BattleManager;
use crate::biq::unit_type::UnitPrototype;
use crate::city::{City, CityRef};
use crate::combat::combat::class_of;
use crate::combat::fight_animations::art_has;
use crate::game::clamp_int;
use crate::map::map::{city_at, neighbor_offset};
use crate::net::civ3_peer::Civ3Peer;
use crate::net::multiplayer::is_multiplayer;
use crate::player::Leader;
use crate::source_literals::PATH_OPPOSITE;
use crate::state::map::tile_at;
use crate::state::units::Stack;
use crate::state::{Cx, GameState, scenario};
use crate::unit::animation_queue as mp;
use crate::unit::{Unit, UnitRef, find_unit};

/// The fortified state, whose unit does not play its fortify animation.
const FORTIFIED: i32 = Unit::FORTIFIED;
/// The sound of a city's defences hitting a ship (play_civ_sound's
/// index).
const COASTAL_FIRE_SOUND: u32 = 0x11;
/// How long the screen waits after a battle it does not show (ms).
const UNSEEN_WAIT: i32 = 500;
const NEIGHBOURS: i32 = 8;

fn has(gs: &GameState, u: UnitRef, ability: u32) -> bool {
	Unit::has_ability(gs, u, ability as i32)
}

/// Its bombard strength, but none for a cruise missile.
fn bombard(gs: &GameState, u: UnitRef) -> i32 {
	let b = scenario::unit_type(gs, gs.units[u].r#type).bombard_strength;
	if b > 0 && !has(gs, u, UnitPrototype::CRUISE_MISSILE) {
		b
	} else {
		0
	}
}

/// Whether a unit exerts a zone of control: one with an attack or a
/// bombard in an army, in a fortress or, of a land unit, in a town with
/// defences; else one whose type has the flag.
fn exerts(gs: &mut GameState, u: UnitRef) -> bool {
	if Unit::attack_strength(gs, u) > 0 || bombard(gs, u) > 0 {
		if Unit::containing_army(gs, u).is_some() {
			return true;
		}
		let (x, y) = (gs.units[u].x, gs.units[u].y);
		if gs.tiles[tile_at(gs, x, y)].has_fortress(0) {
			return true;
		}
		if let Some(city) = city_at(gs, x, y)
			&& class_of(gs, u) == UnitPrototype::LAND
			&& City::is_walled_town(gs, city)
		{
			return true;
		}
	}
	scenario::unit_type(gs, gs.units[u].r#type).zone_of_control != 0
}

/// The strength of its free attack: the greater of its attack and its
/// bombard.
fn strength(gs: &mut GameState, u: UnitRef) -> i32 {
	let b = bombard(gs, u);
	let a = Unit::attack_strength(gs, u);
	if a > b { a } else { b }
}

fn is_enemy(gs: &GameState, player: i32, u: UnitRef) -> bool {
	Leader::at_war_with_unit(gs, player, u) != 0
}

fn sees(gs: &GameState, u: UnitRef, player: i32) -> bool {
	Unit::is_visible_to(gs, u, player, 1)
}

/// The animation of the unit that attacks, facing the unit it attacks: its
/// fortify animation first where it has one and is not fortified, then its
/// attack, played here or sent to the other players of a network game.
fn animate(cx: &mut Cx<'_>, by: UnitRef, u: UnitRef, to_x: i32, to_y: i32, facing: i32) {
	if !is_multiplayer(cx.gs) {
		cx.ui.show_tile(cx.gs, cx.es, to_x, to_y);
	}
	cx.ui.run_animations(cx.gs, cx.es);
	cx.gs.units[by].animation.status.required_direction = facing;
	if !BattleManager::shows_battle(cx, by, u, true) {
		if !is_multiplayer(cx.gs) {
			cx.ui.wait(cx.gs, cx.es, UNSEEN_WAIT, false);
		}
		return;
	}
	cx.ui.set_animating(true);
	if cx.gs.units[by].orders != FORTIFIED && art_has(cx, by, Animation::FORTIFY) {
		if is_multiplayer(cx.gs) {
			let tick = civ3_core::timer::milliseconds();
			let id = cx.gs.units[by].id;
			mp::queue_animation(cx.gs, id, Animation::FORTIFY, -1, tick, !0, !0, !0, 0);
		} else {
			cx.ui.play_unit(cx.gs, cx.es, by, Animation::FORTIFY, false);
		}
	}
	if is_multiplayer(cx.gs) {
		let tick = civ3_core::timer::milliseconds();
		Civ3Peer::add_animation(
			cx.gs,
			Some(by),
			Animation::ATTACK,
			-1,
			1,
			-1,
			-1,
			-1,
			0,
			tick,
			-1,
		);
	} else {
		cx.ui.play_unit(cx.gs, cx.es, by, Animation::ATTACK, false);
		cx.ui.set_animating(false);
		cx.gs.units[by]
			.animation
			.status
			.set_required_animation(Animation::IDLE);
	}
}

impl BattleManager {
	pub fn zone_of_control_fire(
		cx: &mut Cx<'_>,
		u: UnitRef,
		from_x: i32,
		from_y: i32,
		to_x: i32,
		to_y: i32,
	) {
		if Unit::defence_strength(cx.gs, u) <= 0 {
			return;
		}
		let unit_class = class_of(cx.gs, u);
		let hit_points = |gs: &GameState| {
			let left = Unit::max_hit_points(gs, u) - gs.units[u].damage;
			clamp_int(left, 0, 9999)
		};
		if unit_class == UnitPrototype::LAND && hit_points(cx.gs) <= 1 {
			return;
		}
		if unit_class == UnitPrototype::SEA && hit_points(cx.gs) <= 1 {
			return;
		}

		let mut s_storage = 0;
		let mut s = Stack {
			next: &mut s_storage,
		};
		let mut best = 0;
		let mut best_city: Option<CityRef> = None;
		let mut best_unit: Option<UnitRef> = None;
		let mut facing = 0;
		for n in 1..=NEIGHBOURS {
			let (dx, dy) = neighbor_offset(n);
			let map = &cx.gs.scenario.map;
			let x = map.wrap_x(from_x + dx);
			let y = map.wrap_y(from_y + dy);
			if x < 0 || x >= map.width || y < 0 || y >= map.height {
				continue;
			}
			let apart = map.distance_x(x, to_x) + map.distance_y(y, to_y);
			if apart / 2 != 1 {
				continue;
			}
			// A sea unit meets the ships of the water and the coastal cities
			// around it, a land unit the land units of the land.
			let mover = class_of(cx.gs, u);
			if mover == UnitPrototype::SEA {
				let t = &cx.gs.tiles[tile_at(cx.gs, x, y)];
				if !t.is_water() && !t.has_city() {
					continue;
				}
				if let Some(city) = city_at(cx.gs, x, y) {
					let owner = i32::from(cx.gs.cities[city].owner);
					if sees(cx.gs, u, owner) && is_enemy(cx.gs, owner, u) {
						let naval = City::naval_power(cx.gs, city);
						if naval > best {
							best = naval;
							best_city = Some(city);
							best_unit = None;
							facing = 0;
						}
					}
				}
			} else if mover != UnitPrototype::LAND || cx.gs.tiles[tile_at(cx.gs, x, y)].is_water() {
				continue;
			}
			if !cx.gs.scenario.map.in_bounds(x, y) {
				continue;
			}
			let mut id = s.first(cx.gs, tile_at(cx.gs, x, y));
			while id != -1 {
				if let Some(v) = find_unit(&cx.gs.unit_list, id)
					&& class_of(cx.gs, v) == mover
					&& exerts(cx.gs, v)
					&& sees(cx.gs, u, cx.gs.units[v].owner)
					&& is_enemy(cx.gs, cx.gs.units[v].owner, u)
				{
					let hit = strength(cx.gs, v);
					if hit > best {
						best = hit;
						best_city = None;
						best_unit = Some(v);
						facing = PATH_OPPOSITE[n as usize];
					}
				}
				id = s.after(cx.gs);
			}
		}
		if best == 0 {
			return;
		}

		// The unit's chance of holding out, out of 1024, as the battle's
		// odds of a defence of 16 times its strength against the attack.
		let defence = Unit::defence_strength(cx.gs, u);
		let total = (((defence as u32) << 4) as i32) + best;
		let scaled = ((defence as u32) << 14) as i32;
		if total == 0 || (scaled == i32::MIN && total == -1) {
			divide_error("BattleManager::zone_of_control_fire");
		}
		let chance = (scaled / total).clamp(1, 0x3ff);
		if (cx.gs.game.random.draw(0x400) & 0xFFFF) < chance {
			return;
		}

		let screen = cx.ui.screen_player();
		if let Some(city) = best_city {
			if i32::from(cx.gs.cities[city].owner) == screen || cx.gs.units[u].owner == screen {
				play_civ_sound(cx, COASTAL_FIRE_SOUND);
			}
		} else if let Some(by) = best_unit
			&& cx.gs.units[by].animation.holds_art != 0
			&& BattleManager::shows_battle(cx, by, u, false)
		{
			animate(cx, by, u, to_x, to_y, facing);
		}
		// A hit point, as the original adds it: a damage that would wrap
		// past the largest is 0.
		let damage = cx.gs.units[u].damage + 1;
		cx.gs.units[u].damage = if damage < 0 { 0 } else { damage };
	}
}
