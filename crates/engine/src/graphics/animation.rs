//! The animations' small methods, and those of a unit type's art that they
//! ask. An effect's load is the rules', and a player's palette the
//! interface's.

use crate::animation::{Animation, AnimationStatus, UnitTypeArt, UnitTypeArtRef};
use crate::audio::{Ambience, Sound, SoundDevice, SoundDevicePlace, SoundProxy};
use crate::flc::FlicAnim;
use crate::state::EngineState;

impl Animation {
	/// Where it goes (0x00403a70): the requested pixel coordinates at
	/// (x, y), as Animation::set_current_xy puts x and y: 64 and 32 more.
	pub fn set_requested_xy(&mut self, x: i32, y: i32) {
		self.status.requested_x = (x as u32 + 0x40) as i32;
		self.status.requested_y = (y as u32 + 0x20) as i32;
	}

	/// Where it is drawn (0x00403a50).
	pub fn set_current_xy(&mut self, x: i32, y: i32) {
		self.status.current_x = (x as u32 + 0x40) as i32;
		self.status.current_y = (y as u32 + 0x20) as i32;
	}

	/// CGameObj::setRequestedXY() cancels movement by targeting the current position.
	pub fn reset_requested_xy(&mut self) {
		self.status.requested_x = self.status.current_x;
		self.status.requested_y = self.status.current_y;
	}

	/// Its art `info` (0x00403000), its first player attached to the art's
	/// idle FLC (kind 1). 0.
	pub fn link(&mut self, es: &mut EngineState, info: Option<UnitTypeArtRef>) {
		self.unused_link_word = 0;
		self.info = info;
		let art = info.expect("an animation's art is given");
		let idle = es.unit_type_arts[art].flcs.items()[Animation::IDLE as usize];
		self.player.init(es, idle, 0);
	}

	/// Its owner's race (0x00403030).
	pub fn set_team_number(&mut self, team_number: i32) {
		self.team_number = team_number;
	}

	/// Its art's ShowLaunch, a flag in AL; the original puts the art's
	/// address in the rest of EAX, which its callers do not read
	/// (0x004033f0 to 0x00403430).
	pub fn show_launch_animation(&self, es: &EngineState) -> bool {
		art(self, es).show_launch != 0
	}

	/// Its art's ShowDrop.
	pub fn show_drop_animation(&self, es: &EngineState) -> bool {
		art(self, es).show_drop != 0
	}

	/// Its art's ShowAttackAnimOnce.
	pub fn show_attack_once(&self, es: &EngineState) -> bool {
		art(self, es).show_attack_once != 0
	}

	/// Its kinds' sounds made from its art's sounds' paths (0x00402480):
	/// for each kind with a path, an AMB's sound made and loaded (its slot
	/// 0xc4), then, if it loaded, added to the sound mixer; where the art
	/// has the kind's FLC its position set to a frame's milliseconds of the
	/// FLC (the header's direction_ms / frames_per_direction, 0 without its
	/// data; a header of no frames divides by 0, as the original's `div`),
	/// else the sound taken out again and deleted. The kind's old sound, if
	/// any, is taken out and deleted, and the new one (or none) takes its
	/// place; a sound that did not load is deleted and the old one kept. The
	/// count of those set.
	pub fn load_sounds(&mut self, es: &mut EngineState) -> u32 {
		let Some(info) = self.info else {
			return 0;
		};
		let wave = SoundDevicePlace::Wave;
		let mut set = 0;
		for kind in 0..19 {
			let Some(path) = es.unit_type_arts[info].sound_paths[kind].clone() else {
				continue;
			};
			let made = es.sounds.insert(Sound::Proxy(Ambience::new_proxy()));
			if Ambience::open_amb_file(es, made, &path, 1) != 0 {
				SoundProxy::delete(es, made);
				continue;
			}
			SoundDevice::mixer_add(es, wave, 1, Some(made));
			let sound = if es.unit_type_arts[info].anim_exists(kind as u32) != 0 {
				let flc =
					es.unit_type_arts[info].flcs.items()[kind].expect("the art has the kind's FLC");
				let position = if es.flcs[flc].data.is_some() {
					let header = FlicAnim::header_of(es, flc);
					let frames = u32::from(header.frames_per_direction);
					if frames == 0 {
						civ3_base::x86::divide_error("Animation::load_sounds");
					}
					header.direction_ms / frames
				} else {
					0
				};
				SoundProxy::set_stream_position(es, made, position);
				set += 1;
				Some(made)
			} else {
				SoundDevice::mixer_remove(es, wave, Some(made));
				SoundProxy::delete(es, made);
				None
			};
			if let Some(old) = self.sounds[kind] {
				SoundDevice::mixer_remove(es, wave, Some(old));
				SoundProxy::delete(es, old);
			}
			self.sounds[kind] = sound;
		}
		set
	}

	/// The animation's art's 19 sounds (0x138 on), each taken out of the
	/// sound mixer and deleted (its slot 0), and cleared.
	pub fn unload_sounds(&mut self, es: &mut EngineState) {
		for slot in &mut self.sounds {
			if let Some(sound) = slot.take() {
				SoundDevice::mixer_remove(es, SoundDevicePlace::Wave, Some(sound));
				SoundProxy::delete(es, sound);
			}
		}
	}
}

/// The animation's art, which it must have.
fn art<'a>(animation: &Animation, es: &'a EngineState) -> &'a UnitTypeArt {
	&es.unit_type_arts[animation.art().expect("the animation has its art")]
}

impl AnimationStatus {
	/// `Status::setRequiredAnimation` stores the request at +0x08. Several
	/// unrelated setters share the same Windows implementation (0x00403cc0).
	pub fn set_required_animation(&mut self, kind: i32) {
		self.required_animation = kind;
	}

	/// Status::IsDone (0x00403c70) also waits for facing and animation requests.
	pub fn is_done(&self) -> bool {
		self.current_x == self.requested_x
			&& self.current_y == self.requested_y
			&& self.current_direction == self.required_direction
			&& self.required_animation == 0
	}

	/// Status::setDone (0x00403ca0) completes the move without another frame.
	pub fn set_done(&mut self) {
		self.current_x = self.requested_x;
		self.current_y = self.requested_y;
		self.required_animation = 0;
		self.current_direction = self.required_direction;
	}
}

impl UnitTypeArt {
	/// Its art's value of `kind` (0x004058b0): the element of the art's
	/// array at 0x1e4, unchecked: the kind's FLC header's
	/// frames_per_direction, or 1, as the INI's reader adds them.
	pub fn anim_length(&self, kind: i32) -> i32 {
		self.frame_counts.items()[kind as usize]
	}

	/// The seconds of a frame of `kind` (0x004058c0): the float element of
	/// frame_lengths, returned as double in ST(0).
	pub fn anim_frame_time(&self, kind: i32) -> f64 {
		f64::from(self.frame_lengths.items()[kind as usize].get())
	}

	/// Whether it has an FLC of `kind` (0x00405890): a bool in AL over the
	/// upper bytes of the table's address, or 0 without a table.
	pub fn anim_exists(&self, kind: u32) -> u32 {
		match &self.flcs.array {
			Some(flcs) => u32::from(flcs[kind as usize].is_some()),
			None => 0,
		}
	}

	/// The middle of the sprite of its FLC of `animation_kind`, across
	/// (0x004058d0): half its trimmed width less half its width, each
	/// halved toward minus infinity, plus its origin, or 0 without an FLC.
	pub fn x_offset(es: &EngineState, art: UnitTypeArtRef, animation_kind: u32) -> u32 {
		offset(es, art, animation_kind, false)
	}

	/// The same down (0x00405900).
	pub fn y_offset(es: &EngineState, art: UnitTypeArtRef, animation_kind: u32) -> u32 {
		offset(es, art, animation_kind, true)
	}
}

fn offset(es: &EngineState, art: UnitTypeArtRef, animation_kind: u32, vertical: bool) -> u32 {
	let Some(flc) = es.unit_type_arts[art].flcs.items()[animation_kind as usize] else {
		return 0;
	};
	let sprite = &es.flcs[flc].player.sprite;
	let (trimmed, whole, origin) = if vertical {
		(sprite.trimmed_height, sprite.height, sprite.origin_y)
	} else {
		(sprite.trimmed_width, sprite.width, sprite.origin_x)
	};
	((trimmed >> 1) - (whole >> 1) + origin) as u32
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn places_and_moves() {
		let mut a = Animation::default();
		a.set_current_xy(-0x40, 0);
		a.set_requested_xy(0, 0);
		assert_eq!(
			(
				a.status.current_x,
				a.status.current_y,
				a.status.requested_x,
				a.status.requested_y
			),
			(0, 0x20, 0x40, 0x20)
		);
		assert!(!a.status.is_done());
		a.status.required_direction = 5;
		a.status.set_required_animation(Animation::RUN);
		assert_eq!(a.status.required_animation, Animation::RUN);
		a.status.set_done();
		assert!(a.status.is_done());
		a.set_current_xy(1, 1);
		a.reset_requested_xy();
		assert_eq!((a.status.requested_x, a.status.requested_y), (0x41, 0x21));
	}
}
