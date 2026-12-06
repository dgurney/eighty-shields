//! A battle's animations, the units facing each other or the attacker's
//! advance, the defender's fortifying, the attacker's return and the
//! attack of a bombarder, and a network game's queued fortifying.

use civ3_engine::animation::{Animation, AnimationSummary};

use crate::biq::unit_type::UnitType;
use crate::combat::combat::{class_of, shows_battle_of};
use crate::fighter::Fighter;
use crate::map::map::neighbor_offset;
use crate::net::multiplayer::is_multiplayer;
use crate::state::{Cx, GameState, scenario};
use crate::unit::animation_queue as mp;
use crate::unit::unit_life::unit_set_moving;
use crate::unit::{Unit, UnitRef};

const walk: i32 = Animation::idle;
const fortify: i32 = Animation::fortify;

fn play(cx: &mut Cx<'_>, u: UnitRef, kind: i32) {
	cx.ui.play_unit(cx.gs, cx.es, u, kind, false);
}

fn complete(gs: &GameState, u: UnitRef) -> bool {
	AnimationSummary::complete(&gs.units[u].animation)
}

fn type_has(gs: &GameState, u: UnitRef, ability: u32) -> bool {
	scenario::unit_type(gs, gs.units[u].r#type).has_ability(ability as i32)
}

/// A unit's art has the animation of a kind.
pub(crate) fn art_has(cx: &Cx<'_>, u: UnitRef, kind: i32) -> bool {
	let art = cx.gs.units[u]
		.animation
		.info
		.expect("a unit on the map holds its art");
	cx.es.unit_type_arts[art].has(kind as u32) as u8 != 0
}

/// The map's pixels of a tile's x and y, before the animation's setters add
/// half a tile.
fn pixel_x(x: i32) -> i32 {
	(((x as u32) << 7) as i32) / 2
}
fn pixel_y(y: i32) -> i32 {
	(((y as u32) << 6) as i32) / 2
}

fn queue_fortify(gs: &mut GameState, u: UnitRef, flag_b: u8) {
	let now = civ3_core::timer::milliseconds();
	let id = gs.units[u].id;
	mp::queue_animation(gs, id, fortify, -1, now, !0, !0, !0, flag_b);
}

impl Fighter {
	/// Battle animations: units turned a step at a time toward their
	/// battle's facing (0x004a51e0).
	pub fn animate_turn(cx: &mut Cx<'_>, first: UnitRef, second: Option<UnitRef>, direction: i32) {
		let ship = |gs: &GameState, u: UnitRef| class_of(gs, u) == UnitType::sea;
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
				cx.gs.units[second].animation.playing_direction,
				second_to,
				&mut second_up,
			);
		}
		let first_steps = steps(
			cx.gs.units[first].animation.playing_direction,
			first_to,
			&mut first_up,
		);
		// A step of a unit's facing from where its animation plays, round 1
		// to 8.
		let turn = |gs: &mut GameState, u: UnitRef, to: i32, up: bool| {
			let a = &mut gs.units[u].animation;
			let from = a.playing_direction;
			if from == to {
				return;
			}
			a.direction = if up {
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
	pub fn animate_face(cx: &mut Cx<'_>, attacker: UnitRef, defender: UnitRef, direction: i32) {
		let (attack_direction, defence_direction) = {
			let f = &cx.gs.scenario.fighter;
			(f.attack_direction, f.defence_direction)
		};
		if type_has(cx.gs, attacker, UnitType::rotate_before_attack) {
			if type_has(cx.gs, defender, UnitType::rotate_before_attack) {
				Fighter::animate_turn(cx, attacker, Some(defender), attack_direction);
			} else {
				cx.gs.units[defender].animation.direction = defence_direction;
				Fighter::animate_turn(cx, attacker, None, attack_direction);
			}
		} else {
			cx.gs.units[attacker].animation.direction = attack_direction;
			if type_has(cx.gs, defender, UnitType::rotate_before_attack) {
				let defence_direction = cx.gs.scenario.fighter.defence_direction;
				Fighter::animate_turn(cx, defender, None, defence_direction);
			} else {
				cx.gs.units[defender].animation.direction =
					cx.gs.scenario.fighter.defence_direction;
			}
		}
		if class_of(cx.gs, attacker) == UnitType::sea
			|| class_of(cx.gs, defender) == UnitType::sea
			|| cx.gs.units[defender].state == Unit::fortified
			|| !art_has(cx, defender, fortify)
		{
			return;
		}
		if is_multiplayer(cx.gs) {
			return queue_fortify(cx.gs, defender, 0);
		}
		play(cx, defender, fortify);
	}

	/// The attacker advanced halfway toward the defender's tile
	/// (0x004a4be0).
	pub fn animate_advance(cx: &mut Cx<'_>, attacker: UnitRef, defender: UnitRef) {
		let (mut dx, mut dy) = (0, 0);
		let (attack_direction, ax, ay) = {
			let f = &cx.gs.scenario.fighter;
			(f.attack_direction, f.attacker_x, f.attacker_y)
		};
		neighbor_offset(attack_direction, &mut dx, &mut dy);
		let x = (pixel_x(ax) + pixel_x(ax + dx)) / 2;
		let y = (pixel_y(ay) + pixel_y(ay + dy)) / 2;
		{
			let a = &mut cx.gs.units[attacker].animation;
			a.set_target(x, y);
			a.queued_kind = walk;
			a.direction = attack_direction;
		}
		if !Fighter::shows_battle(cx, attacker, defender, true) {
			cx.gs.units[attacker].animation.set_position(x, y);
			cx.ui.run_animations(cx.gs, cx.es);
			return;
		}
		unit_set_moving(cx, attacker, 1);
		if cx.gs.units[defender].state != Unit::fortified && art_has(cx, defender, fortify) {
			if is_multiplayer(cx.gs) {
				queue_fortify(cx.gs, defender, 1);
			} else {
				play(cx, defender, fortify);
				cx.gs.units[defender].animation.queued_kind = walk;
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
	pub fn animate_start(cx: &mut Cx<'_>, attacker: UnitRef, defender: UnitRef) {
		if Unit::has_ability(cx.gs, attacker, UnitType::ranged_attack_animations as i32)
			&& Unit::has_ability(cx.gs, defender, UnitType::ranged_attack_animations as i32)
			&& cx.gs.scenario.fighter.attacker_may_retreat == 0
		{
			let attack_direction = cx.gs.scenario.fighter.attack_direction;
			Fighter::animate_face(cx, attacker, defender, attack_direction);
			cx.gs.scenario.fighter.unknown_0b = 0;
		} else {
			let f = &cx.gs.scenario.fighter;
			let (attack_direction, defence_direction) = (f.attack_direction, f.defence_direction);
			cx.gs.units[attacker].animation.direction = attack_direction;
			cx.gs.units[defender].animation.direction = defence_direction;
			Fighter::animate_advance(cx, attacker, defender);
			cx.gs.scenario.fighter.unknown_0b = 1;
		}
		if !Fighter::shows_battle(cx, attacker, defender, true) {
			return;
		}
		let fighting = |gs: &GameState, u: UnitRef| {
			let kind = gs.units[u].animation.kind;
			kind == 3 || kind == 4 || kind == 5
		};
		if !fighting(cx.gs, defender) {
			cx.gs.units[defender].animation.queued_kind = Animation::attack;
		}
		if !fighting(cx.gs, attacker) {
			cx.gs.units[attacker].animation.queued_kind = fortify;
		}
		if !is_multiplayer(cx.gs) {
			cx.ui.wait(cx.gs, cx.es, 650, false);
		}
		cx.gs.units[attacker].animation.queued_kind = Animation::attack;
	}

	/// The attacker walked back to its own tile (0x004a4b30).
	pub fn animate_end(cx: &mut Cx<'_>, u: UnitRef) {
		let (x, y, defence_direction, defender) = {
			let f = &cx.gs.scenario.fighter;
			(
				pixel_x(f.attacker_x),
				pixel_y(f.attacker_y),
				f.defence_direction,
				f.defender,
			)
		};
		{
			let a = &mut cx.gs.units[u].animation;
			a.set_target(x, y);
			a.direction = defence_direction;
		}
		if !shows_battle_of(cx, Some(u), defender, true) {
			cx.gs.units[u].animation.set_position(x, y);
			cx.ui.run_animations(cx.gs, cx.es);
			return;
		}
		cx.gs.units[u].animation.queued_kind = walk;
		unit_set_moving(cx, u, 1);
		while !complete(cx.gs, u) {
			cx.ui.run_animations(cx.gs, cx.es);
			is_multiplayer(cx.gs);
		}
	}
}

impl Unit {
	/// A bombarder's attack facing a direction, and the unit's readiness in a
	/// network game, which queues a fortified unit's fortifying (0x005c8180).
	pub fn play_attack_animation(cx: &mut Cx<'_>, unit: UnitRef, direction: i32) {
		let u = unit;
		if cx.gs.units[u].animation.show_attack_once(cx.es) as u8 != 0 {
			return;
		}
		cx.ui.set_animating(true);
		let army = Unit::army_type(cx.gs, u);
		let rotates = |gs: &GameState, t: i32| {
			scenario::unit_type(gs, t).has_ability(UnitType::rotate_before_attack as i32)
		};
		let own = cx.gs.units[u].r#type;
		let turns = if army != -1 {
			rotates(cx.gs, own) || rotates(cx.gs, army)
		} else {
			rotates(cx.gs, own)
		};
		if turns {
			Fighter::animate_turn(cx, u, None, direction);
		} else {
			cx.gs.units[u].animation.direction = direction;
		}
		if scenario::unit_type(cx.gs, cx.gs.units[u].r#type).unit_class != UnitType::sea {
			play(cx, u, fortify);
		}
		play(cx, u, Animation::attack);
		cx.gs.units[u].animation.queued_kind = Animation::idle;
		cx.ui.run_animations(cx.gs, cx.es);
		cx.ui.set_animating(false);
	}

	/// Its readiness in a network game, which queues a fortified unit's
	/// fortifying where nothing of it is queued (0x005cd490).
	pub fn set_network_ready(gs: &mut GameState, unit: UnitRef, ready: bool) {
		gs.units[unit].network_ready = u8::from(ready);
		if !ready || gs.units[unit].state != Unit::fortified || is_multiplayer(gs) as u8 == 0 {
			return;
		}
		let id = gs.units[unit].id;
		if mp::animation_queued(gs, id) || mp::move_queued(gs, id) {
			return;
		}
		let now = civ3_core::timer::milliseconds();
		mp::queue_animation(gs, id, fortify, -1, now, !0, !0, !0, 0);
	}
}
