//! The leader's animated head's life, its animations' load, and its sway
//! by mood.
//!
//! The head is a member of its window (the diplomacy screen's, the player
//! setup screen's); its holder lends it to these functions, which take the
//! context beside it.

use civ3_base::x86::divide_error;
use civ3_engine::flc::{FlicAnim, FlicSprite};
use civ3_engine::pcx::Buffer;
use civ3_game::scenario::Scenario;
use civ3_game::state::{player, scenario};

use crate::art_loader::draw_held;
use crate::engine::form::SurfaceAt;
use crate::leader_art::CivHead;
use crate::state::UiCx;

/// The frame at `percent` (kept in 4 to 96) of `last`.
fn frame_at(last: i32, percent: i32) -> i32 {
	let percent = percent.clamp(4, 0x60);
	((last as u32).wrapping_mul(percent as u32) as i32) / 100
}

/// (0x004c8c00) The frame the head may rest at for `frame`: `frame`, but
/// the nearest outside for one in the stretches 5 to 15, 15 to 25, 75 to 85
/// and 95 to 105 [guess: where the expression changes].
fn rest_frame(frame: i32) -> i32 {
	if frame > 4 && frame < 0x10 {
		return if frame >= 10 { 0x10 } else { 4 };
	}
	if frame > 0xe && frame < 0x1a {
		return if frame >= 0x14 { 0x1a } else { 0xe };
	}
	if frame > 0x4a && frame < 0x56 {
		return if frame >= 0x50 { 0x56 } else { 0x4a };
	}
	if frame > 0x5e && frame < 0x6a {
		return if frame >= 0x64 { 0x6a } else { 0x5e };
	}
	frame
}

impl CivHead {
	/// The constructor (0x004c8050): its surface, animations and their
	/// players.
	pub fn construct(&mut self, cx: &mut UiCx<'_>) {
		self.vtable = CivHead::CLASS_VTABLE;
		self.surface = Buffer::new(cx);
		cx.es.flcs[self.forward.0] = FlicAnim::new();
		self.forward_player = FlicSprite::new();
		cx.es.flcs[self.backward.0] = FlicAnim::new();
		self.backward_player = FlicSprite::new();
	}

	/// The destructor (0x004c80f0): the players and animations, the
	/// backward ones first, then the surface.
	pub fn destruct(&mut self, cx: &mut UiCx<'_>) {
		self.vtable = CivHead::CLASS_VTABLE;
		self.backward_player.destruct(cx.es);
		FlicAnim::destruct(cx.es, self.backward.0);
		self.forward_player.destruct(cx.es);
		FlicAnim::destruct(cx.es, self.forward.0);
		self.surface.destruct(cx);
	}

	/// (0x004c8220) A leader's two animations opened and the head put at
	/// the middle frame, facing forward, both players showing it: `who` is
	/// a civilization if `is_civilization`, else a player, whose
	/// civilization and era pick the files; `era` other than -1 picks the
	/// era's files of the civilization `who`.
	pub fn init(&mut self, cx: &mut UiCx<'_>, who: i32, is_civilization: bool, era: i32) {
		let (forward_name, backward_name) = CivHead::civ_flics(cx, who, is_civilization, era);
		for (flc, name, forward) in [
			(self.forward.0, forward_name, true),
			(self.backward.0, backward_name, false),
		] {
			let path = Scenario::resolve(&mut cx.rules(), &name, true).to_vec();
			let flags = cx.es.flcs[flc].load_flags;
			FlicAnim::load(cx.es, flc, &path, flags, None, 1);
			let player = if forward {
				&mut self.forward_player
			} else {
				&mut self.backward_player
			};
			player.init(cx.es, Some(flc), 0);
		}
		let count = if cx.es.flcs[self.forward.0].data.is_some() {
			let header = FlicAnim::header_of(cx.es, self.forward.0);
			u32::from(header.frames_per_direction).wrapping_mul(u32::from(header.directions)) as i32
		} else {
			0
		};
		self.frame_count = count;
		self.pending_happy_percent = -1;
		let middle = count / 2;
		self.frame = middle;
		self.rest_around(rest_frame(middle), (count as u32).wrapping_sub(1) as i32);
		self.forward_shown = 1;
		self.reacting = 0;
		self.rests_remaining = -1;
		self.forward_player.seek_anim(cx.es, 0, middle as u32, None);
		let backward = (self.frame_count as u32)
			.wrapping_sub(self.frame as u32)
			.wrapping_sub(1);
		self.backward_player.seek_anim(cx.es, 0, backward, None);
	}

	/// (0x004c8470) The names of a leader's forward and backward
	/// animations, in the RACE record, by load's arguments.
	pub fn civ_flics(
		cx: &mut UiCx<'_>,
		who: i32,
		is_civilization: bool,
		era: i32,
	) -> (Vec<u8>, Vec<u8>) {
		let names = |cx: &UiCx<'_>, civilization: i32, of_era: i32| {
			let record = scenario::civilization(cx.gs, civilization);
			let at = of_era as u32 as usize;
			(
				record.forward_animations[at].view().to_vec(),
				record.reverse_animations[at].view().to_vec(),
			)
		};
		if era != -1 {
			names(cx, who, era)
		} else if is_civilization {
			names(cx, who, 0)
		} else {
			let leader = player(cx.gs, who as u32);
			let (race, of_era) = (leader.race, leader.era);
			names(cx, race, of_era)
		}
	}

	/// (0x004c8400) The head moved on by the time since `since` and drawn
	/// to `surface`; the time now, for the next call.
	pub fn animate_head(&mut self, cx: &mut UiCx<'_>, since: u32, surface: SurfaceAt) -> u32 {
		let now = civ3_core::timer::milliseconds();
		self.inc_time(cx, now.wrapping_sub(since) as i32);
		let palette = cx.ui.window_palette;
		let player = if self.forward_shown != 0 {
			&mut self.forward_player
		} else {
			&mut self.backward_player
		};
		draw_held(cx, &mut player.sprite, surface, 0, 0, palette);
		now
	}

	/// (0x004c8590) The time since the last step forgotten.
	pub fn reset(&mut self) {
		self.elapsed_ms = 0;
	}

	/// (0x004c85a0) `ms` more passed: once more than a step's time has
	/// (100, or 50 while the target is over 10 frames away), a step. A head
	/// at its target first counts down a reaction's hold and goes back to
	/// the pending mood, then picks a new target by a random draw: from an
	/// end of its sway to around the middle, else to either end. Then the
	/// frame moves one towards the target and its side's player decodes it.
	pub fn inc_time(&mut self, cx: &mut UiCx<'_>, ms: i32) {
		self.elapsed_ms = self.elapsed_ms.wrapping_add(ms as u32);
		let away = (self.target_frame as u32).wrapping_sub(self.frame as u32) as i32;
		// The original's absolute value, which leaves INT_MIN as it is.
		let distance = away.wrapping_abs();
		if self.elapsed_ms <= if distance <= 10 { 100 } else { 50 } {
			return;
		}
		if self.frame == self.target_frame {
			if self.reacting != 0 {
				self.reacting = 0;
				self.rests_remaining = 4;
			} else if self.rests_remaining > 0 {
				self.rests_remaining -= 1;
			} else if self.rests_remaining == 0 {
				if self.pending_happy_percent >= 0 {
					let last = (self.frame_count as u32).wrapping_sub(1) as i32;
					self.target_frame = rest_frame(frame_at(
						last,
						100u32.wrapping_sub(self.pending_happy_percent as u32) as i32,
					));
					self.pending_happy_percent = -1;
					self.set_low((self.target_frame as u32).wrapping_sub(5) as i32);
					self.set_high((self.target_frame as u32).wrapping_add(5) as i32);
				}
				self.rests_remaining = -1;
			}
			// A random 16-bit offset within the sway's range.
			let draw = |cx: &mut UiCx<'_>, high: i32, low: i32| -> u32 {
				let span = (high as u32).wrapping_sub(low as u32).wrapping_add(1) & 0xffff;
				if span == 0 {
					return 0;
				}
				((cx.es.rand.rand() as i32 % span as i32) as u32) & 0xffff
			};
			let half =
				((self.high_frame as u32).wrapping_sub(self.low_frame as u32) as i32 / 2) as u32;
			if self.target_frame == self.high_frame {
				let r = draw(cx, self.high_frame, self.low_frame);
				self.target_frame = r.wrapping_sub(half).wrapping_add(self.low_frame as u32) as i32;
			} else if self.target_frame == self.low_frame {
				let r = draw(cx, self.high_frame, self.low_frame);
				self.target_frame = r.wrapping_add(self.low_frame as u32).wrapping_add(half) as i32;
			} else {
				self.target_frame = if cx.es.rand.rand() & 1 != 0 {
					self.low_frame
				} else {
					self.high_frame
				};
			}
		}
		if self.frame < self.target_frame {
			self.forward_shown = 1;
			self.frame = (self.frame as u32).wrapping_add(1) as i32;
		} else if self.frame > self.target_frame {
			self.forward_shown = 0;
			self.frame = (self.frame as u32).wrapping_sub(1) as i32;
		}
		let last = (self.frame_count as u32).wrapping_sub(1) as i32;
		let within = |frame: i32| -> i32 {
			if last < 0 || frame < 0 {
				return 0;
			}
			frame.min(last)
		};
		if self.forward_shown != 0 {
			let frame = within(self.frame) as u32;
			self.forward_player.seek_anim(cx.es, 0, frame, None);
		} else {
			let back = (self.frame_count as u32)
				.wrapping_sub(self.frame as u32)
				.wrapping_sub(1) as i32;
			let frame = within(back) as u32;
			self.backward_player.seek_anim(cx.es, 0, frame, None);
		}
		self.elapsed_ms = 0;
	}

	/// (0x004c8880) The head's mood, 0 to 100: its target is the frame as
	/// far from the last as the mood is from 0 (kept 4% from either end),
	/// and it sways up to 5 frames around it.
	pub fn set_happy_percent(&mut self, happy_percent: i32) {
		let last = (self.frame_count as u32).wrapping_sub(1) as i32;
		let frame = rest_frame(frame_at(
			last,
			100u32.wrapping_sub(happy_percent as u32) as i32,
		));
		self.pending_happy_percent = -1;
		self.rest_around(frame, last);
	}

	/// (0x004c8980) Both animations closed.
	pub fn unload_flics(&mut self, cx: &mut UiCx<'_>) {
		FlicAnim::close(cx.es, self.forward.0);
		FlicAnim::close(cx.es, self.backward.0);
	}

	/// (0x004c89a0) A reaction, unless one is under way: the target moved a
	/// tenth of the animation towards its start, to go back to where it was
	/// after four rests.
	pub fn quick_smile(&mut self) {
		self.react(-10, "civ_head_quick_smile");
	}

	/// (0x004c8ad0) The same towards its end.
	pub fn quick_frown(&mut self) {
		self.react(10, "civ_head_quick_frown");
	}

	/// (0x004c8d10) The sway's low end, not below 0, moving the high one
	/// where they would cross.
	pub fn set_low(&mut self, frame: i32) {
		self.low_frame = frame.max(0);
		if self.high_frame < self.low_frame {
			self.high_frame = self.low_frame;
		}
	}

	/// (0x004c8d40) The high end, not past the last frame.
	pub fn set_high(&mut self, frame: i32) {
		let last = (self.frame_count as u32).wrapping_sub(1) as i32;
		self.high_frame = last.min(frame);
		if self.low_frame > self.high_frame {
			self.low_frame = self.high_frame;
		}
	}

	/// The target frame and the idle sway's bounds (5 frames either way,
	/// kept in 0 to `last`).
	fn rest_around(&mut self, frame: i32, last: i32) {
		self.target_frame = frame;
		let below = (frame as u32).wrapping_sub(5) as i32;
		let above = (frame as u32).wrapping_add(5) as i32;
		self.low_frame = below.max(0);
		self.high_frame = last.min(above);
		if self.low_frame > self.high_frame {
			self.low_frame = self.high_frame;
		}
	}

	/// The target moved by `by` percent, the mood now kept to go back to
	/// after the hold.
	fn react(&mut self, by: i32, function: &str) {
		if self.reacting != 0 {
			return;
		}
		let last = (self.frame_count as u32).wrapping_sub(1) as i32;
		let scaled = (self.target_frame as u32).wrapping_mul(100) as i32;
		if last == 0 || (scaled == i32::MIN && last == -1) {
			divide_error(function);
		}
		let percent = scaled / last;
		self.pending_happy_percent = -1;
		let frame = rest_frame(frame_at(
			last,
			(percent as u32).wrapping_add(by as u32) as i32,
		));
		self.rest_around(frame, last);
		self.pending_happy_percent = 100u32.wrapping_sub(percent as u32) as i32;
		self.reacting = 1;
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn frames_and_rests() {
		assert_eq!(frame_at(100, 0), 4);
		assert_eq!(frame_at(100, 50), 50);
		assert_eq!(frame_at(100, 200), 96);
		assert_eq!(rest_frame(7), 4);
		assert_eq!(rest_frame(12), 0x10);
		assert_eq!(rest_frame(0x50), 0x56);
		assert_eq!(rest_frame(50), 50);
	}
}
