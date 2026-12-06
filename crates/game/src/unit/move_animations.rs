//! The animations of a unit's move to the next tile: a step that the
//! animator plays, and a battle's slide, timed against the clock.

use civ3_base::x86::alldiv;
use civ3_engine::animation::{Animation, AnimationSummary};
use civ3_window::input::key;

use crate::biq::unit_type::UnitType;
use crate::map::map::{neighbor_direction, neighbor_offset};
use crate::map::map_queries::direction;
use crate::net::multiplayer::is_multiplayer;
use crate::state::{Cx, GameState, find_unit, scenario};
use crate::unit::{Unit, UnitRef};

/// The map's pixels of a tile's x and y, before the animation's setters
/// add half a tile: the original's signed division of the shifted value.
fn pixel_x(x: i32) -> i32 {
	((x as u32) << 7) as i32 / 2
}
fn pixel_y(y: i32) -> i32 {
	((y as u32) << 6) as i32 / 2
}

fn position(a: &mut Animation, x: i32, y: i32) {
	a.set_position(x, y);
}

fn facing(gs: &GameState, dx: i32, dy: i32) -> i32 {
	direction(gs, dx, dy)
}

fn is_army(gs: &GameState, u: UnitRef) -> bool {
	let r#type = gs.units[u].r#type;
	scenario::unit_type(gs, r#type).has_ability(UnitType::army as i32)
}

/// Its animator's list of the units whose moves it animates: in it, the
/// unit's `moving` set.
fn start_moving(cx: &mut Cx<'_>, u: UnitRef) {
	if cx.gs.units[u].moving == 0 {
		cx.ui.add_moving(u);
	}
	cx.gs.units[u].moving = 1;
}
fn stop_moving(cx: &mut Cx<'_>, u: UnitRef) {
	if cx.gs.units[u].moving != 0 {
		cx.ui.drop_moving(u);
	}
	cx.gs.units[u].moving = 0;
}

/// The unit that holds a unit's animation: the unit itself, which its
/// spawn and a load's placement set.
fn holder_of(gs: &GameState, u: UnitRef) -> UnitRef {
	gs.units[u]
		.animation
		.object
		.and_then(|o| o.handle::<Unit>())
		.expect("a unit's animation is held by its unit")
}

// The kind an animation queues: animation 4's folded setter of its dword at
// 8 (method_set_dword_at_8, 0x00403cc0), on its summary.
const walk: i32 = 1;
const army_walk: i32 = 2;

impl Unit {
	/// A battle's slide (0x005babb0) to the tile (x, y) in `steps` steps of the
	/// map's pixels over `ms` milliseconds (a tenth of that where Shift is held
	/// against Caps Lock): the unit among the animator's moving units, facing
	/// (x, y), put at each step but the last (an army's top defender with it),
	/// which the animator shows only while the clock is before the step's time,
	/// its share of `ms`; so the slide never waits, and lasts as long as its
	/// shown steps take to present. Then the unit is put at (x, y) and the
	/// animator run once.
	pub fn animate_battle_move(
		cx: &mut Cx<'_>,
		unit: UnitRef,
		x: i32,
		y: i32,
		steps: i32,
		ms: i32,
	) {
		let mut ms = ms;
		let u = unit;
		let (ux, uy) = (cx.gs.units[u].x, cx.gs.units[u].y);
		let (from_x, from_y) = (pixel_x(ux), pixel_y(uy));
		let (to_x, to_y) = (pixel_x(x), pixel_y(y));
		let (dx, dy) = (to_x - from_x, to_y - from_y);
		let caps = civ3_window::input::is_key_toggled(key::CAPITAL);
		let shift = cx.ui.is_key_down(cx.gs, cx.es, key::SHIFT);
		if shift != caps {
			ms /= 10;
		}
		let frequency = civ3_core::timer::frequency();
		start_moving(cx, u);
		let direction = facing(cx.gs, x - ux, y - uy);
		let a = &mut cx.gs.units[u].animation;
		a.queued_kind = walk;
		a.direction = direction;
		let start = civ3_core::timer::counter();
		if steps > 1 {
			let (step_x, step_y) = (dx / steps, dy / steps);
			let (mut px, mut py, mut due) = (step_x + from_x, step_y + from_y, ms);
			let mut left = steps - 1;
			while left != 0 {
				let now = civ3_core::timer::counter();
				let a = &mut cx.gs.units[u].animation;
				position(a, px, py);
				a.set_target(px, py);
				let top = cx.gs.units[u].army_top_defender;
				if is_army(cx.gs, u) && top != -1 {
					// The original takes the defender's animation at 0x27c
					// of whatever the list gives; with none it writes near
					// null. A defender no longer in the list is left where
					// it is.
					if let Some(defender) = find_unit(cx.gs, top) {
						let d = &mut cx.gs.units[defender].animation;
						position(d, px, py);
						d.set_target(px, py);
					}
				}
				let ticks = (now as u64).wrapping_sub(start as u64);
				let elapsed = alldiv(ticks.wrapping_mul(1000) as i64, frequency);
				if elapsed < i64::from(due / steps) {
					cx.ui.update_animations(cx.gs, cx.es);
				}
				px += step_x;
				py += step_y;
				due += ms;
				left -= 1;
			}
		}
		stop_moving(cx, u);
		let a = &mut cx.gs.units[u].animation;
		position(a, to_x, to_y);
		a.set_target(to_x, to_y);
		cx.ui.set_animating(true);
		cx.ui.run_animations(cx.gs, cx.es);
		cx.ui.set_animating(false);
	}

	/// A step's animation (0x005bae60) from (x, y) toward the tile in
	/// `direction` (one of 9 and up taken as neighbor_direction's), nothing for
	/// a unit that moves with escorters that has some: the battle's slide in 9
	/// steps over 100 or (fast) 50 milliseconds, or with `follow` the animator
	/// played until no unit moves (at most 200 times in a network game, where
	/// each turn of it also pumps the input and polls the network), facing the
	/// tile, an army's top defender with it. Across the map's seam, where the
	/// step is more than two tiles the other way, the unit goes to the tile
	/// beyond the edge and is put at the real one after.
	pub fn animate_move(
		cx: &mut Cx<'_>,
		unit: UnitRef,
		x: i32,
		y: i32,
		direction: i32,
		follow: u8,
		fast: u8,
	) {
		let u = unit;
		let mut direction = direction;
		let mut offset_x = 0;
		let mut offset_y = 0;
		if cx.gs.units[u].group_move != 0 && cx.gs.units[u].escorters.any() {
			return;
		}
		if direction >= 9 {
			direction = neighbor_direction(direction);
		}
		neighbor_offset(direction, &mut offset_x, &mut offset_y);
		let map = &cx.gs.scenario.map;
		let mut to_x = map.wrap_x(offset_x + x);
		let mut to_y = map.wrap_y(offset_y + y);
		// Where it would land across the seam, and that it would.
		let (mut real_x, mut real_y) = (0, 0);
		let (mut x_wrap, mut y_wrap) = (false, false);
		let width = map.width;
		let half_width = width / 2;
		if if to_x >= half_width {
			x < half_width && to_x - x > 2
		} else {
			x >= half_width && x - to_x > 2
		} {
			real_x = to_x;
			to_x = if to_x >= half_width {
				to_x - width
			} else {
				to_x + width
			};
			x_wrap = true;
		}
		let height = map.height;
		let half_height = height / 2;
		if if to_y >= half_height {
			y < half_height && to_y - y > 2
		} else {
			y >= half_height && y - to_y > 2
		} {
			real_y = to_y;
			to_y = if to_y >= half_height {
				to_y - height
			} else {
				to_y + height
			};
			y_wrap = true;
		}
		if follow == 0 {
			Unit::animate_battle_move(cx, u, to_x, to_y, 9, if fast != 0 { 50 } else { 100 });
		} else {
			start_moving(cx, u);
			let (px, py) = (pixel_x(to_x), pixel_y(to_y));
			cx.gs.units[u].animation.set_target(px, py);
			let (dx, dy) = (to_x - x, to_y - y);
			let facing_now = facing(cx.gs, dx, dy);
			cx.gs.units[u].animation.direction = facing_now;
			if is_army(cx.gs, u) {
				let top = cx.gs.units[u].army_top_defender;
				if let Some(top) = find_unit(cx.gs, top) {
					let facing_top = facing(cx.gs, dx, dy);
					let t = &mut cx.gs.units[top].animation;
					t.set_target(px, py);
					t.direction = facing_top;
					t.queued_kind = army_walk;
				}
			}
			let mut turns = 0;
			while cx.ui.moving_count() > 0 {
				if is_multiplayer(cx.gs) && turns >= 200 {
					break;
				}
				turns += 1;
				cx.ui.collect_units(cx.gs, cx.es);
				let holder = holder_of(cx.gs, u);
				if cx.gs.units[holder].unknown_24d == 0 && is_multiplayer(cx.gs) {
					stop_moving(cx, holder);
					AnimationSummary::arrive(&mut cx.gs.units[u].animation);
				}
				cx.ui.end_moves(cx.gs, cx.es);
				if !AnimationSummary::complete(&cx.gs.units[u].animation) {
					cx.ui.update_animations(cx.gs, cx.es);
					if is_multiplayer(cx.gs) {
						cx.ui.pump_mouse_step(cx.gs, cx.es);
						cx.ui.pump_keyboard(cx.gs, cx.es);
						cx.ui.poll(cx.gs, cx.es);
					}
				}
			}
		}
		if !x_wrap && !y_wrap {
			return;
		}
		let px = pixel_x(if x_wrap { real_x } else { to_x });
		let py = pixel_y(if y_wrap { real_y } else { to_y });
		let a = &mut cx.gs.units[u].animation;
		a.set_target(px, py);
		position(a, px, py);
		if is_army(cx.gs, u) {
			let top = cx.gs.units[u].army_top_defender;
			if let Some(top) = find_unit(cx.gs, top) {
				let t = &mut cx.gs.units[top].animation;
				position(t, px, py);
				t.set_target(px, py);
			}
		}
	}

	/// Two units' steps together (0x005bb210), the air combat's: each with
	/// its follow from its (x, y) toward its direction, as a step's animation
	/// does it (animate_move, across the map's seam too), then the animator
	/// run until no unit moves (at most 500 times in a network game, where
	/// each turn also pumps the input and ends the move of the unit's
	/// animation's holder unless it is in a battle of its own still alive);
	/// nothing for a unit that moves with escorters that has some. Its one
	/// caller always gives the other unit.
	pub fn animate_moves_together(
		cx: &mut Cx<'_>,
		unit: UnitRef,
		other: Option<UnitRef>,
		x: i32,
		y: i32,
		other_x: i32,
		other_y: i32,
		direction: i32,
		other_direction: i32,
		follow: bool,
		other_follow: bool,
	) {
		let u = unit;
		// The neighbour's offsets, where the original has them, as their
		// addresses are passed on: x in the slot of the unit's direction.
		let mut offset_x = direction;
		let mut offset_y = 0;
		if cx.gs.units[u].group_move != 0 && cx.gs.units[u].escorters.any() {
			return;
		}
		let map = &cx.gs.scenario.map;
		neighbor_offset(direction, &mut offset_x, &mut offset_y);
		let mut to_x = map.wrap_x(x + offset_x);
		let mut to_y = map.wrap_y(offset_y + y);
		neighbor_offset(other_direction, &mut offset_x, &mut offset_y);
		let mut other_to_x = map.wrap_x(offset_x + other_x);
		let mut other_to_y = map.wrap_y(other_y + offset_y);
		let (width, height) = (map.width, map.height);
		let mut wrap_x = Wrap::default();
		let mut wrap_y = Wrap::default();
		let mut other_wrap_x = Wrap::default();
		let mut other_wrap_y = Wrap::default();
		if follow {
			start_moving(cx, u);
			across(&mut to_x, x, width, &mut wrap_x);
			across(&mut to_y, y, height, &mut wrap_y);
			let a = &mut cx.gs.units[u].animation;
			a.set_target(pixel_x(to_x), pixel_y(to_y));
			a.direction = direction;
		}
		if other_follow && let Some(other) = other {
			start_moving(cx, other);
			across(&mut other_to_x, other_x, width, &mut other_wrap_x);
			across(&mut other_to_y, other_y, height, &mut other_wrap_y);
			let a = &mut cx.gs.units[other].animation;
			a.set_target(pixel_x(other_to_x), pixel_y(other_to_y));
			a.direction = other_direction;
		}
		let mut turns = 0;
		while cx.ui.moving_count() > 0 {
			if is_multiplayer(cx.gs) && turns >= 500 {
				break;
			}
			cx.ui.run_animations(cx.gs, cx.es);
			if is_multiplayer(cx.gs) {
				cx.ui.pump_keyboard(cx.gs, cx.es);
				cx.ui.pump_mouse(cx.gs, cx.es);
				let holder = holder_of(cx.gs, u);
				let dead = |gs: &GameState| {
					(Unit::max_hit_points(gs, holder) as u32)
						.wrapping_sub(gs.units[holder].damage as u32) as i32
						<= 0
				};
				let h = &cx.gs.units[holder];
				if h.unknown_24d == 0 || (h.unknown_24e != 0 && dead(cx.gs)) {
					stop_moving(cx, holder);
					AnimationSummary::arrive(&mut cx.gs.units[u].animation);
				}
			}
			turns += 1;
		}
		// Each one put at the real tile after a step across the seam.
		settle(cx.gs, u, &wrap_x, &wrap_y, to_x, to_y);
		if let Some(other) = other {
			settle(
				cx.gs,
				other,
				&other_wrap_x,
				&other_wrap_y,
				other_to_x,
				other_to_y,
			);
		}
	}
}

/// A step across the seam: where it lands beyond the edge, and that it does.
#[derive(Default)]
struct Wrap {
	real: i32,
	wrapped: bool,
}

fn across(to: &mut i32, from: i32, size: i32, w: &mut Wrap) {
	let half = size / 2;
	if if *to >= half {
		from < half && *to - from > 2
	} else {
		from >= half && from - *to > 2
	} {
		w.real = *to;
		*to = if *to >= half { *to - size } else { *to + size };
		w.wrapped = true;
	}
}

fn settle(gs: &mut GameState, w: UnitRef, wx: &Wrap, wy: &Wrap, tx: i32, ty: i32) {
	if !wx.wrapped && !wy.wrapped {
		return;
	}
	let px = pixel_x(if wx.wrapped { wx.real } else { tx });
	let py = pixel_y(if wy.wrapped { wy.real } else { ty });
	let a = &mut gs.units[w].animation;
	a.set_target(px, py);
	position(a, px, py);
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn pixels_and_seams() {
		assert_eq!((pixel_x(3), pixel_y(3)), (192, 96));
		// The shifted value's sign, as the original's signed division takes
		// it: x 2^24 shifts into the sign bit.
		assert_eq!(pixel_x(0x0100_0000), -0x4000_0000);
		let mut w = Wrap::default();
		let mut to = 99;
		across(&mut to, 0, 100, &mut w);
		assert_eq!((to, w.real, w.wrapped), (-1, 99, true));
		let mut w = Wrap::default();
		let mut to = 0;
		across(&mut to, 99, 100, &mut w);
		assert_eq!((to, w.real, w.wrapped), (100, 0, true));
		let mut w = Wrap::default();
		let mut to = 51;
		across(&mut to, 50, 100, &mut w);
		assert!(!w.wrapped);
	}
}
