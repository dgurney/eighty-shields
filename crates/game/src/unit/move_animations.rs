//! The animations of a unit's move to the next tile: a step that the
//! animator plays, and a battle's slide, timed against the clock.

use civ3_base::x86::alldiv;
use civ3_engine::animation::{Animation, AnimationObject};
use civ3_window::input::key;

use crate::biq::unit_type::UnitPrototype;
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

fn facing(gs: &GameState, dx: i32, dy: i32) -> i32 {
	direction(gs, dx, dy)
}

fn is_army(gs: &GameState, unit: UnitRef) -> bool {
	let r#type = gs.units[unit].r#type;
	scenario::unit_type(gs, r#type).has_ability(UnitPrototype::ARMY as i32)
}

/// Its animator's list of the units whose moves it animates: in it, the
/// unit's `moving` set.
fn start_moving(cx: &mut Cx<'_>, unit: UnitRef) {
	if cx.gs.units[unit].moving == 0 {
		cx.ui.add_moving(unit);
	}
	cx.gs.units[unit].moving = 1;
}
fn stop_moving(cx: &mut Cx<'_>, unit: UnitRef) {
	if cx.gs.units[unit].moving != 0 {
		cx.ui.drop_moving(unit);
	}
	cx.gs.units[unit].moving = 0;
}

/// The unit that holds a unit's animation: the unit itself, which its
/// spawn and a load's placement set.
fn holder_of(gs: &GameState, unit: UnitRef) -> UnitRef {
	gs.units[unit]
		.animation
		.object
		.and_then(AnimationObject::handle::<Unit>)
		.expect("a unit's animation is held by its unit")
}

impl Unit {
	/// A battle's slide (0x005babb0) to the tile (x, y) in `steps` steps of the
	/// map's pixels over `ms` milliseconds (a tenth of that where Shift is held
	/// against Caps Lock): the unit among the animator's moving units, facing
	/// (x, y), put at each step but the last (an army's top defender with it),
	/// which the animator shows only while the clock is before the step's time,
	/// its share of `ms`; so the slide never waits, and lasts as long as its
	/// shown steps take to present. Then the unit is put at (x, y) and the
	/// animator run once.
	pub fn draw_slide(cx: &mut Cx<'_>, unit: UnitRef, x: i32, y: i32, steps: i32, mut ms: i32) {
		let (ux, uy) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
		let (from_x, from_y) = (pixel_x(ux), pixel_y(uy));
		let (to_x, to_y) = (pixel_x(x), pixel_y(y));
		let (dx, dy) = (to_x - from_x, to_y - from_y);
		let caps = civ3_window::input::is_key_toggled(key::CAPITAL);
		let shift = cx.ui.is_key_down(cx.gs, cx.es, key::SHIFT);
		if shift != caps {
			ms /= 10;
		}
		let frequency = civ3_core::timer::frequency();
		start_moving(cx, unit);
		let direction = facing(cx.gs, x - ux, y - uy);
		let animation = &mut cx.gs.units[unit].animation;
		animation.status.set_required_animation(Animation::IDLE);
		animation.status.required_direction = direction;
		let start = civ3_core::timer::counter();
		if steps > 1 {
			let (step_x, step_y) = (dx / steps, dy / steps);
			let (mut px, mut py, mut due) = (step_x + from_x, step_y + from_y, ms);
			for _ in 1..steps {
				let now = civ3_core::timer::counter();
				let animation = &mut cx.gs.units[unit].animation;
				animation.set_current_xy(px, py);
				animation.set_requested_xy(px, py);
				let top = cx.gs.units[unit].army_top_defender;
				if is_army(cx.gs, unit) && top != -1 {
					// The original takes the defender's animation at 0x27c
					// of whatever the list gives; with none it writes near
					// null. A defender no longer in the list is left where
					// it is.
					if let Some(defender) = find_unit(cx.gs, top) {
						let d = &mut cx.gs.units[defender].animation;
						d.set_current_xy(px, py);
						d.set_requested_xy(px, py);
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
			}
		}
		stop_moving(cx, unit);
		let animation = &mut cx.gs.units[unit].animation;
		animation.set_current_xy(to_x, to_y);
		animation.set_requested_xy(to_x, to_y);
		cx.ui.set_animating(true);
		cx.ui.run_animations(cx.gs, cx.es);
		cx.ui.set_animating(false);
	}

	/// A step's animation (0x005bae60) from (x, y) toward the tile in
	/// `direction` (one of 9 and up taken as neighbor_direction's), nothing for
	/// a unit that moves with protectors that has some: the battle's slide in 9
	/// steps over 100 or (fast) 50 milliseconds, or with `follow` the animator
	/// played until no unit moves (at most 200 times in a network game, where
	/// each turn of it also pumps the input and polls the network), facing the
	/// tile, an army's top defender with it. Across the map's seam, where the
	/// step is more than two tiles the other way, the unit goes to the tile
	/// beyond the edge and is put at the real one after.
	pub fn draw_move(
		cx: &mut Cx<'_>,
		unit: UnitRef,
		x: i32,
		y: i32,
		direction: i32,
		follow: u8,
		fast: u8,
	) {
		let mut direction = direction;
		if cx.gs.units[unit].stack_move != 0 && cx.gs.units[unit].protectors.any_valid() {
			return;
		}
		if direction >= 9 {
			direction = neighbor_direction(direction);
		}
		let (offset_x, offset_y) = neighbor_offset(direction);
		let map = &cx.gs.scenario.map;
		let (to_x, real_x) = across(map.wrap_x(offset_x + x), x, map.width);
		let (to_y, real_y) = across(map.wrap_y(offset_y + y), y, map.height);
		if follow == 0 {
			Unit::draw_slide(cx, unit, to_x, to_y, 9, if fast != 0 { 50 } else { 100 });
		} else {
			start_moving(cx, unit);
			let (px, py) = (pixel_x(to_x), pixel_y(to_y));
			cx.gs.units[unit].animation.set_requested_xy(px, py);
			let (dx, dy) = (to_x - x, to_y - y);
			let facing_now = facing(cx.gs, dx, dy);
			cx.gs.units[unit].animation.status.required_direction = facing_now;
			if is_army(cx.gs, unit) {
				let top = cx.gs.units[unit].army_top_defender;
				if let Some(top) = find_unit(cx.gs, top) {
					let facing_top = facing(cx.gs, dx, dy);
					let animation = &mut cx.gs.units[top].animation;
					animation.set_requested_xy(px, py);
					animation.status.required_direction = facing_top;
					animation.status.set_required_animation(Animation::RUN);
				}
			}
			let mut turns = 0;
			while cx.ui.moving_count() > 0 {
				if is_multiplayer(cx.gs) && turns >= 200 {
					break;
				}
				turns += 1;
				cx.ui.collect_units(cx.gs, cx.es);
				let holder = holder_of(cx.gs, unit);
				if cx.gs.units[holder].has_animation_focus == 0 && is_multiplayer(cx.gs) {
					stop_moving(cx, holder);
					cx.gs.units[unit].animation.status.set_done();
				}
				cx.ui.end_moves(cx.gs, cx.es);
				if !cx.gs.units[unit].animation.status.is_done() {
					cx.ui.follow_move(cx.gs, cx.es, unit);
					if is_multiplayer(cx.gs) {
						cx.ui.pump_mouse_step(cx.gs, cx.es);
						cx.ui.pump_keyboard(cx.gs, cx.es);
						cx.ui.poll(cx.gs, cx.es);
					}
				}
			}
		}
		let Some((px, py)) = landing(real_x, real_y, to_x, to_y) else {
			return;
		};
		let anim = &mut cx.gs.units[unit].animation;
		anim.set_requested_xy(px, py);
		anim.set_current_xy(px, py);
		if is_army(cx.gs, unit) {
			let top = cx.gs.units[unit].army_top_defender;
			if let Some(top) = find_unit(cx.gs, top) {
				let animation = &mut cx.gs.units[top].animation;
				animation.set_current_xy(px, py);
				animation.set_requested_xy(px, py);
			}
		}
	}

	/// Two units' steps together (0x005bb210), the air combat's: each with
	/// its follow from its (x, y) toward its direction, as a step's animation
	/// does it (animate_move, across the map's seam too), then the animator
	/// run until no unit moves (at most 500 times in a network game, where
	/// each turn also pumps the input and ends the move of the unit's
	/// animation's holder unless it is in a battle of its own still alive);
	/// nothing for a unit that moves with protectors that has some. Its one
	/// caller always gives the other unit.
	pub fn draw_pair_move(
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
		// The neighbour's offsets, where the original has them, as their
		// addresses are passed on: x in the slot of the unit's direction.
		if cx.gs.units[unit].stack_move != 0 && cx.gs.units[unit].protectors.any_valid() {
			return;
		}
		let map = &cx.gs.scenario.map;
		let (mut offset_x, mut offset_y) = neighbor_offset(direction);
		let to_x = map.wrap_x(x + offset_x);
		let to_y = map.wrap_y(offset_y + y);
		(offset_x, offset_y) = neighbor_offset(other_direction);
		let other_to_x = map.wrap_x(offset_x + other_x);
		let other_to_y = map.wrap_y(other_y + offset_y);
		let (width, height) = (map.width, map.height);
		// Where each lands after a step across the seam.
		let mut landed = None;
		let mut other_landed = None;
		if follow {
			start_moving(cx, unit);
			let (to_x, real_x) = across(to_x, x, width);
			let (to_y, real_y) = across(to_y, y, height);
			let animation = &mut cx.gs.units[unit].animation;
			animation.set_requested_xy(pixel_x(to_x), pixel_y(to_y));
			animation.status.required_direction = direction;
			landed = landing(real_x, real_y, to_x, to_y);
		}
		if other_follow && let Some(other) = other {
			start_moving(cx, other);
			let (to_x, real_x) = across(other_to_x, other_x, width);
			let (to_y, real_y) = across(other_to_y, other_y, height);
			let animation = &mut cx.gs.units[other].animation;
			animation.set_requested_xy(pixel_x(to_x), pixel_y(to_y));
			animation.status.required_direction = other_direction;
			other_landed = landing(real_x, real_y, to_x, to_y);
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
				let holder = holder_of(cx.gs, unit);
				let dead = |gs: &GameState| {
					(Unit::max_hit_points(gs, holder) as u32)
						.wrapping_sub(gs.units[holder].damage as u32) as i32
						<= 0
				};
				let h = &cx.gs.units[holder];
				if h.has_animation_focus == 0 || (h.in_battle_animation != 0 && dead(cx.gs)) {
					stop_moving(cx, holder);
					cx.gs.units[unit].animation.status.set_done();
				}
			}
			turns += 1;
		}
		// Each one put at the real tile after a step across the seam.
		settle(cx.gs, unit, landed);
		if let Some(other) = other {
			settle(cx.gs, other, other_landed);
		}
	}
}

/// A step from `from` to `to` on an axis of `size` tiles: across the seam,
/// where it is more than two tiles the other way, the tile beyond the edge
/// it goes to and the real one it lands on; else `to` and none.
fn across(to: i32, from: i32, size: i32) -> (i32, Option<i32>) {
	let half = size / 2;
	let crosses = if to >= half {
		from < half && to - from > 2
	} else {
		from >= half && from - to > 2
	};
	if !crosses {
		return (to, None);
	}
	(if to >= half { to - size } else { to + size }, Some(to))
}

/// The map's pixels a step lands on where either axis crossed the seam:
/// the real tile's on that axis, `to`'s on the other.
fn landing(real_x: Option<i32>, real_y: Option<i32>, to_x: i32, to_y: i32) -> Option<(i32, i32)> {
	if real_x.is_none() && real_y.is_none() {
		return None;
	}
	Some((
		pixel_x(real_x.unwrap_or(to_x)),
		pixel_y(real_y.unwrap_or(to_y)),
	))
}

fn settle(gs: &mut GameState, unit: UnitRef, landed: Option<(i32, i32)>) {
	if let Some((px, py)) = landed {
		let animation = &mut gs.units[unit].animation;
		animation.set_requested_xy(px, py);
		animation.set_current_xy(px, py);
	}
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
		assert_eq!(across(99, 0, 100), (-1, Some(99)));
		assert_eq!(across(0, 99, 100), (100, Some(0)));
		assert_eq!(across(51, 50, 100), (51, None));
	}
}
