//! The animation's step, its update (its vtable's slot 4) by the seconds
//! the animator gives it, which plays its kind's frames, moves it toward
//! its target and turns it to its direction, and starts the kind that comes
//! next; its frame's decode and its draw; and its art's sound of a kind
//! played.
//!
//! An animation is a member of its holder (a unit, a tile's effect, a
//! city, or the engine's arena); each step takes it out of its place for
//! the call (`AnimationAt`), as nothing it calls reads the animation, and
//! puts it back.

use civ3_base::float::F32;
use civ3_base::x86::ftol;
use civ3_engine::animation::{Animation, UnitTypeArt, UnitTypeArtRef};
use civ3_engine::audio::Sound;
use civ3_game::engine::graphics::unit_art::AnimationAt;
use civ3_game::unit::Unit;

use crate::engine::form::SurfaceAt;
use crate::main_screen::MainScreen;
use crate::state::UiCx;

mod source_literals {
	civ3_base::string!(pub str_animation_missing = b" animation doesn't exist\n");
	civ3_base::string!(pub str_draw_init_failed = b"Call to drawInit (...) FAILED!!!\n");
}

/// The animation at its place, taken out for a step.
fn take(cx: &mut UiCx<'_>, at: AnimationAt) -> Animation {
	match at {
		AnimationAt::unit(u) => std::mem::take(&mut cx.gs.units[u].animation),
		AnimationAt::tile_effect(e) => std::mem::take(&mut cx.gs.tile_effect_arena[e].animation),
		AnimationAt::city(c) => std::mem::take(&mut cx.gs.cities[c].animation),
		AnimationAt::engine(h) => std::mem::take(&mut cx.es.animations[h]),
	}
}

fn put(cx: &mut UiCx<'_>, at: AnimationAt, animation: Animation) {
	match at {
		AnimationAt::unit(u) => cx.gs.units[u].animation = animation,
		AnimationAt::tile_effect(e) => cx.gs.tile_effect_arena[e].animation = animation,
		AnimationAt::city(c) => cx.gs.cities[c].animation = animation,
		AnimationAt::engine(h) => cx.es.animations[h] = animation,
	}
}

/// `f` of the animation at `at`, taken out of its place meanwhile.
fn with<T>(
	cx: &mut UiCx<'_>,
	at: AnimationAt,
	f: impl FnOnce(&mut UiCx<'_>, &mut Animation) -> T,
) -> T {
	let mut a = take(cx, at);
	let result = f(cx, &mut a);
	put(cx, at, a);
	result
}

fn art(a: &Animation) -> UnitTypeArtRef {
	a.art().expect("an animation that steps has its art")
}

fn frame_count(cx: &UiCx<'_>, a: &Animation, kind: i32) -> i32 {
	cx.es.unit_type_arts[art(a)].frame_count(kind)
}

fn art_has(cx: &UiCx<'_>, a: &Animation, kind: i32) -> bool {
	cx.es.unit_type_arts[art(a)].has(kind as u32) as u8 != 0
}

fn frame_length_of(cx: &UiCx<'_>, a: &Animation, kind: i32) -> f64 {
	cx.es.unit_type_arts[art(a)].frame_length(kind)
}

/// The kinds whose sound plays once, not each time a frame of theirs
/// starts: an aircraft's flight (2), the workers' jobs (0xb, 0xd to 0x12),
/// a fortify and a death.
fn once(cx: &UiCx<'_>, a: &Animation, kind: i32) -> bool {
	if let Some(unit) = a.object.and_then(|o| o.handle::<Unit>()) {
		let t = civ3_game::state::scenario::unit_type(cx.gs, cx.gs.units[unit].r#type);
		if t.unit_class == civ3_game::biq::unit_type::UnitType::air && kind == 2 {
			return true;
		}
	}
	matches!(kind, 0xd | 0xe | 0xf | 0xb | 0x11 | 0x10 | 0x12 | 7 | 6)
}

/// A kind's sound of the animation (its 0x138), which plays each frame
/// where its flags (0x44) have 0x20: its slot 0x130 with the next frame.
fn frame_sound(cx: &mut UiCx<'_>, a: &Animation, frame: i32) {
	if let Some(sound) = a.sounds[a.kind as u32 as usize] {
		if cx.es.sounds[sound].proxy().flags & 0x20 != 0 {
			Sound::set_external_position(cx.es, sound, frame.wrapping_add(1) as u32);
		}
	}
}

/// Animation::play(kind, direction) (0x004026a0): the kind started in the
/// direction, unless the one it plays may not be cut short yet (an attack
/// but for another attack, a fortify but for 0 or itself, an idle or a
/// fidget but for 1, while it has frames left and is not moving, flying or
/// dying); an idle unit whose wait has run out fidgets instead (8) and
/// draws its next wait. The old kind's sound stops where the kind changes
/// or plays once; a kind held at its last frame stays there; and the new
/// kind's sound starts (where its art has the kind, else the idle one
/// plays), but for a fidget of a unit that is not the current one. 0.
fn play(cx: &mut UiCx<'_>, a: &mut Animation, kind: i32, direction: u32) -> u32 {
	let count = frame_count(cx, a, a.kind);
	if a.frame < count {
		let k = a.kind;
		let cut = (k == 3 && kind != 4 && kind != 5)
			|| (k == 7 && kind != 0 && kind != k)
			|| a.moving != 0
			|| k == 2
			|| kind == 6;
		if !cut {
			if k != 1 && k != 8 {
				return 0;
			}
			if kind == 1 {
				return 0;
			}
		}
	}
	let old = a.kind;
	if old == 1 && kind == 0 && f64::from(a.idle_countdown.get()) < 0.0 {
		let r = cx.es.rand.rand() as i32;
		a.idle_countdown = F32::new((f64::from(r % 1000) * f64::from(0.1f32) + 90.0) as f32);
		let last = a.last_direction as u32;
		play(cx, a, 8, last);
		return 0;
	}
	a.restarted = u8::from(kind != 1 && kind == old);
	if (a.restarted != 0 && once(cx, a, old)) || kind != old {
		if let Some(sound) = a.sounds[old as u32 as usize] {
			Sound::stop(cx.es, sound);
		}
	}
	if a.kind == 6 {
		a.unknown_184 = 0;
	}
	if a.kind == 7 && kind != 0 {
		a.holds_last_frame = 0;
	}
	if a.holds_last_frame != 0 {
		if old != 7 && old != 6 && old != 0xc {
			a.holds_last_frame = 0;
		}
		if a.holds_last_frame != 0 && a.frame >= frame_count(cx, a, a.kind) {
			a.frame = frame_count(cx, a, a.kind) - 1;
			return 0;
		}
	}
	a.playing_direction = direction as i32;
	a.kind = if art_has(cx, a, kind) {
		kind
	} else {
		Animation::idle
	};
	a.started = 1;
	a.queued_kind = 0;
	let screen = cx.ui.main_screen.id;
	let current = cx
		.ui
		.windows
		.part::<MainScreen>(screen)
		.current_unit_holder
		.current_unit;
	let holder = a.object.and_then(|o| o.handle::<Unit>());
	let quiet = (a.restarted != 0 && once(cx, a, a.kind))
		|| (a.object.is_some() && current != holder && a.kind == 8);
	if !quiet {
		match a.sounds[a.kind as u32 as usize] {
			Some(sound) => {
				if Sound::is_playing(cx.es, sound) == 0 {
					Sound::play(cx.es, sound);
				}
			}
			None => {
				let kind = a.kind as u32;
				a.sound_id = UnitTypeArt::play_sound(cx, art(a), kind) as i32;
			}
		}
		a.restarted = 0;
	}
	a.frame = 0;
	a.frame_time = F32::new(0.0);
	0
}

/// The step of a move (0x00402990): the queued kind started (or, where
/// none is, the rest kind but for an attack, a death or a capture's), then
/// the move's seconds added on each axis it moves on; where it has some
/// distance left, it arrives where each axis's seconds cover the distance
/// at its art's pace, else it moves by the share of the distance its
/// seconds cover. Then its frames play for the seconds left, each one's
/// sound, and its kind starts again at its last frame. 0.
fn step_move(cx: &mut UiCx<'_>, a: &mut Animation) -> u32 {
	let queued = a.queued_kind;
	if a.kind != queued && queued != 0 {
		let direction = a.playing_direction as u32;
		play(cx, a, queued, direction);
	} else {
		let (rest, k) = (a.rest_kind, a.kind);
		if k != rest && k != 3 && k != 4 && k != 5 && k != 6 && k != 9 {
			let direction = a.playing_direction as u32;
			play(cx, a, rest, direction);
		}
	}
	let (to_x, to_y) = (a.to_x, a.to_y);
	let dx = (to_x as u32).wrapping_sub(a.x as u32) as i32;
	let dy = (to_y as u32).wrapping_sub(a.y as u32) as i32;
	let dy2 = (dy as u32).wrapping_mul(2) as i32;
	let distance = f64::from(
		(dy2 as u32)
			.wrapping_mul(dy2 as u32)
			.wrapping_add((dx as u32).wrapping_mul(dx as u32)) as i32,
	)
	.sqrt();
	let pending = f64::from(a.pending.get());
	if dx != 0 {
		a.move_x = F32::new((pending + f64::from(a.move_x.get())) as f32);
	}
	if dy2 != 0 {
		a.move_y = F32::new((pending + f64::from(a.move_y.get())) as f32);
	}
	let fast_speed = cx.es.unit_type_arts[art(a)].fast_speed;
	let rate = f64::from(fast_speed) * f64::from(a.speed.get());
	let duration = distance / rate;
	// fcom sets C0|C3 for <= or unordered (NaN, as a Fast Speed of 0
	// gives), skipping the move.
	if duration > 0.0 {
		let mut partial = false;
		// test ah, 0x41; jp: true for > or unordered (NaN).
		if dx != 0 {
			partial = !(duration <= f64::from(a.move_x.get()));
		}
		if !partial && dy2 != 0 {
			partial = !(duration <= f64::from(a.move_y.get()));
		}
		if partial {
			let inv = f64::from(*civ3_base::literals::source::float_1.get()) / duration;
			let ix = ftol((inv * f64::from(a.move_x.get())) * f64::from(dx));
			let iy = ftol((inv * f64::from(a.move_y.get())) * f64::from(dy));
			if ix != 0 {
				a.move_x = F32::new(0.0);
				a.x = (a.x as u32).wrapping_add(ix as u32) as i32;
			}
			if iy != 0 {
				a.move_y = F32::new(0.0);
				a.y = (a.y as u32).wrapping_add(iy as u32) as i32;
			}
		} else {
			let left = (f64::from(a.pending.get()) - duration) as f32;
			a.x = to_x;
			a.y = to_y;
			a.pending = F32::new(left);
		}
	}
	a.frame_length = F32::new((frame_length_of(cx, a, a.kind) / f64::from(a.speed.get())) as f32);
	let count = frame_count(cx, a, a.kind);
	let more = |a: &Animation| {
		f64::from(a.frame_time.get()) + f64::from(a.pending.get()) > f64::from(a.frame_length.get())
	};
	while more(a) {
		let needed = f64::from(a.frame_length.get()) - f64::from(a.frame_time.get());
		a.frame_time = F32::new(0.0);
		a.frame = a.frame.wrapping_add(1);
		a.pending = F32::new((f64::from(a.pending.get()) - needed) as f32);
		let k = a.kind;
		let sound = a.sounds[k as u32 as usize];
		match sound {
			Some(sound) if cx.es.sounds[sound].proxy().flags & 0x20 != 0 => {
				Sound::set_external_position(cx.es, sound, a.frame.wrapping_add(1) as u32);
			}
			_ => {
				if !once(cx, a, k) {
					let art_sound = cx.es.unit_type_arts[art(a)].sounds.items()[k as u32 as usize];
					if let Some(art_sound) = art_sound {
						if Sound::is_playing(cx.es, art_sound) == 0 {
							let kind = a.kind as u32;
							a.sound_id = UnitTypeArt::play_sound(cx, art(a), kind) as i32;
						}
					}
				}
			}
		}
		if a.frame == count {
			let (kind, direction) = (a.kind, a.playing_direction as u32);
			play(cx, a, kind, direction);
		}
	}
	let ft = (f64::from(a.frame_time.get()) + f64::from(a.pending.get())) as f32;
	a.pending = F32::new(0.0);
	a.frame_time = F32::new(ft);
	0
}

/// The step of a kind played in place (0x00402c80): its frame's seconds
/// played, the next frame where they are over (its sound), then the kind
/// that comes next: the queued one, or at its end the idle one or the next
/// of the kinds' table (unit_art_actions, where the art has it; a fortify
/// and a capture's 0xc go back to idle). 0.
fn step_still(cx: &mut UiCx<'_>, a: &mut Animation) -> u32 {
	let fl = frame_length_of(cx, a, a.kind) as f32;
	let total = f64::from(a.pending.get()) + f64::from(a.frame_time.get());
	a.frame_length = F32::new(fl);
	// fcom sets C0|C3 for <= or unordered (NaN).
	if !(total > f64::from(fl)) {
		a.frame_time = F32::new(total as f32);
		a.pending = F32::new(0.0);
	} else {
		if a.kind != 0 {
			let rem = (f64::from(fl) - f64::from(a.frame_time.get())) as f32;
			a.frame_time = F32::new(0.0);
			a.frame_length = F32::new(rem);
		}
		let pend = (f64::from(a.pending.get()) - f64::from(a.frame_length.get())) as f32;
		a.frame = a.frame.wrapping_add(1);
		a.pending = F32::new(pend);
		let frame = a.frame;
		frame_sound(cx, a, frame);
	}
	let last = a.last_kind;
	let last_direction = a.last_direction as u32;
	if a.next_kind == 0 && last != 7 && last != 0xc {
		if a.queued_kind != 0 {
			let queued = a.queued_kind;
			play(cx, a, queued, last_direction);
			return 0;
		}
		if a.frame >= frame_count(cx, a, a.kind) {
			play(cx, a, 0, last_direction);
		}
		return 0;
	}
	if a.queued_kind != 0 {
		let queued = a.queued_kind;
		play(cx, a, queued, last_direction);
		return 0;
	}
	if a.frame < frame_count(cx, a, a.kind) {
		return 0;
	}
	if a.last_kind == 7 || a.last_kind == 0xc {
		play(cx, a, 0, last_direction);
		return 0;
	}
	let (next, next_direction) = (a.next_kind, a.next_direction as u32);
	if art_has(cx, a, next) {
		play(cx, a, next, next_direction);
	} else {
		let last = a.last_kind;
		play(cx, a, last, next_direction);
	}
	0
}

/// The step of a turn (0x00403330): its frame's seconds played, the next
/// frame where they are over (its sound), and it faces its direction.
fn step_turn(cx: &mut UiCx<'_>, a: &mut Animation) {
	let fl = frame_length_of(cx, a, a.kind) as f32;
	a.frame_length = F32::new(fl);
	let total = f64::from(a.pending.get()) + f64::from(a.frame_time.get());
	// fcom sets C0|C3 for <= or unordered (NaN).
	if !(total > f64::from(fl)) {
		a.pending = F32::new(0.0);
		a.frame_time = F32::new(total as f32);
		a.playing_direction = a.direction;
		return;
	}
	let rem = (f64::from(fl) - f64::from(a.frame_time.get())) as f32;
	a.frame_time = F32::new(0.0);
	a.frame = a.frame.wrapping_add(1);
	a.frame_length = F32::new(rem);
	a.pending = F32::new((f64::from(a.pending.get()) - f64::from(a.frame_length.get())) as f32);
	let frame = a.frame;
	frame_sound(cx, a, frame);
	a.playing_direction = a.direction;
}

/// The step's run (0x00402e40): while seconds are left, the kind and the
/// direction it plays noted with those the kinds' tables give after them,
/// and a turn where it does not face its direction, a move where it is not
/// where it goes, else a kind in place (held at its last frame for a
/// fortify, a death and a capture's 0xc); a move's end stops it, starting
/// its queued kind (where it does not animate on). 0.
fn run(cx: &mut UiCx<'_>, a: &mut Animation) -> u32 {
	// test ah, 0x44; jp: true for != 0.0 (a NaN included).
	let left = |a: &Animation| f64::from(a.pending.get()) != 0.0;
	if !left(a) {
		return 0;
	}
	loop {
		let (kind, direction) = (a.kind, a.playing_direction);
		let index = (kind as u32).wrapping_mul(9).wrapping_add(direction as u32) as usize;
		let note = |cx: &UiCx<'_>, a: &mut Animation| {
			a.last_kind = kind;
			a.last_direction = direction;
			a.next_kind = cx.es.unit_art_actions[index];
			a.next_direction = cx.es.unit_art_directions[index];
		};
		note(cx, a);
		if direction != a.direction {
			step_turn(cx, a);
		} else if a.x == a.to_x && a.y == a.to_y {
			if a.moving != 0 {
				a.move_x = F32::new(0.0);
				a.move_y = F32::new(0.0);
				if a.unknown_186 == 0 {
					let (queued, playing) = (a.queued_kind, a.playing_direction as u32);
					play(cx, a, queued, playing);
				}
				a.moving = 0;
				return 0;
			}
			note(cx, a);
			if kind == 7 || kind == 6 || kind == 0xc {
				a.holds_last_frame = 1;
			}
			step_still(cx, a);
		} else {
			a.moving = 1;
			step_move(cx, a);
		}
		if !left(a) {
			break;
		}
	}
	0
}

/// The interface's steps of the engine's animation, as associated
/// functions of its type that take its place.
pub trait AnimationStep {
	/// Animation::play(kind, direction) (0x004026a0).
	fn play(cx: &mut UiCx<'_>, at: AnimationAt, kind: i32, direction: u32) -> u32;
	/// Its update (its vtable's slot 4) by `seconds_bits`, a float's bits:
	/// where its art has its kind, its idle wait shortened and its seconds
	/// run; else the kind's name and "animation doesn't exist" told the
	/// debugger, and it plays its queued kind where its art has that, else
	/// the idle one. 0.
	fn update(cx: &mut UiCx<'_>, at: AnimationAt, seconds_bits: u32) -> u32;
	/// Animation::decode_frame(direction, frame) (0x00402620): its first
	/// player attached to its art's FLC of its kind (to the idle one,
	/// telling the debugger, where that fails) and its frame decoded, of
	/// the direction (its own where 0) and the frame (its own where -1) by
	/// the directions' row of unit_art_mirror: whether the decode found a
	/// frame (the original returns its sprite).
	fn decode_frame(cx: &mut UiCx<'_>, at: AnimationAt, direction: u32, frame: i32) -> bool;
	/// Animation::draw_extra(surface, x, y, half) (0x00403120).
	fn draw_extra(
		cx: &mut UiCx<'_>,
		at: AnimationAt,
		surface: SurfaceAt,
		left: i32,
		top: i32,
		scale: u8,
	);
}

impl AnimationStep for Animation {
	fn play(cx: &mut UiCx<'_>, at: AnimationAt, kind: i32, direction: u32) -> u32 {
		with(cx, at, |cx, a| play(cx, a, kind, direction))
	}

	fn update(cx: &mut UiCx<'_>, at: AnimationAt, seconds_bits: u32) -> u32 {
		with(cx, at, |cx, a| {
			a.unknown_124 = 0;
			if art_has(cx, a, a.kind) {
				let seconds = f64::from(f32::from_bits(seconds_bits));
				let countdown = (f64::from(a.idle_countdown.get()) - seconds) as f32;
				a.set_pending_bits(seconds_bits);
				a.idle_countdown = F32::new(countdown);
				run(cx, a);
				return 0;
			}
			let name = cx.es.animation_kind_names[a.kind as u32 as usize].get();
			civ3_core::process::debug_output(name);
			civ3_core::process::debug_output(source_literals::str_animation_missing.get());
			a.kind = if art_has(cx, a, a.queued_kind) {
				a.queued_kind
			} else {
				Animation::idle
			};
			0
		})
	}

	fn decode_frame(
		cx: &mut UiCx<'_>,
		at: AnimationAt,
		requested_direction: u32,
		requested_frame: i32,
	) -> bool {
		with(cx, at, |cx, a| {
			let direction = if requested_direction != 0 {
				requested_direction
			} else {
				a.playing_direction as u32
			};
			let frame = if requested_frame == -1 {
				a.frame as u32
			} else {
				requested_frame as u32
			};
			let art = art(a);
			let flc = cx.es.unit_type_arts[art].flcs.items()[a.kind as u32 as usize];
			if a.player.attach(cx.es, flc, 0) != 0 {
				let idle = cx.es.unit_type_arts[art].flcs.items()[1];
				a.player.attach(cx.es, idle, 0);
				civ3_core::process::debug_output(source_literals::str_draw_init_failed.get());
			}
			let mirrored = cx.es.unit_art_mirror[direction.wrapping_sub(1) as usize];
			a.player.decode(cx.es, mirrored, frame, None)
		})
	}

	// An animation that holds its art drawn on `surface` at its place less
	// (left, top), halved where the map is zoomed out and `scale` asks: with
	// an art of version 0 its second player's frame shaded with the dimmed
	// colours, then its first's; else its first's blended with the
	// explosions' shade tables, at a quarter of its size zoomed out, and
	// onto the main screen where `scale` asks.
	fn draw_extra(
		cx: &mut UiCx<'_>,
		at: AnimationAt,
		surface: SurfaceAt,
		left: i32,
		top: i32,
		scale: u8,
	) {
		with(cx, at, |cx, a| {
			if a.holds_art == 0 {
				return;
			}
			let half = scale != 0;
			let zoomed = cx.gs.scenario.map_zoomed != 0;
			let (mut x, mut y) = (a.x, a.y);
			if zoomed && half {
				x /= 2;
				y /= 2;
			}
			let x = (x as u32).wrapping_sub(left as u32) as i32;
			let y = (y as u32).wrapping_sub(top as u32) as i32;
			if cx.es.unit_type_arts[art(a)].version == 0 {
				let shade = cx.es.resource_shade.clone().unwrap_or_default();
				if let Some(shadow) = a.player2.loaded_sprite() {
					let (h2, w2) = (shadow.height, shadow.width);
					cx.with_surface(surface, |calls, s| {
						let es = civ3_engine::pcx::SurfaceOwner::es(calls);
						shadow.draw_shaded(
							es,
							Some(s),
							(x - (w2 >> 1)) as u32,
							(y - (h2 >> 1)) as u32,
							&shade,
							None,
						)
					});
				}
				if let Some(sprite) = a.player.loaded_sprite() {
					let (h, w) = (sprite.height, sprite.width);
					crate::art_loader::draw_held(
						cx,
						sprite,
						surface,
						(x - (w >> 1)) as u32,
						(y - (h >> 1)) as u32,
						None,
					);
				}
				return;
			}
			let shades = cx.gs.scenario.explosion_palette.clone().unwrap_or_default();
			let screen = cx.ui.main_screen.id;
			let under = if half {
				SurfaceAt::Form(screen)
			} else {
				surface
			};
			let Some(sprite) = a.player.loaded_sprite() else {
				return;
			};
			let (h, w) = (sprite.height, sprite.width);
			let mut draw = |calls: &mut crate::state::EngineCalls<'_>,
			                under: &civ3_engine::pcx::Surface,
			                onto: &civ3_engine::pcx::Surface| {
				let es = civ3_engine::pcx::SurfaceOwner::es(calls);
				if !zoomed {
					sprite.draw_blended(
						es,
						Some(under),
						Some(onto),
						(x - (w >> 1)) as u32,
						(y - (h >> 1)) as u32,
						&shades,
						None,
					)
				} else {
					sprite.draw_blended_scaled(
						es,
						Some(under),
						Some(onto),
						(x - (w >> 2)) as u32,
						(y - (h >> 2)) as u32,
						1,
						1,
						2,
						&shades,
						None,
					)
				}
			};
			if under == surface {
				cx.with_surface(surface, |calls, s| {
					let copy = s.clone();
					draw(calls, &copy, s)
				});
			} else {
				cx.with_surfaces(under, surface, |calls, under, onto| {
					draw(calls, under, onto)
				});
			}
		})
	}
}

/// The interface's part of the unit type's art: its sound of a kind
/// played.
pub trait UnitTypeArtSound {
	/// A unit type's art's sound of `kind` played (0x00405930, its slot
	/// 0x1c), its pan and pitch [guess] stepped as it plays, which the play
	/// reads not (unit_art_sound_flip, unit_art_sound_pan,
	/// unit_art_sound_pitch). 0.
	fn play_sound(cx: &mut UiCx<'_>, art: UnitTypeArtRef, kind: u32) -> u32;
}

impl UnitTypeArtSound for UnitTypeArt {
	fn play_sound(cx: &mut UiCx<'_>, art: UnitTypeArtRef, kind: u32) -> u32 {
		let Some(sound) = cx.es.unit_type_arts[art].sounds.items()[kind as usize] else {
			return 0;
		};
		let mut v = cx.ui.unit_art_sound_pan;
		if cx.ui.unit_art_sound_flip != 0 {
			v = 0u32.wrapping_sub(v as u32) as i32;
			cx.ui.unit_art_sound_flip = 0;
		} else {
			cx.ui.unit_art_sound_flip = 1;
		}
		cx.ui.unit_art_sound_pan = if v > 0x44c { 0 } else { v + 0x7d };
		let p = cx.ui.unit_art_sound_pitch;
		cx.ui.unit_art_sound_pitch = if p > 0x78 { 0x4d } else { p + 0x1e };
		Sound::play(cx.es, sound);
		0
	}
}
