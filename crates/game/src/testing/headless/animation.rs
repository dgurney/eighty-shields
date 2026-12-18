//! The steps of the units' animations that the main screen's animator runs
//! each frame (UnitArt::step_animations and Animation::advance_time, the
//! interface's `civ3_ui::engine::graphics::{unit_art, animation_step}`),
//! which decide how many frames a unit's animation plays and so how long the
//! animator's plays take on the clock: each kind's frames by its art's frame
//! lengths, a move toward its target at its art's pace, a turn to its
//! direction, and the kind that comes next. Their sounds and their drawing
//! are the interface's own and are left out: with the rule tests' NoSound no
//! sound plays, and a kind's start then keeps no sound's id.

use civ3_base::F32;
use civ3_base::x86::ftol;
use civ3_engine::animation::{Animation, UnitTypeArt};
use civ3_engine::state::EngineState;

use crate::biq::unit_type::UnitPrototype;
use crate::state::{GameState, scenario};
use crate::unit::UnitRef;

/// unit_art::init_tables' tables, by action (19) and direction (9): the
/// action whose animation it plays (none but those listed), and the
/// direction it is drawn facing (its own).
fn next_action(kind: i32) -> i32 {
	match kind {
		2 => 2,
		3 => 4,
		4 => 5,
		5 => 3,
		13 => 0xd,
		14 => 0xe,
		15 => 0xf,
		16 => 0x10,
		17 => 0x11,
		11 => 0xb,
		18 => 0x12,
		_ => 0,
	}
}

fn art<'a>(es: &'a EngineState, animation: &Animation) -> &'a UnitTypeArt {
	&es.unit_type_arts[animation
		.info
		.expect("an animation that steps holds its art")]
}

fn frame_count(es: &EngineState, animation: &Animation, kind: i32) -> i32 {
	art(es, animation).anim_length(kind)
}

fn art_has(es: &EngineState, animation: &Animation, kind: i32) -> bool {
	art(es, animation).anim_exists(kind as u32) != 0
}

/// The kinds whose sound plays once: an aircraft's flight (2), the workers'
/// jobs, a fortify and a death.
fn is_non_repeatable_sound(gs: &GameState, unit: UnitRef, kind: i32) -> bool {
	let t = scenario::unit_type(gs, gs.units[unit].r#type);
	if t.unit_class == UnitPrototype::AIR && kind == 2 {
		return true;
	}
	matches!(kind, 0xd | 0xe | 0xf | 0xb | 0x11 | 0x10 | 0x12 | 7 | 6)
}

/// The unit's animation and the engine's state, with the screen's selected
/// unit, which a fidget's start asks.
pub struct Step<'a> {
	pub gs: &'a mut GameState,
	pub es: &'a mut EngineState,
	pub u: UnitRef,
	pub current_unit: Option<UnitRef>,
}

impl Step<'_> {
	fn a(&mut self) -> &mut Animation {
		&mut self.gs.units[self.u].animation
	}

	/// Animation::set_animation (0x004026a0): the kind started in the direction,
	/// unless the one it plays may not be cut short yet; an idle unit whose
	/// wait has run out fidgets instead (8) and draws its next wait.
	fn set_animation(&mut self, kind: i32, direction: i32) {
		let es = &*self.es;
		let animation = &self.gs.units[self.u].animation;
		let count = frame_count(es, animation, animation.status.current_animation);
		if animation.frame < count {
			let k = animation.status.current_animation;
			let cut = (k == 3 && !matches!(kind, 4 | 5))
				|| (k == 7 && kind != 0 && kind != k)
				|| animation.moving != 0
				|| k == 2
				|| kind == 6;
			if !cut && (!matches!(k, 1 | 8) || kind == 1) {
				return;
			}
		}
		let old = animation.status.current_animation;
		if old == Animation::IDLE && kind == 0 && f64::from(animation.fidget_countdown.get()) < 0.0
		{
			let r = self.es.rand.rand() as i32;
			let last_direction = self.a().last_direction;
			self.a().fidget_countdown =
				F32::new((f64::from(r % 1000) * f64::from(0.1f32) + 90.0) as f32);
			self.set_animation(Animation::FIDGET, last_direction);
			return;
		}
		let animation = &mut self.gs.units[self.u].animation;
		animation.restarted = u8::from(kind != 1 && kind == old);
		if animation.status.current_animation == 6 {
			animation.visible = 0;
		}
		if animation.status.current_animation == 7 && kind != 0 {
			animation.holds_last_frame = 0;
		}
		if animation.holds_last_frame != 0 {
			if !matches!(old, 6 | 7 | 0xc) {
				animation.holds_last_frame = 0;
			}
			let count = frame_count(self.es, animation, animation.status.current_animation);
			if animation.holds_last_frame != 0 && animation.frame >= count {
				animation.frame = count - 1;
				return;
			}
		}
		animation.status.current_direction = direction;
		animation.status.current_animation = if art_has(self.es, animation, kind) {
			kind
		} else {
			Animation::IDLE
		};
		animation.started = 1;
		animation.status.set_required_animation(0);
		let (restarted, new_kind) = (animation.restarted != 0, animation.status.current_animation);
		let fidget_unseen = Some(self.u) != self.current_unit && new_kind == 8;
		let quiet =
			(restarted && is_non_repeatable_sound(self.gs, self.u, new_kind)) || fidget_unseen;
		let a = self.a();
		if !quiet {
			// Its kind's sound, or the art's played (play_sound, whose 0 is
			// kept): no sound is loaded without the game's sound.
			if a.sounds[new_kind as usize].is_none() {
				a.sound_result = 0;
			}
			a.restarted = 0;
		}
		a.frame = 0;
		a.frame_time = F32::new(0.0);
	}

	/// The step of a move (0x00402990): the queued kind started (or the rest
	/// kind), then the move's seconds on each axis it moves on, and the
	/// kind's frames for the seconds left.
	fn animate_move(&mut self) {
		let animation = &self.gs.units[self.u].animation;
		let queued = animation.status.required_animation;
		if animation.status.current_animation != queued && queued != 0 {
			let d = animation.status.current_direction;
			self.set_animation(queued, d);
		} else {
			let (movement, k) = (
				animation.movement_animation,
				animation.status.current_animation,
			);
			if k != movement && !matches!(k, 3..=6 | 9) {
				let d = animation.status.current_direction;
				self.set_animation(movement, d);
			}
		}
		let fast_speed = art(self.es, &self.gs.units[self.u].animation).fast_speed;
		let a = self.a();
		let (to_x, to_y) = (a.status.requested_x, a.status.requested_y);
		let dx = (to_x as u32).wrapping_sub(a.status.current_x as u32) as i32;
		let dy = (to_y as u32).wrapping_sub(a.status.current_y as u32) as i32;
		let dy2 = (dy as u32).wrapping_mul(2) as i32;
		let squared = (dy2 as u32)
			.wrapping_mul(dy2 as u32)
			.wrapping_add((dx as u32).wrapping_mul(dx as u32)) as i32;
		let distance = f64::from(squared).sqrt();
		if dx != 0 {
			a.elapsed_x =
				F32::new((f64::from(a.pending.get()) + f64::from(a.elapsed_x.get())) as f32);
		}
		if dy2 != 0 {
			a.elapsed_y =
				F32::new((f64::from(a.pending.get()) + f64::from(a.elapsed_y.get())) as f32);
		}
		let rate = f64::from(fast_speed as f32) * f64::from(a.speed.get());
		let duration = distance / rate;
		if duration > 0.0 {
			// An unordered comparison leaves that axis in motion.
			let complete = |elapsed: F32| duration <= f64::from(elapsed.get());
			let partial =
				(dx != 0 && !complete(a.elapsed_x)) || (dy2 != 0 && !complete(a.elapsed_y));
			if partial {
				let inv = 1.0f64 / duration;
				let ix = ftol((inv * f64::from(a.elapsed_x.get())) * f64::from(dx));
				let iy = ftol((inv * f64::from(a.elapsed_y.get())) * f64::from(dy));
				if ix != 0 {
					a.elapsed_x = F32::new(0.0);
					a.status.current_x = (a.status.current_x as u32).wrapping_add(ix as u32) as i32;
				}
				if iy != 0 {
					a.elapsed_y = F32::new(0.0);
					a.status.current_y = (a.status.current_y as u32).wrapping_add(iy as u32) as i32;
				}
			} else {
				let left = (f64::from(a.pending.get()) - duration) as f32;
				a.status.current_x = to_x;
				a.status.current_y = to_y;
				a.pending = F32::new(left);
			}
		}
		let es = &*self.es;
		let animation = &self.gs.units[self.u].animation;
		let length = art(es, animation).anim_frame_time(animation.status.current_animation);
		let count = frame_count(es, animation, animation.status.current_animation);
		let animation = &mut self.gs.units[self.u].animation;
		animation.frame_length = F32::new((length / f64::from(animation.speed.get())) as f32);
		let more = |animation: &Animation| {
			f64::from(animation.frame_time.get()) + f64::from(animation.pending.get())
				> f64::from(animation.frame_length.get())
		};
		while more(&self.gs.units[self.u].animation) {
			let a = self.a();
			let needed = f64::from(a.frame_length.get()) - f64::from(a.frame_time.get());
			a.frame_time = F32::new(0.0);
			a.frame += 1;
			a.pending = F32::new((f64::from(a.pending.get()) - needed) as f32);
			if a.frame == count {
				let (k, d) = (a.status.current_animation, a.status.current_direction);
				self.set_animation(k, d);
			}
		}
		let a = self.a();
		let ft = (f64::from(a.frame_time.get()) + f64::from(a.pending.get())) as f32;
		a.pending = F32::new(0.0);
		a.frame_time = F32::new(ft);
	}

	/// The step of a kind played in place (0x00402c80): its frame's seconds
	/// played, the next frame where they are over, then the kind that comes
	/// next.
	fn animate_requested(&mut self) {
		let es = &*self.es;
		let animation = &self.gs.units[self.u].animation;
		let fl = art(es, animation).anim_frame_time(animation.status.current_animation) as f32;
		let animation = &mut self.gs.units[self.u].animation;
		let total = f64::from(animation.pending.get()) + f64::from(animation.frame_time.get());
		animation.frame_length = F32::new(fl);
		if total.partial_cmp(&f64::from(fl)) != Some(std::cmp::Ordering::Greater) {
			animation.frame_time = F32::new(total as f32);
			animation.pending = F32::new(0.0);
		} else {
			if animation.status.current_animation != 0 {
				let rem = (f64::from(fl) - f64::from(animation.frame_time.get())) as f32;
				animation.frame_time = F32::new(0.0);
				animation.frame_length = F32::new(rem);
			}
			let pend = (f64::from(animation.pending.get())
				- f64::from(animation.frame_length.get())) as f32;
			animation.frame += 1;
			animation.pending = F32::new(pend);
		}
		let animation = &self.gs.units[self.u].animation;
		let last = animation.last_kind;
		if animation.next_kind == 0 && !matches!(last, 7 | 0xc) {
			if animation.status.required_animation != 0 {
				let (q, d) = (
					animation.status.required_animation,
					animation.last_direction,
				);
				self.set_animation(q, d);
				return;
			}
			if animation.frame
				>= frame_count(self.es, animation, animation.status.current_animation)
			{
				let d = animation.last_direction;
				self.set_animation(0, d);
			}
			return;
		}
		if animation.status.required_animation != 0 {
			let (q, d) = (
				animation.status.required_animation,
				animation.last_direction,
			);
			self.set_animation(q, d);
			return;
		}
		if animation.frame < frame_count(self.es, animation, animation.status.current_animation) {
			return;
		}
		if matches!(animation.last_kind, 7 | 0xc) {
			let d = animation.last_direction;
			self.set_animation(0, d);
			return;
		}
		let (next, next_direction, last) = (
			animation.next_kind,
			animation.next_direction,
			animation.last_kind,
		);
		if art_has(self.es, animation, next) {
			self.set_animation(next, next_direction);
		} else {
			self.set_animation(last, next_direction);
		}
	}

	/// The step of a turn (0x00403330): its frame's seconds played, the next
	/// frame where they are over, and it faces its direction.
	fn turn(&mut self) {
		let es = &*self.es;
		let animation = &self.gs.units[self.u].animation;
		let fl = art(es, animation).anim_frame_time(animation.status.current_animation) as f32;
		let a = self.a();
		a.frame_length = F32::new(fl);
		let total = f64::from(a.pending.get()) + f64::from(a.frame_time.get());
		if total.partial_cmp(&f64::from(fl)) != Some(std::cmp::Ordering::Greater) {
			a.pending = F32::new(0.0);
			a.frame_time = F32::new(total as f32);
			a.status.current_direction = a.status.required_direction;
			return;
		}
		let rem = (f64::from(fl) - f64::from(a.frame_time.get())) as f32;
		a.frame_time = F32::new(0.0);
		a.frame += 1;
		a.frame_length = F32::new(rem);
		a.pending = F32::new((f64::from(a.pending.get()) - f64::from(a.frame_length.get())) as f32);
		a.status.current_direction = a.status.required_direction;
	}

	/// The step's run (0x00402e40): while seconds are left, a turn where it
	/// does not face its direction, a move where it is not where it goes,
	/// else a kind in place; a move's end stops it.
	fn animate(&mut self) {
		let left = |animation: &Animation| f64::from(animation.pending.get()) != 0.0;
		while left(&self.gs.units[self.u].animation) {
			let a = self.a();
			let (kind, direction) = (a.status.current_animation, a.status.current_direction);
			a.last_kind = kind;
			a.last_direction = direction;
			a.next_kind = next_action(kind);
			a.next_direction = direction;
			let turning = direction != a.status.required_direction;
			let arrived = a.status.current_x == a.status.requested_x
				&& a.status.current_y == a.status.requested_y;
			if turning {
				self.turn();
			} else if arrived {
				let a = self.a();
				if a.moving != 0 {
					a.elapsed_x = F32::new(0.0);
					a.elapsed_y = F32::new(0.0);
					if a.defer_required_animation == 0 {
						let (q, d) = (a.status.required_animation, a.status.current_direction);
						self.set_animation(q, d);
					}
					self.a().moving = 0;
					return;
				}
				if matches!(kind, 6 | 7 | 0xc) {
					a.holds_last_frame = 1;
				}
				self.animate_requested();
			} else {
				self.a().moving = 1;
				self.animate_move();
			}
		}
	}

	/// Animation::advance_time (its vtable's slot 4) by `seconds`: where its art
	/// has its kind, its idle wait shortened and its seconds run; else it
	/// plays its queued kind where its art has that, else the idle one.
	pub fn advance_time(&mut self, seconds: F32) {
		let es = &*self.es;
		let animation = &mut self.gs.units[self.u].animation;
		animation.unused_step_flag = 0;
		if art_has(es, animation, animation.status.current_animation) {
			let countdown =
				(f64::from(animation.fidget_countdown.get()) - f64::from(seconds.get())) as f32;
			animation.pending = seconds;
			animation.fidget_countdown = F32::new(countdown);
			self.animate();
			return;
		}
		animation.status.current_animation =
			if art_has(es, animation, animation.status.required_animation) {
				animation.status.required_animation
			} else {
				Animation::IDLE
			};
	}
}
