//! The battle (C3X's Fighter_fight): its set-up, the defensive bombard,
//! its rounds, and its outcome.

use civ3_base::crt::format::{Arg, sprintf};
use civ3_engine::animation::Animation;

use crate::audio_policy::play_civ_sound;
use crate::battle_manager::BattleManager;
use crate::biq::unit_type::UnitPrototype;
use crate::city::CityRef;
use crate::game::clamp_int;
use crate::map::map::city_at;
use crate::map::map_queries::nearest_city;
use crate::map::occupancy::count_units_at;
use crate::net::civ3_peer::Civ3Peer;
use crate::net::multiplayer::{is_multiplayer, is_multiplayer_host};
use crate::player::Leader;
use crate::state::{Cx, GameState, labels, player, scenario};
use crate::unit::animation_queue as mp;
use crate::unit::{Unit, UnitRef, find_unit};

/// The status bit of a unit that has attacked this turn.
const ATTACKED: u32 = 0x04;
/// The states a defender keeps, fortified and air superiority, and the animations:
/// idle, attack, death and fortify (Animation's kinds), and the direction a
/// fortified unit faces (3) [guess: why].
const FORTIFIED: i32 = Unit::FORTIFIED;
const AIR_SUPERIORITY: i32 = Unit::AIR_SUPERIORITY;
const IDLE: i32 = Animation::IDLE;
const ATTACK: i32 = Animation::ATTACK;
const DEATH: i32 = Animation::DEATH;
const FORTIFY: i32 = Animation::FORTIFY;
const FORTIFIED_FACING: i32 = 3;
const MOST_HIT_POINTS: i32 = 9999;
/// The pauses of the animations, in milliseconds, and the sound of a
/// battle met out of sight in a network game.
const DEFENDER_CHANGED: u32 = 100;
const ATTACKER_CHANGED: u32 = 200;
const ROUND_PAUSE: u32 = 0x28a;
const NO_ANIMATION: u32 = 250;
const BATTLE_SOUND: u32 = 0x2f;
/// The text labels of the messages, by their offsets in the labels: a
/// network game's battle met near a city or not, and its end won or lost,
/// near a city or not.
const ATTACKED_NEAR: u32 = 0xa4;
const ATTACKED_FAR: u32 = 0xa0;
const WON_NEAR: u32 = 0x3c;
const WON_FAR: u32 = 0x40;
const LOST_NEAR: u32 = 0x44;
const LOST_FAR: u32 = 0x48;
/// A city found by nearest_city names a message only this near, in moves.
const NEAR_CITY: i32 = 6;

/// The battle's attacker and defender, as the record holds them each time
/// the original reads them.
fn att(gs: &GameState) -> UnitRef {
	gs.scenario
		.battle_manager
		.attacker
		.expect("the battle's attacker while it is fought")
}
fn def(gs: &GameState) -> UnitRef {
	gs.scenario
		.battle_manager
		.defender
		.expect("the battle's defender while it is fought")
}
fn shows(gs: &GameState) -> bool {
	gs.scenario.battle_manager.play_animations != 0
}

fn sees(cx: &mut Cx<'_>, attacker: Option<UnitRef>, defender: Option<UnitRef>) -> bool {
	crate::combat::combat::shows_battle_of(cx, attacker, defender, true)
}
/// Whether the screen shows the battle of the record's two.
fn sees_battle(cx: &mut Cx<'_>) -> bool {
	let (a, d) = (att(cx.gs), def(cx.gs));
	sees(cx, Some(a), Some(d))
}
fn has(gs: &GameState, unit: UnitRef, ability: u32) -> bool {
	Unit::has_ability(gs, unit, ability as i32)
}
fn hit_points_left(gs: &GameState, unit: UnitRef) -> i32 {
	Unit::max_hit_points(gs, unit) - gs.units[unit].damage
}
fn draw(gs: &mut GameState, limit: u32) -> i32 {
	gs.game.random.draw(limit) & 0xFFFF
}
fn wait(cx: &mut Cx<'_>, ms: u32) {
	cx.ui.wait(cx.gs, cx.es, ms as i32, false);
}
fn collect_units(cx: &mut Cx<'_>) {
	cx.ui.collect_units(cx.gs, cx.es);
}
fn play(cx: &mut Cx<'_>, unit: UnitRef, kind: i32) {
	cx.ui.play_unit(cx.gs, cx.es, unit, kind, false);
}
fn set_kind(gs: &mut GameState, unit: UnitRef, kind: i32) {
	gs.units[unit].animation.status.set_required_animation(kind);
}
fn set_opponent(gs: &mut GameState, unit: UnitRef, other: Option<UnitRef>) {
	gs.units[unit].battle.enemy_id = other.map_or(-1, |opponent| gs.units[opponent].id);
}
fn opponent(gs: &GameState, unit: UnitRef) -> Option<UnitRef> {
	find_unit(&gs.unit_list, gs.units[unit].battle.enemy_id)
}

/// The death of a unit: its animation, or in a network game its entry in
/// the queue of animations, with the time asked before it.
fn die(cx: &mut Cx<'_>, unit: UnitRef, player: i32) {
	if is_multiplayer(cx.gs) {
		let now = civ3_core::timer::milliseconds();
		let id = cx.gs.units[unit].id;
		mp::queue_animation(cx.gs, id, DEATH, player, now, !0, !0, !0, 0);
	} else {
		play(cx, unit, DEATH);
	}
}

/// A label's text. One the labels' table does not hold reads as empty,
/// where the original reads the text buffer's null.
fn text(cx: &Cx<'_>, label: u32) -> Vec<u8> {
	labels::get(cx.gs, cx.es, label)
		.unwrap_or_default()
		.to_vec()
}

/// The retreat bonus of a unit's experience level.
fn retreat_bonus(gs: &GameState, unit: UnitRef) -> i32 {
	scenario::record(gs.scenario.experience.as_deref(), gs.units[unit].experience).retreat_bonus
}

/// A unit's own name, or its type's.
fn name(gs: &GameState, unit_ref: UnitRef) -> Vec<u8> {
	let unit = &gs.units[unit_ref];
	if unit.name[0] != 0 {
		unit.name.view().to_vec()
	} else {
		scenario::unit_type(gs, unit.r#type).name.view().to_vec()
	}
}

/// The city nearest a unit on its landmass, of its owner, where it is near
/// enough to name.
fn nearest(gs: &mut GameState, unit: UnitRef) -> Option<CityRef> {
	let map = &gs.scenario.map;
	let (x, y, owner) = (gs.units[unit].x, gs.units[unit].y, gs.units[unit].owner);
	let index = (((map.width >> 1) as u32 * y as u32 + ((x as u32 & 0xFFFF) >> 1)) & 0xFFFF) as i32;
	let t = map.tile(gs, index);
	let landmass = gs.tiles[t].continent();
	let city = nearest_city(gs, x, y, owner, i32::from(landmass), -1, -1, None);
	city.filter(|_| gs.nearest_city_steps < NEAR_CITY)
}

fn log(cx: &mut Cx<'_>, x: i32, y: i32) {
	let text = cx.es.temp_str.view().to_vec();
	cx.ui.log(cx.gs, cx.es, &text, x, y);
}

/// A network game's message of the end of a battle out of sight of the
/// screen: to the winner's or the loser's player at the screen, naming the
/// city nearest the loser, of the loser's owner, if it is near.
fn tell_end(cx: &mut Cx<'_>, winner: UnitRef, loser: UnitRef) {
	if cx.ui.unit_on_screen(cx.gs, loser, 0, 0) {
		return;
	}
	let screen = cx.ui.screen_player();
	let won = cx.gs.units[winner].owner == screen;
	if !won && cx.gs.units[loser].owner != screen {
		return;
	}
	let city = nearest(cx.gs, loser);
	let us = if won { winner } else { loser };
	let them = if won { loser } else { winner };
	let (ours, theirs) = (name(cx.gs, us), name(cx.gs, them));
	let made = match city {
		Some(city) => {
			let format = text(cx, if won { WON_NEAR } else { LOST_NEAR });
			let city_name = cx.gs.cities[city].name.view().to_vec();
			sprintf(
				&format,
				&[
					Arg::Text(Some(&ours)),
					Arg::Text(Some(&theirs)),
					Arg::Text(Some(&city_name)),
				],
			)
		}
		_ => {
			let format = text(cx, if won { WON_FAR } else { LOST_FAR });
			sprintf(&format, &[Arg::Text(Some(&ours)), Arg::Text(Some(&theirs))])
		}
	};
	cx.es.temp_str.assign(&made);
	let (x, y) = (cx.gs.units[loser].x, cx.gs.units[loser].y);
	log(cx, x, y);
}

/// The end of a network game's battle for both units: idle, without an
/// opponent, and the animation sent.
fn forget(gs: &mut GameState, attacker: UnitRef, defender: UnitRef) {
	set_opponent(gs, attacker, None);
	set_opponent(gs, defender, None);
	Unit::set_network_ready(gs, attacker, true);
	Unit::set_network_ready(gs, defender, true);
}

/// The animation's end of the winner of an army's member's death, where
/// the loser's tile still has units of the kind the battle counts.
fn animate_end_if_more(cx: &mut Cx<'_>, unit: UnitRef) {
	let a = att(cx.gs);
	if !has(cx.gs, a, UnitPrototype::ARMY) || cx.gs.scenario.battle_manager.attacker_advanced == 0 {
		let map = &cx.gs.scenario.map;
		let (x, y) = (
			cx.gs.scenario.battle_manager.defender_x,
			cx.gs.scenario.battle_manager.defender_y,
		);
		let index =
			(((map.width >> 1) as u32 * y as u32 + ((x as u32 & 0xFFFF) >> 1)) & 0xFFFF) as i32;
		let t = map.tile(cx.gs, index);
		let water = cx.gs.tiles[t].is_water();
		if count_units_at(cx.gs, x, y, 6, -1, i32::from(water), -1) <= 0 {
			return;
		}
	}
	BattleManager::withdraw_attacker(cx, unit);
}

/// The unit of an army that fights the round, as Unit::army_fighter chooses
/// it; the army itself where it finds none, where the original reads
/// through its null.
fn fighter_of(gs: &mut GameState, unit: UnitRef, hit_points: i32, attacking: bool) -> UnitRef {
	Unit::army_fighter(gs, unit, hit_points, attacking).unwrap_or(unit)
}

/// The army a unit is in takes it as its top defender, where it is in one.
fn set_top_defender(gs: &mut GameState, army: Option<UnitRef>, unit: UnitRef) {
	if let Some(army) = army {
		gs.units[army].army_top_defender = gs.units[unit].id;
	}
}

impl BattleManager {
	pub fn attack(
		cx: &mut Cx<'_>,
		attacker: UnitRef,
		direction: i32,
		candidate: Option<UnitRef>,
	) -> bool {
		// A surface the original makes in its frame and never uses; its
		// constructor and destructor still run around the battle.
		let unused_surface = cx.ui.frame_surface(cx.gs, cx.es);
		let won = battle(cx, attacker, direction, candidate);
		cx.ui.end_frame_surface(cx.gs, cx.es, unused_surface);
		won
	}
}

fn battle(cx: &mut Cx<'_>, attacker: UnitRef, direction: i32, candidate: Option<UnitRef>) -> bool {
	let mut began = false;
	let mut decided = false;
	let mut won = false;
	if is_multiplayer(cx.gs) && opponent(cx.gs, attacker).is_some() {
		if is_multiplayer(cx.gs) {
			let other = opponent(cx.gs, attacker).expect("the opponent found above");
			BattleManager::initialize_battle_mp(cx, attacker, other, direction);
		}
	} else {
		BattleManager::initialize_battle(cx, attacker, direction, candidate);
		began = true;
		let d = cx.gs.scenario.battle_manager.defender;
		if is_multiplayer(cx.gs)
			&& let Some(d) = d
			&& cx.gs.units[d].owner == cx.ui.screen_player()
			&& !cx.ui.unit_on_screen(cx.gs, d, 0, 0)
		{
			cx.es.temp_str[0] = 0;
			match nearest(cx.gs, def(cx.gs)) {
				Some(city) => {
					let format = text(cx, ATTACKED_NEAR);
					let city_name = cx.gs.cities[city].name.view().to_vec();
					let made = sprintf(&format, &[Arg::Text(Some(&city_name))]);
					cx.es.temp_str.assign(&made);
				}
				_ => {
					let message = text(cx, ATTACKED_FAR);
					cx.es.temp_str.assign(&message);
				}
			}
			let a = att(cx.gs);
			let (x, y) = (cx.gs.units[a].x, cx.gs.units[a].y);
			log(cx, x, y);
			play_civ_sound(cx, BATTLE_SOUND);
		}
		if is_multiplayer(cx.gs) {
			let battle_manager = &cx.gs.scenario.battle_manager;
			let (ax, ay, dx, dy) = (
				battle_manager.attacker_x,
				battle_manager.attacker_y,
				battle_manager.defender_x,
				battle_manager.defender_y,
			);
			let a = att(cx.gs);
			Unit::draw_slide(cx, a, ax, ay, 1, 1);
			if let Some(d) = cx.gs.scenario.battle_manager.defender {
				Unit::draw_slide(cx, d, dx, dy, 1, 1);
			}
		}
	}

	// A network game's battle of a player's own units, or of a unit that
	// may not attack this one, is not fought here.
	if is_multiplayer(cx.gs)
		&& let Some(d) = cx.gs.scenario.battle_manager.defender
	{
		let a = att(cx.gs);
		let own = cx.gs.units[a].owner == cx.gs.units[d].owner;
		if own
			|| (cx.gs.units[a].attack_target_holder != cx.gs.units[d].owner
				&& !has(cx.gs, d, UnitPrototype::HIDDEN_NATIONALITY)
				&& !has(cx.gs, a, UnitPrototype::HIDDEN_NATIONALITY))
		{
			let owner = cx.gs.units[a].owner;
			let id = player(cx.gs, owner as u32).id as u32;
			if cx.gs.game.human_players & 1 << (id & 31) == 0
				&& owner == cx.gs.units[def(cx.gs)].owner
				&& is_multiplayer_host(cx.gs)
			{
				cx.ui.send_move_unit(cx.gs, cx.es, a, direction);
			}
			Unit::set_network_ready(cx.gs, a, true);
			return false;
		}
	}
	if cx.gs.scenario.battle_manager.defender.is_none() {
		return true;
	}

	let a = att(cx.gs);
	cx.gs.units[a].status |= ATTACKED;
	if is_multiplayer(cx.gs) {
		let (a_id, d_id) = (cx.gs.units[att(cx.gs)].id, cx.gs.units[def(cx.gs)].id);
		Civ3Peer::clean_unit_for_animation_queue(cx.gs, a_id);
		Civ3Peer::clean_unit_for_animation_queue(cx.gs, d_id);
	}
	// Air superiority persists after combat. The original leaves the next
	// animation unset in that case (0x004a6f28, 0x004a706c), so use idle.
	let mut kind = IDLE;
	let d = def(cx.gs);
	if cx.gs.units[d].orders == FORTIFIED {
		kind = FORTIFY;
	} else if cx.gs.units[d].orders != AIR_SUPERIORITY {
		Unit::set_orders(cx, d, Unit::NO_ORDERS);
	}

	// The defensive bombard, before the battle that begin set up.
	let bombarder = BattleManager::best_defensive_shot_artillery(cx.gs, att(cx.gs), def(cx.gs));
	if let Some(bombarder) = bombarder
		&& began
		&& cx.gs.units[att(cx.gs)].battle.awaiting_defensive_bombard == 0
	{
		if is_multiplayer(cx.gs) {
			let (b_id, a_id) = (cx.gs.units[bombarder].id, cx.gs.units[att(cx.gs)].id);
			cx.ui.send_bombard_defend(cx.gs, cx.es, b_id, a_id);
		} else {
			if shows(cx.gs) {
				let d = def(cx.gs);
				cx.gs.units[d].animating_action = 0;
				cx.gs.units[bombarder].animating_action = 1;
				collect_units(cx);
				if sees_battle(cx) {
					let defence_direction = cx.gs.scenario.battle_manager.defence_direction;
					Unit::draw_artillery_attack(cx, bombarder, defence_direction);
				} else {
					civ3_core::timer::sleep(NO_ANIMATION);
				}
				cx.gs.units[bombarder].animating_action = 0;
				let d = def(cx.gs);
				cx.gs.units[d].animating_action = 1;
				collect_units(cx);
			}
			BattleManager::defensive_artillery_attack(cx.gs, bombarder, att(cx.gs));
		}
	}
	if is_multiplayer(cx.gs) && cx.gs.units[att(cx.gs)].battle.awaiting_defensive_bombard != 0 {
		return false;
	}

	if shows(cx.gs) {
		if !is_multiplayer(cx.gs) {
			let (x, y) = (
				cx.gs.scenario.battle_manager.defender_x,
				cx.gs.scenario.battle_manager.defender_y,
			);
			cx.ui.show_tile(cx.gs, cx.es, x, y);
		}
		cx.ui.set_animating(true);
		let a = att(cx.gs);
		if has(cx.gs, a, UnitPrototype::ARMY) {
			cx.gs.units[a].animation.status.required_direction =
				cx.gs.scenario.battle_manager.attack_direction;
		}
		let d = def(cx.gs);
		if has(cx.gs, d, UnitPrototype::ARMY) {
			cx.gs.units[d].animation.status.required_direction =
				cx.gs.scenario.battle_manager.defence_direction;
		}
		if sees_battle(cx) {
			set_kind(cx.gs, att(cx.gs), ATTACK);
			set_kind(cx.gs, def(cx.gs), ATTACK);
		}
	}

	let attacker_hit_points = clamp_int(hit_points_left(cx.gs, att(cx.gs)), 0, MOST_HIT_POINTS);
	let defender_hit_points = clamp_int(hit_points_left(cx.gs, def(cx.gs)), 0, MOST_HIT_POINTS);
	// The units of the armies (or the units themselves) that fight the round.
	let mut fighting: Option<UnitRef> = None;
	let mut defending: Option<UnitRef> = None;
	// Whether the attack's animation has started, which only decides the
	// animator's round pauses. The original tests it before it first sets
	// it, so its first value is the compiler's: the build keeps it in the
	// slot of its copy of began, which holds began then. It starts as began.
	let mut started = began;
	// Whether the attacker's collateral damage is done.
	let mut collateral = false;
	let mut done = false;
	let mut odds = -1;
	loop {
		if is_multiplayer(cx.gs) {
			// A network game fights one round a call.
			done = true;
			let (a, d) = (att(cx.gs), def(cx.gs));
			set_opponent(cx.gs, a, Some(d));
			set_opponent(cx.gs, d, Some(a));
			Unit::set_network_ready(cx.gs, a, false);
			Unit::set_network_ready(cx.gs, d, false);
		}
		let mut changed = false;
		let next_fighting = fighter_of(cx.gs, att(cx.gs), attacker_hit_points, true);
		let next_defending = fighter_of(cx.gs, def(cx.gs), defender_hit_points, false);
		if Some(next_defending) != defending {
			if shows(cx.gs) {
				if let Some(f) = fighting
					&& sees(cx, Some(f), defending)
				{
					set_kind(cx.gs, f, IDLE);
				}
				let army = Unit::containing_army(cx.gs, next_defending);
				match defending {
					None => set_top_defender(cx.gs, army, next_defending),
					Some(was) => {
						if is_multiplayer(cx.gs) {
							set_top_defender(cx.gs, army, next_defending);
						}
						cx.gs.units[was].animation.status.required_direction =
							cx.gs.scenario.battle_manager.attack_direction;
						if !is_multiplayer(cx.gs) {
							wait(cx, DEFENDER_CHANGED);
						}
						if !is_multiplayer(cx.gs) {
							set_top_defender(cx.gs, army, next_defending);
						}
					}
				}
			}
			defending = Some(next_defending);
			changed = true;
		}
		if Some(next_fighting) != fighting || changed {
			if Some(next_fighting) != fighting {
				if shows(cx.gs) {
					if let Some(d) = defending
						&& sees(cx, fighting, defending)
						&& !is_multiplayer(cx.gs)
					{
						set_kind(cx.gs, d, IDLE);
					}
					let army = Unit::containing_army(cx.gs, next_fighting);
					match fighting {
						None => set_top_defender(cx.gs, army, next_fighting),
						Some(was) => {
							if is_multiplayer(cx.gs) {
								set_top_defender(cx.gs, army, next_fighting);
							}
							BattleManager::withdraw_attacker(cx, was);
							if !is_multiplayer(cx.gs) {
								wait(cx, ATTACKER_CHANGED);
							}
							if !is_multiplayer(cx.gs) {
								set_top_defender(cx.gs, army, next_fighting);
							}
						}
					}
				}
				fighting = Some(next_fighting);
			}
			let (Some(f), Some(d)) = (fighting, defending) else {
				unreachable!("both fighters are chosen in the first round");
			};
			if shows(cx.gs) && began {
				BattleManager::prepare_engagement(cx, f, d);
				started = true;
			}
			odds = BattleManager::defender_ratio(cx.gs, f, d, false, false);
		}
		let (Some(fighting_now), Some(defending_now)) = (fighting, defending) else {
			unreachable!("both fighters are chosen in the first round");
		};
		if shows(cx.gs) && !sees_battle(cx) && !is_multiplayer(cx.gs) {
			civ3_core::timer::sleep(NO_ANIMATION);
			cx.ui.run_animations(cx.gs, cx.es);
		}

		if draw(cx.gs, 0x400) >= odds {
			// The attacker wins the round.
			if shows(cx.gs) && sees_battle(cx) && started {
				if !is_multiplayer(cx.gs) {
					wait(cx, ROUND_PAUSE);
				}
				started = false;
			}
			let d = def(cx.gs);
			let damage = cx.gs.units[d].damage + 1;
			cx.gs.units[d].damage = if damage < 0 { 0 } else { damage };
			if !collateral {
				let a = att(cx.gs);
				let prototype = scenario::unit_type(cx.gs, cx.gs.units[a].r#type);
				if prototype.bombard_strength > 0
					&& prototype.actions[1] & UnitPrototype::COLLATERAL_DAMAGE_ACTION != 0
				{
					let mut at_city = Unit::attack_strength(cx.gs, a) <= 0;
					if !at_city {
						let map = &cx.gs.scenario.map;
						let (x, y) = (
							cx.gs.scenario.battle_manager.defender_x,
							cx.gs.scenario.battle_manager.defender_y,
						);
						at_city = x >= 0
							&& x < map.width
							&& y >= 0
							&& y < map.height
							&& city_at(cx.gs, x, y).is_some();
					}
					if at_city {
						collateral = BattleManager::collateral_damage(cx, a, def(cx.gs));
					}
				}
			}
			if hit_points_left(cx.gs, def(cx.gs)) <= 0 {
				// The defender dies.
				if is_multiplayer(cx.gs) {
					let (a, d) = (att(cx.gs), def(cx.gs));
					tell_end(cx, a, d);
					set_kind(cx.gs, att(cx.gs), IDLE);
					set_kind(cx.gs, def(cx.gs), IDLE);
					if has(cx.gs, att(cx.gs), UnitPrototype::ARMY) {
						set_kind(cx.gs, fighting_now, IDLE);
					}
					let (a, d) = (att(cx.gs), def(cx.gs));
					forget(cx.gs, a, d);
				}
				decided = true;
				if shows(cx.gs) && sees_battle(cx) {
					set_kind(cx.gs, att(cx.gs), IDLE);
					if has(cx.gs, att(cx.gs), UnitPrototype::ARMY) {
						set_kind(cx.gs, fighting_now, IDLE);
					}
					set_kind(cx.gs, def(cx.gs), IDLE);
					die(cx, defending_now, -1);
					if has(cx.gs, def(cx.gs), UnitPrototype::ARMY) {
						let (d, owner) = (def(cx.gs), cx.gs.units[att(cx.gs)].owner);
						die(cx, d, owner);
					}
				}
				Unit::score_kill(cx, fighting_now, defending_now, true);
				let (d, killer) = (def(cx.gs), cx.gs.units[att(cx.gs)].owner);
				if is_multiplayer(cx.gs) {
					let id = cx.gs.units[d].id;
					cx.ui.send_kill_unit(cx.gs, cx.es, id, killer, 0, 0, 0, 0);
				} else {
					Unit::kill(cx, d, killer, false, false, false, false, false, false);
				}
				if shows(cx.gs) || is_multiplayer(cx.gs) {
					animate_end_if_more(cx, fighting_now);
				}
				won = true;
				done = true;
			} else if cx.gs.scenario.battle_manager.defender_may_retreat != 0
				&& cx.gs.units[def(cx.gs)].owner != 0
				&& hit_points_left(cx.gs, def(cx.gs)) == 1
				&& hit_points_left(cx.gs, att(cx.gs)) > 1
			{
				// The defender, at its last hit point, may retreat, by the
				// experience of both.
				let chance = retreat_bonus(cx.gs, def(cx.gs));
				let limit = (retreat_bonus(cx.gs, att(cx.gs)) + 50) as u32;
				if draw(cx.gs, limit) < chance {
					decided = true;
					let attack_direction = cx.gs.scenario.battle_manager.attack_direction;
					if Unit::retreat(cx, def(cx.gs), attack_direction) {
						if shows(cx.gs) {
							if sees_battle(cx) {
								set_kind(cx.gs, att(cx.gs), IDLE);
								if has(cx.gs, att(cx.gs), UnitPrototype::ARMY) {
									set_kind(cx.gs, fighting_now, IDLE);
								}
							}
							cx.ui.run_animations(cx.gs, cx.es);
							cx.ui.run_animations(cx.gs, cx.es);
							animate_end_if_more(cx, fighting_now);
						}
						if is_multiplayer(cx.gs) {
							set_kind(cx.gs, att(cx.gs), IDLE);
							set_kind(cx.gs, def(cx.gs), IDLE);
							if has(cx.gs, att(cx.gs), UnitPrototype::ARMY) {
								set_kind(cx.gs, fighting_now, IDLE);
							}
							let (a, d) = (att(cx.gs), def(cx.gs));
							forget(cx.gs, a, d);
						}
						let (owner, other) =
							(cx.gs.units[att(cx.gs)].owner, cx.gs.units[def(cx.gs)].owner);
						Leader::count_aggression(cx.gs, owner, other, 1);
						won = true;
						done = true;
					}
				}
			}
		} else {
			// The defender wins the round.
			if shows(cx.gs) && sees_battle(cx) && !started {
				if !is_multiplayer(cx.gs) {
					wait(cx, ROUND_PAUSE);
				}
				started = true;
			}
			let a = att(cx.gs);
			let damage = cx.gs.units[a].damage + 1;
			cx.gs.units[a].damage = if damage < 0 { 0 } else { damage };
			if hit_points_left(cx.gs, att(cx.gs)) <= 0 {
				// The attacker dies.
				if is_multiplayer(cx.gs) {
					let (a, d) = (att(cx.gs), def(cx.gs));
					tell_end(cx, d, a);
					let (a, d) = (att(cx.gs), def(cx.gs));
					forget(cx.gs, a, d);
					set_kind(cx.gs, att(cx.gs), IDLE);
					set_kind(cx.gs, def(cx.gs), IDLE);
					if has(cx.gs, def(cx.gs), UnitPrototype::ARMY) {
						set_kind(cx.gs, defending_now, IDLE);
					}
				}
				decided = true;
				if shows(cx.gs) && sees_battle(cx) {
					set_kind(cx.gs, att(cx.gs), IDLE);
					set_kind(cx.gs, def(cx.gs), IDLE);
					if has(cx.gs, def(cx.gs), UnitPrototype::ARMY) {
						set_kind(cx.gs, defending_now, IDLE);
					}
					if is_multiplayer(cx.gs) {
						let d = def(cx.gs);
						if cx.gs.units[d].orders == FORTIFIED
							&& cx.gs.units[d].animation.holds_art != 0
						{
							cx.gs.units[d].animation.status.required_direction = FORTIFIED_FACING;
							set_kind(cx.gs, d, FORTIFY);
						}
					}
					die(cx, fighting_now, -1);
					if has(cx.gs, att(cx.gs), UnitPrototype::ARMY) {
						let (a, owner) = (att(cx.gs), cx.gs.units[def(cx.gs)].owner);
						die(cx, a, owner);
					}
				}
				Unit::score_kill(cx, defending_now, fighting_now, false);
				let (a, killer) = (att(cx.gs), cx.gs.units[def(cx.gs)].owner);
				if is_multiplayer(cx.gs) {
					let id = cx.gs.units[a].id;
					cx.ui.send_kill_unit(cx.gs, cx.es, id, killer, 0, 0, 0, 0);
				} else {
					Unit::kill(cx, a, killer, false, false, false, false, false, false);
				}
				if shows(cx.gs) && !is_multiplayer(cx.gs) && sees_battle(cx) {
					return_to(cx.gs, kind, defending_now);
				}
				won = false;
				done = true;
			} else if cx.gs.scenario.battle_manager.attacker_may_retreat != 0
				&& cx.gs.units[att(cx.gs)].owner != 0
				&& hit_points_left(cx.gs, att(cx.gs)) == 1
				&& hit_points_left(cx.gs, def(cx.gs)) > 1
			{
				// The attacker, at its last hit point, may break off the
				// battle, by the experience of both.
				let chance = retreat_bonus(cx.gs, att(cx.gs));
				let limit = (retreat_bonus(cx.gs, def(cx.gs)) + 50) as u32;
				if draw(cx.gs, limit) < chance {
					decided = true;
					if shows(cx.gs) || is_multiplayer(cx.gs) {
						if sees_battle(cx) && !is_multiplayer(cx.gs) {
							set_kind(cx.gs, att(cx.gs), IDLE);
							return_to(cx.gs, kind, defending_now);
						}
						BattleManager::withdraw_attacker(cx, fighting_now);
					}
					let (owner, other) =
						(cx.gs.units[def(cx.gs)].owner, cx.gs.units[att(cx.gs)].owner);
					Leader::count_aggression(cx.gs, owner, other, 1);
					if is_multiplayer(cx.gs) {
						set_kind(cx.gs, att(cx.gs), IDLE);
						set_kind(cx.gs, def(cx.gs), IDLE);
						if has(cx.gs, def(cx.gs), UnitPrototype::ARMY) {
							set_kind(cx.gs, defending_now, IDLE);
						}
						let (a, d) = (att(cx.gs), def(cx.gs));
						forget(cx.gs, a, d);
					}
					won = false;
					done = true;
				}
			}
		}
		if shows(cx.gs) && sees_battle(cx) {
			if !is_multiplayer(cx.gs) {
				wait(cx, ROUND_PAUSE);
			}
			started = !started;
		}
		if done {
			break;
		}
	}

	if shows(cx.gs) {
		cx.ui.end_shown_battle();
		let (a, d) = (att(cx.gs), def(cx.gs));
		cx.gs.units[a].animating_action = 0;
		cx.gs.units[d].animating_action = 0;
		cx.ui.set_animating(false);
	}
	if !is_multiplayer(cx.gs) || decided {
		let battle_manager = &mut cx.gs.scenario.battle_manager;
		battle_manager.attacker = None;
		battle_manager.defender = None;
		battle_manager.attack_direction = -1;
		battle_manager.defence_direction = -1;
		battle_manager.attacker_may_retreat = 0;
		battle_manager.defender_may_retreat = 0;
		battle_manager.attacker_advanced = 0;
		battle_manager.play_animations = 0;
		battle_manager.defender_y = -1;
		battle_manager.defender_x = -1;
		battle_manager.attacker_y = -1;
		battle_manager.attacker_x = -1;
	}
	won
}

/// The defender back to the animation it returns to after the battle, and
/// its army's defending unit, facing as a fortified unit does for the
/// fortification.
fn return_to(gs: &mut GameState, kind: i32, defending: UnitRef) {
	let d = def(gs);
	if kind == FORTIFY {
		gs.units[d].animation.status.required_direction = FORTIFIED_FACING;
	}
	set_kind(gs, d, kind);
	if has(gs, d, UnitPrototype::ARMY) {
		if kind == FORTIFY {
			gs.units[defending].animation.status.required_direction = FORTIFIED_FACING;
		}
		set_kind(gs, defending, kind);
	}
}
