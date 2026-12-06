//! Air interception combat and the AI's estimate of a tile's
//! vulnerability.

use crate::fighter::Fighter;
use crate::net::multiplayer::{is_multiplayer, is_multiplayer_host};
use crate::state::{Cx, GameState, player};
use crate::unit::{Unit, UnitRef};

mod source_literals {
	civ3_base::string!(pub str_air_intercept_failure = b"AIRINTERCEPTFAILURE");
	civ3_base::string!(pub str_air_intercept_success = b"AIRINTERCEPTSUCCESS");
	civ3_base::string!(pub str_air_intercepted = b"AIRINTERCEPTED");
	civ3_base::string!(pub str_air_interceptor_destroyed = b"AIRINTERCEPTORDESTROYED");
}

use source_literals::*;

/// A hit point lost; whether it was the unit's last.
fn hit(gs: &mut GameState, u: UnitRef) -> bool {
	let damage = (gs.units[u].damage as u32).wrapping_add(1) as i32;
	gs.units[u].damage = if damage < 0 { 0 } else { damage };
	let maximum = Unit::max_hit_points(gs, u);
	((maximum as u32).wrapping_sub(gs.units[u].damage as u32) as i32) <= 0
}

fn hit_points(gs: &GameState, u: UnitRef) -> i32 {
	let maximum = Unit::max_hit_points(gs, u);
	let left = (maximum as u32).wrapping_sub(gs.units[u].damage as u32) as i32;
	left.clamp(0, 9999)
}

/// The chance of `hits` successes before `losses` failures (both up to
/// 16), each term truncated as the AI's choice of attacks has it.
fn series(hits: i32, losses: i32, chance: i32) -> i32 {
	let mut probability: i64 = 1024;
	let mut combinations: i64 = 1;
	let mut total: u32 = 0;
	for lost in 0..losses {
		if lost == 0 {
			for _ in 0..hits {
				probability = probability * i64::from(chance) / 1024;
			}
		} else {
			combinations = combinations * i64::from(hits - 1 + lost) / i64::from(lost);
			probability = probability * i64::from(1024 - chance) / 1024;
		}
		total = total.wrapping_add((probability * combinations) as u32);
	}
	total as i32
}

impl Fighter {
	/// Attacker's win probability against (x, y)'s defender out of 1024.
	pub fn eval_tile_vulnerability(cx: &mut Cx<'_>, attacker: UnitRef, x: i32, y: i32) -> i32 {
		let (ax, ay) = (cx.gs.units[attacker].x, cx.gs.units[attacker].y);
		let f = &mut cx.gs.scenario.fighter;
		f.attack_direction = -1;
		f.attacker_x = ax;
		f.attacker_y = ay;
		f.defender_x = x;
		f.defender_y = y;
		f.attacker = Some(attacker);
		let defender = Fighter::choose_defender(cx, x, y);
		cx.gs.scenario.fighter.defender = defender;
		let Some(defender) = defender else {
			return 1024;
		};

		let gs = &mut *cx.gs;
		let mut defending = hit_points(gs, defender);
		let mut attacking = hit_points(gs, attacker);
		let chance = Fighter::odds(gs, attacker, defender, false, false);
		let bombarder = Fighter::defensive_bombarder(gs, attacker, defender);
		let bombard_damage = match bombarder {
			Some(b) if 1024 - Fighter::odds(gs, b, attacker, true, true) >= 512 => 1,
			_ => 0,
		};
		attacking = (attacking - bombard_damage).max(1);

		if attacking < defending {
			if defending > 16 {
				attacking = attacking * 16 / defending;
				defending = 16;
			}
			return series(defending, attacking, 1024 - chance);
		}
		if attacking > 16 {
			defending = defending * 16 / attacking;
			attacking = 16;
		}
		1024 - series(attacking, defending, chance)
	}

	/// Air interception combat and aftermath.
	pub fn air_combat(cx: &mut Cx<'_>, interceptor: UnitRef, bomber: UnitRef, x: i32, y: i32) {
		if Unit::attack_strength(cx.gs, interceptor) == 0
			&& Unit::defence_strength(cx.gs, bomber) == 0
		{
			return;
		}
		let won;
		loop {
			let chance = Fighter::odds(cx.gs, interceptor, bomber, false, true);
			let roll = cx.gs.game.random.draw(1024);
			if roll < chance {
				if hit(cx.gs, interceptor) {
					won = false;
					break;
				}
			} else if hit(cx.gs, bomber) {
				won = true;
				break;
			}
		}
		if !is_multiplayer(cx.gs) {
			if cx.ui.watches(cx.gs, x, y, bomber) {
				Unit::animate_air_combat(cx, bomber, x, y, interceptor, won);
			}
			Fighter::finish_air_combat(cx, interceptor, bomber, x, y, won);
			return;
		}
		let owner = cx.gs.units[interceptor].owner;
		let screen = cx.ui.screen_player();
		if owner != screen {
			if !is_multiplayer_host(cx.gs) {
				return;
			}
			let id = player(cx.gs, owner as u32).id as u32;
			if cx.gs.game.human_players & 1 << (id & 31) != 0 {
				return;
			}
		}
		let (interceptor_id, bomber_id) = (cx.gs.units[interceptor].id, cx.gs.units[bomber].id);
		cx.ui.send_unit_action(
			cx.gs,
			cx.es,
			interceptor_id,
			0,
			!0,
			u8::from(won),
			6,
			x,
			y,
			0,
			bomber_id,
		);
	}

	pub fn finish_air_combat(
		cx: &mut Cx<'_>,
		interceptor: UnitRef,
		bomber: UnitRef,
		x: i32,
		y: i32,
		interceptor_won: bool,
	) {
		let won = interceptor_won;
		let screen = cx.ui.screen_player();
		let mut message = None;
		let mut shown = interceptor;
		if cx.gs.units[interceptor].owner == screen {
			message = Some(if won {
				str_air_intercept_success.get()
			} else {
				str_air_intercept_failure.get()
			});
		} else if cx.gs.units[bomber].owner == screen {
			shown = bomber;
			message = Some(if won {
				str_air_intercepted.get()
			} else {
				str_air_interceptor_destroyed.get()
			});
		}
		if let Some(message) = message {
			let (sx, sy) = (cx.gs.units[shown].x, cx.gs.units[shown].y);
			cx.ui.map_message(cx.gs, cx.es, sx, sy, message, 0);
		}
		let winner = if won { interceptor } else { bomber };
		let loser = if won { bomber } else { interceptor };
		Unit::score_kill(cx, winner, loser, false);
		let killer = cx.gs.units[winner].owner;
		if is_multiplayer(cx.gs) {
			let id = cx.gs.units[loser].id;
			cx.ui.despawn(cx.gs, cx.es, id, killer, 0, 1, 0, 0);
		} else {
			Unit::despawn(cx, loser, killer, false, true, false, false, false, false);
		}
	}
}

#[cfg(test)]
mod tests {
	use super::series;

	/// Expected `series` results showing how per-term integer truncation drives
	/// long even-odds series to zero.
	#[test]
	fn a_series_truncates_each_term_as_the_original() {
		let cases = [
			(1, 1, 512, 512),
			(3, 2, 700, 635),
			(16, 16, 512, 0),
			(16, 3, 900, 503),
			(5, 16, 100, 0),
			(2, 9, 1023, 1022),
			(10, 10, 1, 0),
			(1, 16, 600, 1018),
			(16, 1, 1, 0),
			(7, 12, 333, 0),
			(12, 7, 666, 17),
			(4, 4, 1000, 1014),
		];
		for (hits, losses, chance, expected) in cases {
			assert_eq!(
				series(hits, losses, chance),
				expected,
				"series({hits}, {losses}, {chance})"
			);
		}
	}
}
