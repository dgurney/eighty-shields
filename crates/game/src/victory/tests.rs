//! The victory's checks on pseudo-random players, which the turn loop's
//! tests run in their sequence of draws (`turn_loop::tests`): the victory
//! points, a conquest, the space race, the wonders, the domination and the
//! score at the turn limit, outside alliances.

use super::{Check, Counts};
use crate::state::Cx;

fn mix(h: u64, v: i32) -> u64 {
	let mut h = h;
	for b in (v as u32).to_le_bytes() {
		h ^= u64::from(b);
		h = h.wrapping_mul(0x0000_0100_0000_01b3);
	}
	h
}

/// The digest of 600 checks, from the generator's `state`, which it leaves
/// where the checks' draws end.
pub(crate) fn digest(cx: &mut Cx<'_>, state: &mut u32) -> u64 {
	let mut next = || {
		*state = state.wrapping_mul(1_103_515_245).wrapping_add(12345);
		*state >> 8
	};
	let mut h = 0xcbf2_9ce4_8422_2325;
	let gs = &mut *cx.gs;
	gs.scenario.resize_buildings(12);
	for b in gs.scenario.buildings.as_mut().unwrap() {
		b.characteristics = next() & 4;
	}
	gs.game.wonders_built = Some(vec![0; 12]);
	gs.scenario.rules.spaceship_part_count = 3;
	gs.scenario.rules.spaceship_parts = Some(vec![0; 3]);
	for p in gs.players.iter_mut() {
		p.spaceship_parts = Some(vec![0; 3]);
	}
	for _ in 0..600 {
		let gs = &mut *cx.gs;
		let g = &mut gs.game;
		g.player_bits = (next() << 8 ^ next()) | 1;
		if next() % 3 == 0 {
			g.player_bits &= 0x0000_0105;
		}
		g.flags = if next() % 2 != 0 { 0x26000 } else { 0 };
		g.victory_point_limit = (next() % 500) as i32;
		g.unknown_340[3] = (next() % 100) as i32;
		g.unknown_340[4] = (next() % 100) as i32;
		g.turn = (next() % 3) as i32;
		g.turn_limit = (next() % 3) as i32;
		g.end_kind = -1;
		g.winner = -1;
		for (p, pl) in gs.players.iter_mut().enumerate() {
			pl.id = p as i32;
			pl.victory_points[0] = (next() % 600) as i32 - 50;
			pl.score.set(((next() % 2000) as i32 - 100) as f32 * 0.25);
			for part in pl.spaceship_parts.as_mut().unwrap() {
				*part = (next() % 4) as i16;
			}
		}
		for part in gs.scenario.rules.spaceship_parts.as_mut().unwrap() {
			*part = (next() % 4) as i32;
		}
		for built in gs.game.wonders_built.as_mut().unwrap() {
			*built = u8::from(next() % 4 != 0);
		}
		let mut counts = Counts {
			counts: [0; 0x40 + 0x100],
		};
		let (mut total_land, mut total_people) = (0, 0);
		for p in 0..32 {
			counts.counts[p] = (next() % 40) as i32;
			counts.counts[0x40 + p] = (next() % 300) as i32;
			total_people += counts.counts[p];
			total_land += counts.counts[0x40 + p];
		}
		total_land += (next() % 500) as i32;
		let k = Check {
			alliances: false,
			counts,
			total_land,
			total_people,
		};
		let kind = next() % 6;
		let mut result = 0;
		match kind {
			0 => k.victory_points(cx),
			1 => k.conquest(cx),
			2 => k.space_race(cx.gs),
			3 => k.wonders(cx),
			4 => k.domination(cx),
			_ => result = i32::from(k.score(cx)),
		}
		h = mix(h, kind as i32);
		h = mix(h, cx.gs.game.end_kind);
		h = mix(h, cx.gs.game.winner);
		h = mix(h, result);
	}
	h
}
