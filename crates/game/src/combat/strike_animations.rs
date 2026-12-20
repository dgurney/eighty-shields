//! The launch, missile flight and SDI interception, and the other
//! strikes' animations.

use civ3_engine::animation::{Animation, AnimationRef, UnitTypeArt};
use civ3_engine::files::TextReader;
use civ3_engine::unit_art::UnitArt;

use crate::engine::graphics::animation::UnitArtEffects;
use crate::engine::graphics::unit_art::{AnimationAt, UnitArtRules};
use crate::game::Game;
use crate::map::map::{neighbor_direction, neighbor_offset};
use crate::map::map_queries::direction;
use crate::net::multiplayer::is_multiplayer;
use crate::player::Leader;
use crate::scenario::Scenario;
use crate::state::map::tile_at;
use crate::state::{Cx, GameState, player, scenario};
use crate::tile_effect::TileEffect;
use crate::unit::{Unit, UnitRef};

mod source_literals {
	pub const STR_SAM_ANIMATION: &[u8] = b"Art\\Animations\\SAM\\SAM.ini";
	pub const STR_SDI_ANIMATION: &[u8] = b"Art\\Animations\\SDI\\SDI.ini";
}

use source_literals::*;

fn preferences(gs: &GameState, unit: UnitRef) -> u32 {
	Game::preferences_for(
		gs,
		scenario::unit_type(gs, gs.units[unit].r#type).unit_class,
	)
}
fn running(cx: &mut Cx<'_>, value: bool) {
	cx.ui.set_animating(value);
}
fn show(cx: &mut Cx<'_>, x: i32, y: i32) {
	if !is_multiplayer(cx.gs) {
		cx.ui.show_tile(cx.gs, cx.es, x, y);
	}
}
// The unit is back at its base. This restores the original map state
// even when the next part of the attack is still at the target.
fn restore_view(cx: &mut Cx<'_>, x: i32, y: i32) {
	show(cx, x, y);
	cx.ui.refresh_unit_poses(cx.gs, cx.es);
}
fn wait(cx: &mut Cx<'_>, ms: i32) {
	if !is_multiplayer(cx.gs) {
		cx.ui.wait(cx.gs, cx.es, ms, false);
	}
}
fn play(cx: &mut Cx<'_>, unit: UnitRef, kind: i32) {
	cx.ui.play_unit(cx.gs, cx.es, unit, kind, false);
}
fn run_animations(cx: &mut Cx<'_>) {
	cx.ui.run_animations(cx.gs, cx.es);
}

/// The animation setters add the half-tile after the original's signed
/// division. Keep its shifts in 32 bits, including across a map's seam.
fn pixel(coordinate: i32, shift: u32) -> i32 {
	(((coordinate as u32) << shift) as i32) / 2
}
fn position(animation: &mut Animation, x: i32, y: i32) {
	animation.status.current_x = pixel(x, 7) + 64;
	animation.status.current_y = pixel(y, 6) + 32;
}
fn destination(animation: &mut Animation, x: i32, y: i32) {
	animation.status.requested_x = pixel(x, 7) + 64;
	animation.status.requested_y = pixel(y, 6) + 32;
}
/// The unit's animation run until its move ends, or the unit has no hit
/// points left.
fn finish_motion(cx: &mut Cx<'_>, unit: UnitRef) {
	while !cx.gs.units[unit].animation.status.is_done() {
		let hp = (Unit::max_hit_points(cx.gs, unit) as u32)
			.wrapping_sub(cx.gs.units[unit].damage as u32) as i32;
		if hp <= 0 {
			break;
		}
		run_animations(cx);
	}
}
/// The tiles around (x, y) seen by the unit's owner's units.
fn reveal(cx: &mut Cx<'_>, unit: UnitRef, x: i32, y: i32) {
	for i in 0..9 {
		let (dx, dy) = neighbor_offset(i);
		let map = &cx.gs.scenario.map;
		let nx = map.wrap_x(x + dx);
		let ny = map.wrap_y(y + dy);
		if map.in_bounds(nx, ny) {
			let owner = cx.gs.units[unit].owner;
			Leader::see_by_units(cx, owner, nx, ny);
		}
	}
	cx.ui.redraw_sight();
}
fn centered(value: i32, dimension: i32) -> i32 {
	if value > dimension / 2 {
		value - dimension
	} else if value < -(dimension / 2) {
		value + dimension
	} else {
		value
	}
}
fn approach_y(gs: &GameState, from: i32, to: i32) -> i32 {
	let height = gs.scenario.map.height;
	if to < height / 2 && from >= height / 2 && from - to > 2 {
		to + height
	} else {
		to
	}
}

/// The animation's place and target of the map's pixels (px, py), as the
/// original calls them, and the tile's pixels that it passes them.
fn place(animation: &mut Animation, px: i32, py: i32) {
	animation.set_current_xy(px, py);
}
fn aim(animation: &mut Animation, px: i32, py: i32) {
	animation.set_requested_xy(px, py);
}
const HIT: i32 = 9;
fn distance(animation: &Animation) -> i32 {
	(animation.status.requested_y - animation.status.current_y).abs()
		+ (animation.status.requested_x - animation.status.current_x).abs()
}

fn end_drop(gs: &mut GameState, unit: UnitRef) {
	let animation = &mut gs.units[unit].animation;
	animation.status.current_animation = 0;
	animation.status.set_required_animation(Animation::IDLE);
}
fn forget_drop(cx: &mut Cx<'_>, unit: UnitRef, x: i32, y: i32) {
	cx.gs.units[unit].in_battle_animation = 0;
	cx.ui.clear_battle_units();
	cx.ui.show_battle(false);
	Unit::fog_air_mission(cx, unit, x, y);
}

/// The middle of the screen's tiles, moved onto a tile of the map's
/// diamonds.
fn screen_centre(cx: &Cx<'_>) -> (i32, i32) {
	let tiles = cx.ui.screen_tiles();
	let mut centre_x = (tiles.right + tiles.left) / 2;
	let centre_y = (tiles.top + tiles.bottom) / 2;
	if (centre_x & 1) != (centre_y & 1) {
		if centre_x & 1 != 0 {
			centre_x -= 1;
		}
		if centre_y & 1 != 0 {
			centre_x += 1;
		}
	}
	(centre_x, centre_y)
}

/// A strike's effect's animation, a local of the original's frame: made
/// with the frame, in the engine's arena while the animator may list it,
/// and ended with the frame.
fn frame_effect(cx: &mut Cx<'_>) -> AnimationRef {
	let made = Animation::new(cx.es);
	cx.es.animations.insert(made)
}
fn end_frame_effect(cx: &mut Cx<'_>, effect: AnimationRef) {
	if let Some(mut a) = cx.es.animations.remove(effect) {
		a.destruct(cx.es);
	}
}
/// The units' art's hold on the effect's art let go.
fn release_effect(cx: &mut Cx<'_>, effect: AnimationRef) {
	let mut a = std::mem::take(&mut cx.es.animations[effect]);
	UnitArt::release_animation(cx.es, &mut a);
	cx.es.animations[effect] = a;
}

/// The strike without its animations, which the preferences turn off: the
/// tile shown and seen, and the sight taken back.
fn strike_unseen(cx: &mut Cx<'_>, unit: UnitRef, x: i32, y: i32) {
	show(cx, x, y);
	reveal(cx, unit, x, y);
	Unit::fog_air_mission(cx, unit, x, y);
	running(cx, true);
	wait(cx, 200);
	running(cx, false);
}

fn on_map(gs: &GameState, x: i32, y: i32) -> bool {
	let map = &gs.scenario.map;
	x >= 0 && x < map.width && y >= 0 && y < map.height
}

/// The index of (x, y) as the original inlines tile_at's: unchecked.
fn tile_index(gs: &GameState, x: i32, y: i32) -> i32 {
	let map = &gs.scenario.map;
	(((map.width >> 1) as u32 * y as u32 + ((x as u32 & 0xFFFF) >> 1)) & 0xFFFF) as i32
}

/// Whether another unit of `unit`'s owner near (x, y) sees the tile, the
/// tile units' list walked as the original inlines it.
fn seen_by_another(gs: &GameState, unit: UnitRef, x: i32, y: i32) -> bool {
	let map = &gs.scenario.map;
	let list = &gs.tile_units;
	let owner = gs.units[unit].owner;
	let mut next = 0;
	for k in 0..0x31 {
		let (dx, dy) = neighbor_offset(k);
		let mx = map.wrap_x(x + dx);
		let my = map.wrap_y(y + dy);
		if !on_map(gs, mx, my) || !map.in_bounds(mx, my) {
			continue;
		}
		let t = map.tile(gs, tile_index(gs, mx, my));
		let mut id = list.get(gs.tiles[t].stack_index(), &mut next);
		while id != -1 {
			if let Some(other) = gs.unit_list.object(id)
				&& gs.units[other].owner == owner
				&& other != unit
				&& Unit::can_see_tile(gs, other, x, y)
			{
				return true;
			}
			let slot = next;
			match &list.slots {
				Some(slots) if slot >= 0 && slot <= list.last => {
					let s = slots[slot as usize];
					next = s.next;
					id = s.unit;
				}
				_ => {
					next = -1;
					id = list.no_unit;
				}
			}
		}
	}
	false
}

/// The next tile of a flight from (x, y) toward `direction`, by the
/// original's inlined wraps; the step's offsets asked anew each time.
fn step_from(gs: &GameState, x: i32, y: i32, direction: i32) -> (i32, i32) {
	let (step_dx, step_dy) = neighbor_offset(direction);
	let map = &gs.scenario.map;
	(map.wrap_x(x + step_dx), map.wrap_y(y + step_dy))
}

impl Unit {
	/// The strike's unit's sight taken back from around (x, y), where no unit
	/// of its owner's sees the tiles any more (0x005c7e90).
	pub fn fog_air_mission(cx: &mut Cx<'_>, unit: UnitRef, x: i32, y: i32) {
		for i in 0..9 {
			let (dx, dy) = neighbor_offset(i);
			let gs = &*cx.gs;
			let map = &gs.scenario.map;
			let nx = map.wrap_x(x + dx);
			let ny = map.wrap_y(y + dy);
			if !on_map(gs, nx, ny) {
				continue;
			}
			let owner = gs.units[unit].owner;
			let mut seen = gs.tiles[map.tile(gs, tile_index(gs, nx, ny))].visible[0];
			seen |= gs.tiles[tile_at(gs, nx, ny)].visible[1];
			seen |= gs.tiles[tile_at(gs, nx, ny)].visible[2];
			seen |= gs.tiles[tile_at(gs, nx, ny)].visible_by_recon;
			if seen & 1 << (player(gs, owner as u32).id as u32 & 31) == 0 {
				continue;
			}
			if Unit::can_see_tile(gs, unit, nx, ny) || seen_by_another(gs, unit, nx, ny) {
				continue;
			}
			let owner = cx.gs.units[unit].owner;
			Leader::unsee_by_units(cx, owner, nx, ny);
		}
		cx.ui.redraw_sight();
	}

	pub fn animate_nuke_launch(cx: &mut Cx<'_>, unit: UnitRef) {
		if preferences(cx.gs, unit) & Game::ANIMATE_BATTLES == 0
			|| !cx.gs.units[unit].animation.show_launch_animation(cx.es)
		{
			return;
		}
		if cx.gs.units[unit].animation.holds_art != 0 {
			cx.gs.units[unit].animation.status.required_direction = 5;
			play(cx, unit, 10);
		}
		running(cx, false);
		cx.ui.show_battle(true);
		cx.gs.units[unit].in_battle_animation = 1;
		cx.ui.add_battle_unit(unit);
		running(cx, true);
		let y = cx.gs.units[unit].y - 2;
		let mut top = cx.ui.screen_tiles().top;
		let height = cx.gs.scenario.map.height;
		if top >= height / 2 && y < height / 2 && top - y > 2 {
			top -= height;
		}
		let ux = cx.gs.units[unit].x;
		let animation = &mut cx.gs.units[unit].animation;
		position(animation, ux, y);
		destination(animation, ux, top);
		animation.status.required_direction = 5;
		finish_motion(cx, unit);
	}

	pub fn animate_cruise_missile(cx: &mut Cx<'_>, unit: UnitRef, x: i32, y: i32) {
		if preferences(cx.gs, unit) & Game::ANIMATE_BATTLES == 0 {
			strike_unseen(cx, unit, x, y);
			return;
		}
		let (ux, uy) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
		let dir = direction(cx.gs, x - ux, y - uy);
		let (dx, dy) = neighbor_offset(dir);
		let (step_x, step_y) = (dx, dy);
		let map = &cx.gs.scenario.map;
		let mut from_x = map.wrap_x(x - 2 * step_x);
		let mut from_y = map.wrap_y(y - 2 * step_y);
		let near = (centered(x, map.width) - centered(ux, map.width)).abs() < 3
			&& (centered(y, map.height) - centered(uy, map.height)).abs() < 3;
		if near {
			from_x = map.wrap_x(from_x + step_x);
			from_y = map.wrap_y(from_y + step_y);
		}
		running(cx, true);
		show(cx, x, y);
		run_animations(cx);
		reveal(cx, unit, x, y);
		let (old_x, old_y) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
		cx.gs.units[unit].x = from_x;
		cx.gs.units[unit].y = from_y;
		if cx.gs.units[unit].animation.holds_art != 0 {
			position(&mut cx.gs.units[unit].animation, from_x, from_y);
		}
		cx.ui.show_battle(true);
		cx.gs.units[unit].in_battle_animation = 1;
		cx.ui.add_battle_unit(unit);
		let mut step = |cx: &mut Cx<'_>| {
			let map = &cx.gs.scenario.map;
			let nx = map.wrap_x(from_x + step_x);
			let ny = map.wrap_y(from_y + step_y);
			let follow = u8::from(cx.gs.units[unit].animation.holds_art != 0);
			Unit::draw_move(cx, unit, from_x, from_y, dir, follow, 0);
			from_x = nx;
			from_y = ny;
			cx.gs.units[unit].x = nx;
			cx.gs.units[unit].y = ny;
		};
		if !near {
			step(cx);
		}
		step(cx);
		if cx.gs.units[unit].animation.holds_art != 0 {
			play(cx, unit, 3);
			cx.gs.units[unit].animation.status.required_direction = 5;
			if !cx.gs.units[unit].animation.show_attack_once(cx.es) {
				play(cx, unit, 6);
			}
		}
		cx.gs.units[unit].in_battle_animation = 0;
		// int_copy(end, end, first) copies nothing; the ints' destroy is empty.
		cx.ui.clear_battle_units();
		cx.ui.show_battle(false);
		if cx.gs.units[unit].animation.show_attack_once(cx.es) {
			cx.gs.units[unit].spent = 1;
			cx.ui.forget_unit(cx.gs, unit);
		} else {
			wait(cx, 250);
		}
		cx.gs.units[unit].x = old_x;
		cx.gs.units[unit].y = old_y;
		Unit::fog_air_mission(cx, unit, x, y);
		running(cx, false);
	}

	pub fn animate_sdi(cx: &mut Cx<'_>, unit: UnitRef, x: i32, y: i32) {
		let tiles = cx.ui.screen_tiles();
		let mut center_x = (tiles.left + tiles.right) / 2;
		let center_y = (tiles.top + tiles.bottom) / 2;
		if (center_x & 1) != (center_y & 1) {
			center_x += if center_y & 1 != 0 { 1 } else { -1 };
		}
		// The effect's animation, a local of the frame made here.
		let effect = frame_effect(cx);
		if preferences(cx.gs, unit) & Game::ANIMATE_BATTLES == 0 {
			strike_unseen(cx, unit, x, y);
		} else {
			UnitArt::load_animation(
				cx,
				STR_SDI_ANIMATION,
				AnimationAt::Engine(effect),
				0,
				!0,
				1,
				true,
			);
			{
				let e = &mut cx.es.animations[effect];
				position(e, x, y - 2);
				destination(e, x, y - 2);
				e.status.required_direction = 5;
				e.status.tile_x = x;
				e.status.tile_y = y;
			}
			cx.ui.add_battle_effect(effect);
			show(cx, x, y);
			running(cx, true);
			run_animations(cx);
			running(cx, false);
			reveal(cx, unit, x, y);
			cx.gs.units[unit].in_battle_animation = 1;
			cx.ui.add_battle_unit(unit);
			cx.ui.show_battle(true);
			running(cx, true);
			let mut from_y = if y < 0 { 0 } else { cx.ui.screen_tiles().top };
			if (x as u32).wrapping_add(y as u32) & 1 != 0 {
				from_y = y + 1;
			}
			let to_y = approach_y(cx.gs, from_y, y - 3);
			{
				let animation = &mut cx.gs.units[unit].animation;
				position(animation, x, from_y);
				destination(animation, x, to_y);
			}
			let (old_x, old_y) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
			cx.gs.units[unit].x = x;
			cx.gs.units[unit].y = from_y;
			cx.gs.units[unit].animation.status.required_direction = 4;
			finish_motion(cx, unit);
			cx.es.animations[effect].status.set_required_animation(6);
			let to_y = approach_y(cx.gs, from_y, y - 2);
			destination(&mut cx.gs.units[unit].animation, x, to_y);
			finish_motion(cx, unit);
			let art = cx.gs.units[unit]
				.animation
				.info
				.expect("a unit on the map holds its art");
			UnitTypeArt::stop_sound(cx.es, art, 2);
			let to_y = approach_y(cx.gs, from_y, y);
			{
				let animation = &mut cx.gs.units[unit].animation;
				animation.status.set_required_animation(Animation::VICTORY);
				destination(animation, x, to_y);
				animation.status.required_direction = 5;
				animation.defer_required_animation = 1;
			}
			play(cx, unit, 9);
			{
				let animation = &mut cx.gs.units[unit].animation;
				animation.defer_required_animation = 0;
				animation.visible = 0;
			}
			cx.gs.units[unit].x = old_x;
			cx.gs.units[unit].y = old_y;
			cx.ui.clear_battle_units();
			cx.gs.units[unit].in_battle_animation = 0;
			cx.ui.show_battle(false);
			restore_view(cx, center_x, center_y);
			running(cx, false);
			Unit::fog_air_mission(cx, unit, x, y);
			cx.ui.clear_battle_effects();
			release_effect(cx, effect);
		}
		end_frame_effect(cx, effect);
	}

	/// An air drop's flight onto (x, y), and the screen and the unit put
	/// back.
	pub fn draw_helicopter_drop(cx: &mut Cx<'_>, unit: UnitRef, x: i32, y: i32) {
		let (centre_x, centre_y) = screen_centre(cx);
		let (ux, uy) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
		let dir = direction(cx.gs, x - ux, y - uy);
		let offset = |n: i32| {
			let (dx, dy) = neighbor_offset(n);
			(dx, dy)
		};
		let (dx, dy) = offset(dir);
		let map = &cx.gs.scenario.map;
		let mut from_x = map.wrap_x((x as u32).wrapping_sub((dx as u32).wrapping_mul(2)) as i32);
		let mut from_y = map.wrap_y((y as u32).wrapping_sub((dy as u32).wrapping_mul(2)) as i32);
		let mut near = false;
		if (centered(x, map.width) - centered(ux, map.width)).abs() <= 2
			&& (centered(y, map.height) - centered(uy, map.height)).abs() <= 2
		{
			let (nx, ny) = offset(dir);
			from_x = map.wrap_x(from_x + nx);
			from_y = map.wrap_y(from_y + ny);
			near = true;
		}
		running(cx, true);
		show(cx, x, y);
		run_animations(cx);
		reveal(cx, unit, x, y);
		let (home_x, home_y) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
		cx.gs.units[unit].x = from_x;
		cx.gs.units[unit].y = from_y;
		if cx.gs.units[unit].animation.holds_art != 0 {
			cx.gs.units[unit]
				.animation
				.set_current_xy(pixel(from_x, 7), pixel(from_y, 6));
		}
		cx.ui.show_battle(true);
		cx.gs.units[unit].in_battle_animation = 1;
		cx.ui.add_battle_unit(unit);
		// A step's animation from the unit's place, and its next place. The
		// original reads the visibility of the unit's tile and, where the
		// screen's player sees it, the next tile three times, and keeps none
		// of it.
		let step = |cx: &mut Cx<'_>| {
			let (sx, sy) = offset(dir);
			let (ux, uy) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
			let map = &cx.gs.scenario.map;
			let to_x = map.wrap_x(ux + sx);
			let to_y = map.wrap_y(uy + sy);
			let follow = u8::from(cx.gs.units[unit].animation.holds_art != 0);
			Unit::draw_move(cx, unit, ux, uy, dir, follow, 0);
			cx.gs.units[unit].x = to_x;
			cx.gs.units[unit].y = to_y;
		};
		if !near {
			step(cx);
		}
		step(cx);
		if cx.gs.units[unit].animation.holds_art != 0 {
			play(cx, unit, 0xc);
		}
		cx.gs.units[unit].x = home_x;
		cx.gs.units[unit].y = home_y;
		if cx.gs.units[unit].animation.holds_art != 0 {
			let animation = &mut cx.gs.units[unit].animation;
			animation.set_current_xy(pixel(home_x, 7), pixel(home_y, 6));
			destination(animation, home_x, home_y);
			end_drop(cx.gs, unit);
		}
		forget_drop(cx, unit, x, y);
		show(cx, centre_x, centre_y);
		running(cx, false);
	}

	/// A paradrop's animation onto (x, y).
	pub fn draw_paratrooper_drop(cx: &mut Cx<'_>, unit: UnitRef, x: i32, y: i32) {
		running(cx, true);
		show(cx, x, y);
		run_animations(cx);
		reveal(cx, unit, x, y);
		let (home_x, home_y) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
		if cx.gs.units[unit].animation.holds_art != 0 {
			let animation = &mut cx.gs.units[unit].animation;
			animation.set_current_xy(pixel(x, 7), pixel(y, 6));
			destination(animation, x, y);
		}
		cx.ui.show_battle(true);
		cx.gs.units[unit].in_battle_animation = 1;
		cx.ui.add_battle_unit(unit);
		if cx.gs.units[unit].animation.holds_art != 0 {
			cx.gs.units[unit].animation.status.required_direction = 5;
			play(cx, unit, 0xc);
		}
		end_drop(cx.gs, unit);
		wait(cx, 0xc8);
		cx.gs.units[unit].x = home_x;
		cx.gs.units[unit].y = home_y;
		forget_drop(cx, unit, x, y);
		running(cx, false);
	}

	/// A strike's flight's step toward `direction`, which queues the effect's
	/// hit on the way, and a strike's animation on (x, y): its effect, the
	/// unit's flight in, and its sight taken back (0x005cb990).
	pub fn bombing_scoot(
		cx: &mut Cx<'_>,
		unit: UnitRef,
		x: i32,
		y: i32,
		direction_: i32,
		effect: AnimationRef,
		follow: bool,
	) {
		let (dx, dy) = neighbor_offset(direction_);
		let map = &cx.gs.scenario.map;
		let mut to_x = map.wrap_x(dx + x);
		let mut to_y = map.wrap_y(dy + y);
		if !follow {
			return;
		}
		let (real_x, real_y) = (to_x, to_y);
		if cx.gs.units[unit].moving == 0 {
			cx.ui.add_moving(unit);
		}
		cx.gs.units[unit].moving = 1;
		let mut wrapped = false;
		let map = &cx.gs.scenario.map;
		let width = map.width;
		let half_width = width / 2;
		let crosses_x = if to_x >= half_width {
			x < half_width && to_x - x > 2
		} else {
			x >= half_width && x - to_x > 2
		};
		if crosses_x {
			to_x = if to_x >= half_width {
				to_x - width
			} else {
				to_x + width
			};
			wrapped = true;
		}
		let height = map.height;
		let half_height = height / 2;
		let crosses_y = if to_y >= half_height {
			y < half_height && to_y - y > 2
		} else {
			y >= half_height && y - to_y > 2
		};
		if crosses_y {
			to_y = if to_y >= half_height {
				to_y - height
			} else {
				to_y + height
			};
			wrapped = true;
		}
		let facing = direction(cx.gs, to_x - x, to_y - y);
		let start = {
			let animation = &mut cx.gs.units[unit].animation;
			aim(animation, pixel(to_x, 7), pixel(to_y, 6));
			animation.status.set_required_animation(Animation::IDLE);
			animation.status.required_direction = facing;
			distance(animation)
		};
		let mut hit_queued = false;
		let mut turns = 0;
		while cx.ui.moving_count() > 0 {
			if is_multiplayer(cx.gs) && turns >= 400 {
				break;
			}
			turns += 1;
			if distance(&cx.gs.units[unit].animation) <= start * 3 / 4 && !hit_queued {
				let e = &mut cx.es.animations[effect];
				e.visible = 1;
				e.status.tile_x = real_x;
				e.status.tile_y = real_y;
				e.status.set_required_animation(HIT);
				hit_queued = true;
			}
			run_animations(cx);
			if is_multiplayer(cx.gs) {
				cx.ui.poll(cx.gs, cx.es);
				cx.ui.pump_mouse(cx.gs, cx.es);
				cx.ui.pump_keyboard(cx.gs, cx.es);
			}
		}
		if !wrapped {
			return;
		}
		let animation = &mut cx.gs.units[unit].animation;
		aim(animation, pixel(real_x, 7), pixel(real_y, 6));
		place(animation, pixel(real_x, 7), pixel(real_y, 6));
	}

	/// An air strike's flight over (x, y) and its hit's effect (0x005ca860).
	pub fn draw_bombing_run(cx: &mut Cx<'_>, unit: UnitRef, x: i32, y: i32) {
		// The original's path is MAX_PATH bytes. The INI's path names the
		// unit icons' folder line twice, and a line is up to
		// TextReader::line_max - 1 bytes, so this one holds Art\Units\,
		// both, \,.INI and the NUL.
		let mut path =
			vec![0u8; b"Art\\Units\\\\.INI\0".len() + 2 * (TextReader::LINE_MAX as usize - 1)];
		let (centre_x, centre_y) = screen_centre(cx);
		// The effect's animation, a local of the frame made here.
		let effect = frame_effect(cx);
		if preferences(cx.gs, unit) & Game::ANIMATE_BATTLES == 0 {
			strike_unseen(cx, unit, x, y);
			end_frame_effect(cx, effect);
			return;
		}
		let (ux, uy) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
		let dir = direction(cx.gs, x - ux, y - uy);
		let (offset_b, offset_a) = neighbor_offset(dir);
		let map = &cx.gs.scenario.map;
		let from_x = map.wrap_x(x - 2 * offset_b);
		let from_y = map.wrap_y(y - 2 * offset_a);
		let owner = cx.gs.units[unit].owner;
		let era = player(cx.gs, owner as u32).era;
		Scenario::animation_path(cx, unit, era, &mut path);
		let path = civ3_base::text::cstr::view(&path).to_vec();
		UnitArt::load_animation(cx, &path, AnimationAt::Engine(effect), 0, !0, 1, true);
		{
			let e = &mut cx.es.animations[effect];
			e.visible = 0;
			place(e, pixel(x, 7), pixel(y, 6));
			aim(e, pixel(x, 7), pixel(y, 6));
			e.status.required_direction = dir;
		}
		cx.ui.add_battle_effect(effect);
		show(cx, x, y);
		running(cx, true);
		run_animations(cx);
		running(cx, false);
		reveal(cx, unit, x, y);
		cx.gs.units[unit].in_battle_animation = 1;
		cx.ui.add_battle_unit(unit);
		cx.ui.show_battle(true);
		place(
			&mut cx.gs.units[unit].animation,
			pixel(from_x, 7),
			pixel(from_y, 6),
		);
		let (old_x, old_y) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
		cx.gs.units[unit].x = from_x;
		cx.gs.units[unit].y = from_y;
		let follow = |gs: &GameState| u8::from(gs.units[unit].animation.holds_art != 0);
		let (x1, y1) = step_from(cx.gs, cx.gs.units[unit].x, cx.gs.units[unit].y, dir);
		let f = follow(cx.gs);
		Unit::draw_move(cx, unit, from_x, from_y, dir, f, 0);
		cx.gs.units[unit].x = x1;
		cx.gs.units[unit].y = y1;
		let f = follow(cx.gs) != 0;
		Unit::bombing_scoot(cx, unit, x1, y1, dir, effect, f);
		let (x2, y2) = step_from(cx.gs, cx.gs.units[unit].x, cx.gs.units[unit].y, dir);
		cx.gs.units[unit].x = x2;
		cx.gs.units[unit].y = y2;
		let f = follow(cx.gs);
		Unit::draw_move(cx, unit, x2, y2, dir, f, 0);
		let (x3, y3) = step_from(cx.gs, cx.gs.units[unit].x, cx.gs.units[unit].y, dir);
		cx.gs.units[unit].x = x3;
		cx.gs.units[unit].y = y3;
		let f = follow(cx.gs);
		Unit::draw_move(cx, unit, x3, y3, dir, f, 0);
		cx.gs.units[unit].in_battle_animation = 0;
		// int_copy(end, end, first) copies nothing; the ints' destroy is empty.
		cx.ui.clear_battle_units();
		cx.ui.show_battle(false);
		cx.gs.units[unit].y = old_y;
		cx.gs.units[unit].x = old_x;
		{
			let animation = &mut cx.gs.units[unit].animation;
			place(animation, pixel(old_x, 7), pixel(old_y, 6));
			aim(animation, pixel(old_x, 7), pixel(old_y, 6));
		}
		running(cx, true);
		wait(cx, 250);
		if cx.gs.units[unit].owner == cx.ui.screen_player() {
			restore_view(cx, centre_x, centre_y);
		}
		running(cx, false);
		Unit::fog_air_mission(cx, unit, x, y);
		cx.ui.clear_battle_effects();
		release_effect(cx, effect);
		end_frame_effect(cx, effect);
	}

	/// A bombardment's effect on (x, y), a hit's or a miss's (0x005caf80).
	pub fn draw_artillery_impact(cx: &mut Cx<'_>, unit: UnitRef, x: i32, y: i32, hit_: bool) {
		if preferences(cx.gs, unit) & Game::ANIMATE_BATTLES == 0 {
			return;
		}
		if cx.gs.units[unit].animation.show_attack_once(cx.es) {
			return;
		}
		if scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).bombard_effects == 0 {
			return;
		}
		let screen = cx.ui.screen_player();
		let gs = &*cx.gs;
		let map = &gs.scenario.map;
		let index =
			(((map.width >> 1) as u32 * y as u32 + ((x as u32 & 0xFFFF) >> 1)) & 0xFFFF) as i32;
		let mut seen = gs.tiles[map.tile(gs, index)].visible[0];
		seen |= gs.tiles[map.tile(gs, index)].visible[1];
		seen |= gs.tiles[tile_at(gs, x, y)].visible[2];
		seen |= gs.tiles[tile_at(gs, x, y)].visible_by_recon;
		if seen & 1 << (player(gs, screen as u32).id as u32 & 31) == 0 {
			return;
		}
		let on_water = gs.tiles[map.tile(gs, index)].is_water();
		let made = TileEffect {
			animation: Animation::new(cx.es),
			..TileEffect::default()
		};
		let e = cx.gs.tile_effect_arena.insert(made);
		let across = (cx.es.rand.rand() as i32) % 21;
		let up = (cx.es.rand.rand() as i32) % 21;
		let which = (cx.es.rand.rand() as i32) % 4;
		// The hits' kinds by the third draw, and the misses' on land and
		// water (effect_animation_load's).
		const HITS: [i32; 4] = [6, 4, 3, 5];
		const MISS: i32 = 7;
		const MISS_ON_WATER: i32 = 8;
		let kind = if hit_ {
			HITS[which as usize]
		} else if on_water {
			MISS_ON_WATER
		} else {
			MISS
		};
		{
			let effect = &mut cx.gs.tile_effect_arena[e];
			effect.x = x;
			effect.y = y;
			effect.expires_at_ms = 0;
			effect.random_start = 0;
			effect.kind = kind;
			effect.next = None;
			effect.prev = None;
		}
		UnitArt::load_effect(cx, AnimationAt::TileEffect(e), kind);
		let (dx, dy) = if hit_ {
			(0, 0x14)
		} else {
			(across - 10, up - 10)
		};
		{
			let effect = &mut cx.gs.tile_effect_arena[e].animation;
			effect.status.tile_x = x;
			effect.status.tile_y = y;
			place(effect, pixel(x, 7) + dx, pixel(y, 6) - dy);
			aim(effect, pixel(x, 7) + dx, pixel(y, 6) - dy);
			effect.status.required_direction = 5;
			effect.status.set_required_animation(Animation::DEATH);
		}
		// Linked at the end of the effects' list.
		if let Some(first) = cx.gs.tile_effects {
			let mut last = first;
			while let Some(next) = cx.gs.tile_effect_arena[last].next {
				last = next;
			}
			cx.gs.tile_effect_arena[last].next = Some(e);
			cx.gs.tile_effect_arena[e].prev = Some(last);
		} else {
			cx.gs.tile_effects = Some(e);
		}
		wait(cx, 500);
	}

	/// A nuke's blast on (x, y): its drop and death, or a strike's animation
	/// (0x005c9460).
	pub fn draw_nuke(cx: &mut Cx<'_>, unit: UnitRef, x: i32, y: i32) {
		let (centre_x, centre_y) = screen_centre(cx);
		if !cx.gs.units[unit].animation.show_drop_animation(cx.es) {
			Unit::draw_bombing_run(cx, unit, x, y);
			return;
		}
		if preferences(cx.gs, unit) & Game::ANIMATE_BATTLES == 0 {
			strike_unseen(cx, unit, x, y);
			return;
		}
		show(cx, x, y);
		running(cx, true);
		run_animations(cx);
		running(cx, false);
		reveal(cx, unit, x, y);
		cx.ui.show_battle(true);
		cx.gs.units[unit].in_battle_animation = 1;
		cx.ui.add_battle_unit(unit);
		running(cx, true);
		let top = cx.ui.screen_tiles().top;
		let mut from_y = if top < 0 { 0 } else { top };
		if y < 0 {
			from_y = 0;
		}
		if (x as u32).wrapping_add(y as u32) & 1 != 0 {
			from_y = y + 1;
		}
		let (old_x, old_y) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
		cx.gs.units[unit].x = x;
		cx.gs.units[unit].y = from_y;
		let to_y = approach_y(cx.gs, from_y, y);
		{
			let animation = &mut cx.gs.units[unit].animation;
			place(animation, pixel(x, 7), pixel(from_y, 6));
			aim(animation, pixel(x, 7), pixel(to_y, 6));
			animation.status.required_direction = 4;
		}
		finish_motion(cx, unit);
		if cx.gs.units[unit].animation.holds_art != 0 {
			cx.ui.toggle_shaking();
			cx.gs.units[unit].animation.status.required_direction = 5;
			play(cx, unit, Animation::DEATH);
			cx.ui.toggle_shaking();
			cx.ui.redraw_map();
			cx.ui.keep_cursor();
		}
		wait(cx, 250);
		cx.gs.units[unit].x = old_x;
		cx.gs.units[unit].y = old_y;
		cx.ui.clear_battle_units();
		cx.gs.units[unit].in_battle_animation = 0;
		cx.ui.show_battle(false);
		restore_view(cx, centre_x, centre_y);
		running(cx, false);
		Unit::fog_air_mission(cx, unit, x, y);
	}

	/// An interception's animation on (x, y): the SAM's effect and the unit's
	/// flight in to its death (0x005cb2a0).
	pub fn draw_sam_interception(cx: &mut Cx<'_>, unit: UnitRef, x: i32, y: i32) {
		let (centre_x, centre_y) = screen_centre(cx);
		// The effect's animation, a local of the frame made here.
		let effect = frame_effect(cx);
		if preferences(cx.gs, unit) & Game::ANIMATE_BATTLES == 0 {
			strike_unseen(cx, unit, x, y);
			end_frame_effect(cx, effect);
			return;
		}
		let (ux, uy) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
		let dir = direction(cx.gs, x - ux, y - uy);
		let (offset_a, offset_b) = neighbor_offset(dir);
		let map = &cx.gs.scenario.map;
		let from_x = map.wrap_x(x - 2 * offset_a);
		let from_y = map.wrap_y(y - 2 * offset_b);
		UnitArt::load_animation(
			cx,
			STR_SAM_ANIMATION,
			AnimationAt::Engine(effect),
			0,
			!0,
			1,
			true,
		);
		cx.ui.add_battle_effect(effect);
		let facing = neighbor_direction(dir + 4);
		{
			let e = &mut cx.es.animations[effect];
			place(e, pixel(x, 7), pixel(y, 6));
			aim(e, pixel(x, 7), pixel(y, 6));
			e.status.tile_x = x;
			e.status.tile_y = y;
			e.status.required_direction = facing;
		}
		show(cx, x, y);
		running(cx, true);
		run_animations(cx);
		running(cx, false);
		reveal(cx, unit, x, y);
		place(
			&mut cx.gs.units[unit].animation,
			pixel(from_x, 7),
			pixel(from_y, 6),
		);
		cx.gs.units[unit].in_battle_animation = 1;
		cx.ui.add_battle_unit(unit);
		cx.ui.show_battle(true);
		cx.es.animations[effect]
			.status
			.set_required_animation(Animation::DEATH);
		let (old_x, old_y) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
		cx.gs.units[unit].x = from_x;
		cx.gs.units[unit].y = from_y;
		let follow = |gs: &GameState| u8::from(gs.units[unit].animation.holds_art != 0);
		let (x1, y1) = step_from(cx.gs, cx.gs.units[unit].x, cx.gs.units[unit].y, dir);
		let f = follow(cx.gs);
		Unit::draw_move(cx, unit, from_x, from_y, dir, f, 0);
		cx.gs.units[unit].x = x1;
		cx.gs.units[unit].y = y1;
		let (x2, y2) = step_from(cx.gs, cx.gs.units[unit].x, cx.gs.units[unit].y, dir);
		let f = follow(cx.gs);
		Unit::draw_move(cx, unit, x1, y1, dir, f, 0);
		cx.gs.units[unit].x = x2;
		cx.gs.units[unit].y = y2;
		cx.gs.units[unit]
			.animation
			.status
			.set_required_animation(Animation::DEATH);
		let f = follow(cx.gs);
		Unit::draw_move(cx, unit, x2, y2, dir, f, 0);
		let (x3, y3) = step_from(cx.gs, cx.gs.units[unit].x, cx.gs.units[unit].y, dir);
		cx.gs.units[unit].x = x3;
		cx.gs.units[unit].y = y3;
		cx.gs.units[unit].in_battle_animation = 0;
		// int_copy(end, end, first) copies nothing; the ints' destroy is empty.
		cx.ui.clear_battle_units();
		cx.ui.show_battle(false);
		cx.gs.units[unit].y = old_y;
		cx.gs.units[unit].x = old_x;
		{
			let animation = &mut cx.gs.units[unit].animation;
			place(animation, pixel(old_x, 7), pixel(old_y, 6));
			aim(animation, pixel(old_x, 7), pixel(old_y, 6));
		}
		running(cx, true);
		wait(cx, 250);
		restore_view(cx, centre_x, centre_y);
		running(cx, false);
		Unit::fog_air_mission(cx, unit, x, y);
		cx.ui.clear_battle_effects();
		release_effect(cx, effect);
		end_frame_effect(cx, effect);
	}

	/// Air combat's animation on (x, y) of the unit and its interceptor, which
	/// won where `won` (0x005c9f10).
	pub fn draw_interception(
		cx: &mut Cx<'_>,
		unit: UnitRef,
		x: i32,
		y: i32,
		interceptor: UnitRef,
		won: bool,
	) {
		let (centre_x, centre_y) = screen_centre(cx);
		if preferences(cx.gs, unit) & Game::ANIMATE_BATTLES == 0 {
			show(cx, x, y);
			reveal(cx, unit, x, y);
			Unit::fog_air_mission(cx, unit, x, y);
			running(cx, true);
			if is_multiplayer(cx.gs) {
				cx.ui.wait(cx.gs, cx.es, 200, false);
			}
			running(cx, false);
			return;
		}
		#[derive(Clone, Copy, Default)]
		struct Flight {
			direction: i32,
			x: i32,
			y: i32,
		}
		let mut mine = Flight::default();
		let mut theirs = Flight::default();
		let (ux, uy) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
		mine.direction = direction(cx.gs, x - ux, y - uy);
		let (start_dx, start_dy) = neighbor_offset(mine.direction);
		let map = &cx.gs.scenario.map;
		mine.x = map.wrap_x(x - 2 * start_dx);
		mine.y = map.wrap_y(y - 2 * start_dy);
		theirs.direction = if mine.direction - 2 < 1 {
			mine.direction + 6
		} else {
			mine.direction - 2
		};
		let (step_dx, step_dy) = neighbor_offset(theirs.direction);
		theirs.x = map.wrap_x(x - 2 * step_dx);
		theirs.y = map.wrap_y(y - 2 * step_dy);
		cx.ui.show_tile(cx.gs, cx.es, x, y);
		running(cx, true);
		run_animations(cx);
		running(cx, false);
		reveal(cx, unit, x, y);
		// The first flier along a north-south line is quicker by 10.
		let north_south = |d: i32| d == 8 || d == 4;
		let (mine_direction, theirs_direction) = (mine.direction, theirs.direction);
		let quicken = |cx: &mut Cx<'_>, by: i32| {
			let flier = if north_south(theirs_direction) {
				Some(interceptor)
			} else if north_south(mine_direction) {
				Some(unit)
			} else {
				None
			};
			if let Some(flier) = flier
				&& cx.gs.units[flier].animation.holds_art != 0
			{
				let art = cx.gs.units[flier]
					.animation
					.info
					.expect("a unit on the map holds its art");
				cx.es.unit_type_arts[art].fast_speed += by;
			}
		};
		quicken(cx, 10);
		{
			let animation = &mut cx.gs.units[unit].animation;
			place(animation, pixel(mine.x, 7), pixel(mine.y, 6));
			aim(animation, pixel(mine.x, 7), pixel(mine.y, 6));
		}
		{
			let animation = &mut cx.gs.units[interceptor].animation;
			place(animation, pixel(theirs.x, 7), pixel(theirs.y, 6));
			aim(animation, pixel(theirs.x, 7), pixel(theirs.y, 6));
		}
		let winner = if won { interceptor } else { unit };
		let loser = if won { unit } else { interceptor };
		let (mut ahead, mut behind) = if won { (theirs, mine) } else { (mine, theirs) };
		cx.gs.units[winner].in_battle_animation = 1;
		cx.gs.units[loser].in_battle_animation = 1;
		cx.ui.add_battle_unit(winner);
		cx.ui.add_battle_unit(loser);
		cx.gs.units[winner].animation.visible = 0;
		cx.ui.collect_units(cx.gs, cx.es);
		cx.ui.show_battle(true);
		let (loser_x, winner_x, winner_y, loser_y) = (
			cx.gs.units[loser].x,
			cx.gs.units[winner].x,
			cx.gs.units[winner].y,
			cx.gs.units[loser].y,
		);
		cx.gs.units[winner].y = ahead.y;
		cx.gs.units[winner].x = ahead.x;
		cx.gs.units[loser].x = behind.x;
		cx.gs.units[loser].y = behind.y;
		let together = |cx: &mut Cx<'_>, ahead: Flight, behind: Flight| {
			let loser_follow = cx.gs.units[loser].animation.holds_art != 0;
			let winner_follow = cx.gs.units[winner].animation.holds_art != 0;
			Unit::draw_pair_move(
				cx,
				loser,
				Some(winner),
				behind.x,
				behind.y,
				ahead.x,
				ahead.y,
				behind.direction,
				ahead.direction,
				loser_follow,
				winner_follow,
			);
		};
		{
			let (nx, ny) = step_from(cx.gs, behind.x, behind.y, behind.direction);
			Unit::draw_move(cx, loser, behind.x, behind.y, behind.direction, 1, 0);
			behind.x = nx;
			cx.gs.units[loser].x = nx;
			cx.gs.units[loser].y = ny;
			behind.y = ny;
		}
		cx.gs.units[winner].animation.visible = 1;
		cx.gs.units[winner]
			.animation
			.status
			.set_required_animation(Animation::ATTACK);
		together(cx, ahead, behind);
		{
			let (nx, ny) = step_from(cx.gs, behind.x, behind.y, behind.direction);
			behind.x = nx;
			behind.y = ny;
			cx.gs.units[loser].y = ny;
			cx.gs.units[loser].x = nx;
		}
		{
			let (nx, ny) = step_from(cx.gs, ahead.x, ahead.y, ahead.direction);
			ahead.x = nx;
			ahead.y = ny;
			cx.gs.units[winner].y = ny;
			cx.gs.units[winner].x = nx;
		}
		cx.gs.units[winner]
			.animation
			.status
			.set_required_animation(Animation::IDLE);
		cx.gs.units[loser]
			.animation
			.status
			.set_required_animation(Animation::DEATH);
		together(cx, ahead, behind);
		{
			// The way behind's last tile, which nothing reads after.
			let (nx, ny) = step_from(cx.gs, behind.x, behind.y, behind.direction);
			cx.gs.units[loser].y = ny;
			cx.gs.units[loser].x = nx;
		}
		{
			let (nx, ny) = step_from(cx.gs, ahead.x, ahead.y, ahead.direction);
			cx.gs.units[winner].x = nx;
			cx.gs.units[winner].y = ny;
			let follow = u8::from(cx.gs.units[winner].animation.holds_art != 0);
			Unit::draw_move(cx, winner, nx, ny, ahead.direction, follow, 0);
		}
		cx.gs.units[winner].x = winner_x;
		cx.gs.units[winner].y = winner_y;
		cx.gs.units[loser].x = loser_x;
		cx.gs.units[loser].y = loser_y;
		for flier in [winner, loser] {
			let (fx, fy) = (cx.gs.units[flier].x, cx.gs.units[flier].y);
			let animation = &mut cx.gs.units[flier].animation;
			place(animation, pixel(fx, 7), pixel(fy, 6));
			aim(animation, pixel(fx, 7), pixel(fy, 6));
		}
		cx.gs.units[winner].in_battle_animation = 0;
		cx.gs.units[loser].in_battle_animation = 0;
		// The units' vector emptied, as int_copy(end, end, first) leaves it.
		cx.ui.clear_battle_units();
		cx.ui.show_battle(false);
		quicken(cx, -10);
		running(cx, true);
		cx.ui.collect_units(cx.gs, cx.es);
		wait(cx, 250);
		restore_view(cx, centre_x, centre_y);
		running(cx, false);
		Unit::fog_air_mission(cx, unit, x, y);
	}
}
