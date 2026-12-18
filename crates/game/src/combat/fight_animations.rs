//! A battle's animations, the units facing each other or the attacker's
//! advance, the defender's fortifying, the attacker's return and the
//! attack of a bombarder, and a network game's queued fortifying.

use civ3_engine::animation::Animation;

use crate::battle_manager::BattleManager;
use crate::biq::unit_type::UnitPrototype;
use crate::combat::combat::{class_of, shows_battle_of};
use crate::map::map::neighbor_offset;
use crate::net::multiplayer::is_multiplayer;
use crate::state::{Cx, GameState, scenario};
use crate::unit::animation_queue as mp;
use crate::unit::unit_life::unit_set_moving;
use crate::unit::{Unit, UnitRef};

fn play(cx: &mut Cx<'_>, unit: UnitRef, kind: i32) {
	cx.ui.play_unit(cx.gs, cx.es, unit, kind, false);
}

fn complete(gs: &GameState, unit: UnitRef) -> bool {
	gs.units[unit].animation.status.is_done()
}

fn type_has(gs: &GameState, unit: UnitRef, ability: u32) -> bool {
	scenario::unit_type(gs, gs.units[unit].r#type).has_ability(ability as i32)
}

/// A unit's art has the animation of a kind.
pub(crate) fn art_has(cx: &Cx<'_>, unit: UnitRef, kind: i32) -> bool {
	let art = cx.gs.units[unit]
		.animation
		.info
		.expect("a unit on the map holds its art");
	cx.es.unit_type_arts[art].anim_exists(kind as u32) as u8 != 0
}

/// The map's pixels of a tile's x and y, before the animation's setters add
/// half a tile.
fn pixel_x(x: i32) -> i32 {
	(((x as u32) << 7) as i32) / 2
}
fn pixel_y(y: i32) -> i32 {
	(((y as u32) << 6) as i32) / 2
}

fn queue_fortify(gs: &mut GameState, unit: UnitRef, return_to_idle: u8) {
	let now = civ3_core::timer::milliseconds();
	let id = gs.units[unit].id;
	mp::queue_animation(
		gs,
		id,
		Animation::FORTIFY,
		-1,
		now,
		!0,
		!0,
		!0,
		return_to_idle,
	);
}

impl BattleManager {
	/// Battle animations: units turned a step at a time toward their
	/// battle's facing (0x004a51e0).
	pub fn prepare_turning_units(
		cx: &mut Cx<'_>,
		first: UnitRef,
		second: Option<UnitRef>,
		direction: i32,
	) {
		let ship = |gs: &GameState, unit: UnitRef| class_of(gs, unit) == UnitPrototype::SEA;
		let wrapped = |d: i32, by: i32, back: i32| if d + by <= 8 { d + by } else { d + back };
		let first_to = if ship(cx.gs, first) {
			wrapped(direction, 6, -2)
		} else {
			wrapped(direction, 7, -1)
		};
		let (mut second_to, mut second_steps) = (0, 0);
		let (mut first_up, mut second_up) = (false, false);
		// The steps from a direction to another, and whether they go up.
		let steps = |from: i32, to: i32, up: &mut bool| {
			let mut n = from - to;
			if n < 0 {
				n += 8;
			}
			if n > 4 {
				*up = true;
				n = 8 - n;
			}
			n
		};
		if let Some(second) = second {
			second_to = if ship(cx.gs, second) {
				wrapped(direction, 2, -6)
			} else {
				wrapped(direction, 1, -7)
			};
			second_steps = steps(
				cx.gs.units[second].animation.status.current_direction,
				second_to,
				&mut second_up,
			);
		}
		let first_steps = steps(
			cx.gs.units[first].animation.status.current_direction,
			first_to,
			&mut first_up,
		);
		// A step of a unit's facing from where its animation plays, round 1
		// to 8.
		let turn = |gs: &mut GameState, unit: UnitRef, to: i32, up: bool| {
			let animation = &mut gs.units[unit].animation;
			let from = animation.status.current_direction;
			if from == to {
				return;
			}
			animation.status.required_direction = if up {
				if from + 1 > 8 { from + 1 - 8 } else { from + 1 }
			} else if from - 1 == 0 {
				8
			} else {
				from - 1
			};
		};
		let mut i = 0;
		while i < first_steps.max(second_steps) {
			turn(cx.gs, first, first_to, first_up);
			if let Some(second) = second {
				turn(cx.gs, second, second_to, second_up);
			}
			cx.ui.run_animations(cx.gs, cx.es);
			i += 1;
		}
	}

	/// The attacker and the defender facing each other, and the defender
	/// fortifying where it may (0x004a4ee0).
	pub fn prepare_ranged_units_attack(cx: &mut Cx<'_>, attacker: UnitRef, defender: UnitRef) {
		let (attack_direction, defence_direction) = {
			let battle_manager = &cx.gs.scenario.battle_manager;
			(
				battle_manager.attack_direction,
				battle_manager.defence_direction,
			)
		};
		if type_has(cx.gs, attacker, UnitPrototype::ROTATE_BEFORE_ATTACK) {
			if type_has(cx.gs, defender, UnitPrototype::ROTATE_BEFORE_ATTACK) {
				BattleManager::prepare_turning_units(
					cx,
					attacker,
					Some(defender),
					attack_direction,
				);
			} else {
				cx.gs.units[defender].animation.status.required_direction = defence_direction;
				BattleManager::prepare_turning_units(cx, attacker, None, attack_direction);
			}
		} else {
			cx.gs.units[attacker].animation.status.required_direction = attack_direction;
			if type_has(cx.gs, defender, UnitPrototype::ROTATE_BEFORE_ATTACK) {
				let defence_direction = cx.gs.scenario.battle_manager.defence_direction;
				BattleManager::prepare_turning_units(cx, defender, None, defence_direction);
			} else {
				cx.gs.units[defender].animation.status.required_direction =
					cx.gs.scenario.battle_manager.defence_direction;
			}
		}
		if class_of(cx.gs, attacker) == UnitPrototype::SEA
			|| class_of(cx.gs, defender) == UnitPrototype::SEA
			|| cx.gs.units[defender].orders == Unit::FORTIFIED
			|| !art_has(cx, defender, Animation::FORTIFY)
		{
			return;
		}
		if is_multiplayer(cx.gs) {
			return queue_fortify(cx.gs, defender, 0);
		}
		play(cx, defender, Animation::FORTIFY);
	}

	/// The attacker advanced halfway toward the defender's tile
	/// (0x004a4be0).
	pub fn advance_attacker(cx: &mut Cx<'_>, attacker: UnitRef, defender: UnitRef) {
		let (attack_direction, ax, ay) = {
			let battle_manager = &cx.gs.scenario.battle_manager;
			(
				battle_manager.attack_direction,
				battle_manager.attacker_x,
				battle_manager.attacker_y,
			)
		};
		let (dx, dy) = neighbor_offset(attack_direction);
		let x = (pixel_x(ax) + pixel_x(ax + dx)) / 2;
		let y = (pixel_y(ay) + pixel_y(ay + dy)) / 2;
		{
			let animation = &mut cx.gs.units[attacker].animation;
			animation.set_requested_xy(x, y);
			animation.status.set_required_animation(Animation::IDLE);
			animation.status.required_direction = attack_direction;
		}
		if !BattleManager::shows_battle(cx, attacker, defender, true) {
			cx.gs.units[attacker].animation.set_current_xy(x, y);
			cx.ui.run_animations(cx.gs, cx.es);
			return;
		}
		unit_set_moving(cx, attacker, 1);
		if cx.gs.units[defender].orders != Unit::FORTIFIED
			&& art_has(cx, defender, Animation::FORTIFY)
		{
			if is_multiplayer(cx.gs) {
				queue_fortify(cx.gs, defender, 1);
			} else {
				play(cx, defender, Animation::FORTIFY);
				cx.gs.units[defender]
					.animation
					.status
					.set_required_animation(Animation::IDLE);
			}
		}
		while !complete(cx.gs, attacker) {
			cx.ui.run_animations(cx.gs, cx.es);
			is_multiplayer(cx.gs);
		}
	}

	/// The battle's animation begun: the two facing each other where both
	/// have ranged attacks and the attacker may not retreat, else the
	/// attacker's advance (0x004a8240).
	pub fn prepare_engagement(cx: &mut Cx<'_>, attacker: UnitRef, defender: UnitRef) {
		if Unit::has_ability(
			cx.gs,
			attacker,
			UnitPrototype::RANGED_ATTACK_ANIMATIONS as i32,
		) && Unit::has_ability(
			cx.gs,
			defender,
			UnitPrototype::RANGED_ATTACK_ANIMATIONS as i32,
		) && cx.gs.scenario.battle_manager.attacker_may_retreat == 0
		{
			BattleManager::prepare_ranged_units_attack(cx, attacker, defender);
			cx.gs.scenario.battle_manager.attacker_advanced = 0;
		} else {
			let battle_manager = &cx.gs.scenario.battle_manager;
			let (attack_direction, defence_direction) = (
				battle_manager.attack_direction,
				battle_manager.defence_direction,
			);
			cx.gs.units[attacker].animation.status.required_direction = attack_direction;
			cx.gs.units[defender].animation.status.required_direction = defence_direction;
			BattleManager::advance_attacker(cx, attacker, defender);
			cx.gs.scenario.battle_manager.attacker_advanced = 1;
		}
		if !BattleManager::shows_battle(cx, attacker, defender, true) {
			return;
		}
		let fighting = |gs: &GameState, unit: UnitRef| {
			let kind = gs.units[unit].animation.status.current_animation;
			kind == 3 || kind == 4 || kind == 5
		};
		if !fighting(cx.gs, defender) {
			cx.gs.units[defender]
				.animation
				.status
				.set_required_animation(Animation::ATTACK);
		}
		if !fighting(cx.gs, attacker) {
			cx.gs.units[attacker]
				.animation
				.status
				.set_required_animation(Animation::FORTIFY);
		}
		if !is_multiplayer(cx.gs) {
			cx.ui.wait(cx.gs, cx.es, 650, false);
		}
		cx.gs.units[attacker]
			.animation
			.status
			.set_required_animation(Animation::ATTACK);
	}

	/// The attacker walked back to its own tile (0x004a4b30).
	pub fn withdraw_attacker(cx: &mut Cx<'_>, unit: UnitRef) {
		let (x, y, defence_direction, defender) = {
			let battle_manager = &cx.gs.scenario.battle_manager;
			(
				pixel_x(battle_manager.attacker_x),
				pixel_y(battle_manager.attacker_y),
				battle_manager.defence_direction,
				battle_manager.defender,
			)
		};
		{
			let animation = &mut cx.gs.units[unit].animation;
			animation.set_requested_xy(x, y);
			animation.status.required_direction = defence_direction;
		}
		if !shows_battle_of(cx, Some(unit), defender, true) {
			cx.gs.units[unit].animation.set_current_xy(x, y);
			cx.ui.run_animations(cx.gs, cx.es);
			return;
		}
		cx.gs.units[unit]
			.animation
			.status
			.set_required_animation(Animation::IDLE);
		unit_set_moving(cx, unit, 1);
		while !complete(cx.gs, unit) {
			cx.ui.run_animations(cx.gs, cx.es);
			is_multiplayer(cx.gs);
		}
	}
}

impl Unit {
	/// A bombarder's attack facing a direction, and the unit's readiness in a
	/// network game, which queues a fortified unit's fortifying (0x005c8180).
	pub fn draw_artillery_attack(cx: &mut Cx<'_>, unit: UnitRef, direction: i32) {
		if cx.gs.units[unit].animation.show_attack_once(cx.es) {
			return;
		}
		cx.ui.set_animating(true);
		let army = Unit::army_type(cx.gs, unit);
		let rotates = |gs: &GameState, t: i32| {
			scenario::unit_type(gs, t).has_ability(UnitPrototype::ROTATE_BEFORE_ATTACK as i32)
		};
		let own = cx.gs.units[unit].r#type;
		let turns = if army != -1 {
			rotates(cx.gs, own) || rotates(cx.gs, army)
		} else {
			rotates(cx.gs, own)
		};
		if turns {
			BattleManager::prepare_turning_units(cx, unit, None, direction);
		} else {
			cx.gs.units[unit].animation.status.required_direction = direction;
		}
		if scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).unit_class != UnitPrototype::SEA {
			play(cx, unit, Animation::FORTIFY);
		}
		play(cx, unit, Animation::ATTACK);
		cx.gs.units[unit]
			.animation
			.status
			.set_required_animation(Animation::IDLE);
		cx.ui.run_animations(cx.gs, cx.es);
		cx.ui.set_animating(false);
	}

	/// Its readiness in a network game, which queues a fortified unit's
	/// fortifying where nothing of it is queued (0x005cd490).
	pub fn set_network_ready(gs: &mut GameState, unit: UnitRef, ready: bool) {
		gs.units[unit].network_ready = u8::from(ready);
		if !ready || gs.units[unit].orders != Unit::FORTIFIED || !is_multiplayer(gs) {
			return;
		}
		let id = gs.units[unit].id;
		if mp::animation_queued(gs, id) || mp::move_queued(gs, id) {
			return;
		}
		let now = civ3_core::timer::milliseconds();
		mp::queue_animation(gs, id, Animation::FORTIFY, -1, now, !0, !0, !0, 0);
	}
}
