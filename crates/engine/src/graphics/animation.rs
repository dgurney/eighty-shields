//! The animations' small methods, and those of a unit type's art that they
//! ask. An effect's load is the rules', and a player's palette the
//! interface's.

use crate::animation::{Animation, AnimationSummary, UnitTypeArt, UnitTypeArtRef};
use crate::audio::{Sound, SoundAmb, SoundDevice, SoundDevicePlace, SoundProxy};
use crate::flc::Flc;
use crate::state::EngineState;

impl Animation {
	/// Where it goes (0x00403a70): to_x and to_y of the map's pixels at
	/// (x, y), as Animation::set_position puts x and y: 64 and 32 more.
	pub fn set_target(&mut self, x: i32, y: i32) {
		self.to_x = (x as u32 + 0x40) as i32;
		self.to_y = (y as u32 + 0x20) as i32;
	}

	/// Where it is drawn (0x00403a50).
	pub fn set_position(&mut self, x: i32, y: i32) {
		self.x = (x as u32 + 0x40) as i32;
		self.y = (y as u32 + 0x20) as i32;
	}

	/// Its target its place (0x00403a90).
	pub fn hold_position(&mut self) {
		self.to_x = self.x;
		self.to_y = self.y;
	}

	/// Its art `info` (0x00403000), its first player attached to the art's
	/// idle FLC (kind 1). 0.
	pub fn set_info(&mut self, es: &mut EngineState, info: Option<UnitTypeArtRef>) -> u32 {
		self.unknown_e0 = 0;
		self.info = info;
		let art = info.expect("an animation's art is given");
		let idle = es.unit_type_arts[art].flcs.items()[Animation::idle as usize];
		self.player.attach(es, idle, 0);
		0
	}

	/// Its owner's race (0x00403030).
	pub fn set_race(&mut self, race: i32) {
		self.race = race;
	}

	/// Its art's ShowLaunch, a flag in AL; the original puts the art's
	/// address in the rest of EAX, which its callers do not read
	/// (0x004033f0 to 0x00403430).
	pub fn has_launch(&self, es: &EngineState) -> u32 {
		u32::from(art(self, es).show_launch != 0)
	}

	/// Its art's ShowDrop.
	pub fn has_drop(&self, es: &EngineState) -> u32 {
		u32::from(art(self, es).show_drop != 0)
	}

	/// Its art's ShowAttackAnimOnce.
	pub fn show_attack_once(&self, es: &EngineState) -> u32 {
		u32::from(art(self, es).show_attack_once != 0)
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
			let made = es.sounds.insert(Sound::Proxy(SoundAmb::new()));
			if SoundAmb::open_amb_file(es, made, &path, 1) != 0 {
				SoundProxy::delete_sound(es, made, 1);
				continue;
			}
			SoundDevice::mixer_add(es, wave, 1, Some(made));
			let mut sound = Some(made);
			if es.unit_type_arts[info].has(kind as u32) as u8 != 0 {
				let flc =
					es.unit_type_arts[info].flcs.items()[kind].expect("the art has the kind's FLC");
				let mut position = 0;
				if es.flcs[flc].data.is_some() {
					let header = Flc::header_of(es, flc);
					let frames = u32::from(header.frames_per_direction);
					if frames == 0 {
						civ3_base::x86::divide_error("Animation::load_sounds");
					}
					position = header.direction_ms / frames;
				}
				SoundProxy::set_stream_position(es, made, position);
				set += 1;
			} else {
				SoundDevice::mixer_remove(es, wave, Some(made));
				SoundProxy::delete_sound(es, made, 1);
				sound = None;
			}
			if let Some(old) = self.sounds[kind] {
				SoundDevice::mixer_remove(es, wave, Some(old));
				if let Some(again) = self.sounds[kind] {
					SoundProxy::delete_sound(es, again, 1);
				}
				self.sounds[kind] = None;
			}
			self.sounds[kind] = sound;
		}
		set
	}

	/// The animation's art's 19 sounds (0x138 on), each taken out of the
	/// sound mixer and deleted (its slot 0), and cleared.
	pub fn sounds_release(&mut self, es: &mut EngineState) {
		for kind in 0..self.sounds.len() {
			let Some(sound) = self.sounds[kind] else {
				continue;
			};
			SoundDevice::mixer_remove(es, SoundDevicePlace::Wave, Some(sound));
			if let Some(held) = self.sounds[kind] {
				SoundProxy::delete_sound(es, held, 1);
			}
			self.sounds[kind] = None;
		}
	}
}

/// The animation's art, which it must have.
fn art<'a>(animation: &Animation, es: &'a EngineState) -> &'a UnitTypeArt {
	&es.unit_type_arts[animation.art().expect("the animation has its art")]
}

impl AnimationSummary {
	/// Whether a move has ended (0x00403c70, `this` its summary): where it
	/// is is where it goes, it faces as its kind plays and nothing is
	/// queued.
	pub fn complete(animation: &Animation) -> bool {
		animation.x == animation.to_x
			&& animation.y == animation.to_y
			&& animation.playing_direction == animation.direction
			&& animation.queued_kind == 0
	}

	/// A move's end (0x00403ca0): the animation where the move goes, no
	/// kind queued, and its playing direction its direction.
	pub fn arrive(animation: &mut Animation) {
		animation.x = animation.to_x;
		animation.y = animation.to_y;
		animation.queued_kind = 0;
		animation.playing_direction = animation.direction;
	}
}

impl UnitTypeArt {
	/// Its art's value of `kind` (0x004058b0): the element of the art's
	/// array at 0x1e4, unchecked: the kind's FLC header's
	/// frames_per_direction, or 1, as the INI's reader adds them.
	pub fn frame_count(&self, kind: i32) -> i32 {
		self.frame_counts.items()[kind as usize]
	}

	/// The seconds of a frame of `kind` (0x004058c0): the float element of
	/// frame_lengths, returned as double in ST(0).
	pub fn frame_length(&self, kind: i32) -> f64 {
		f64::from(self.frame_lengths.items()[kind as usize].get())
	}

	/// Whether it has an FLC of `kind` (0x00405890): a bool in AL over the
	/// upper bytes of the table's address, or 0 without a table.
	pub fn has(&self, kind: u32) -> u32 {
		match &self.flcs.array {
			Some(flcs) => u32::from(flcs[kind as usize].is_some()),
			None => 0,
		}
	}

	/// The middle of the sprite of its FLC of `animation_kind`, across
	/// (0x004058d0): half its trimmed width less half its width, each
	/// halved toward minus infinity, plus its origin, or 0 without an FLC.
	pub fn centre_x(es: &EngineState, art: UnitTypeArtRef, animation_kind: u32) -> u32 {
		centre(es, art, animation_kind, false)
	}

	/// The same down (0x00405900).
	pub fn centre_y(es: &EngineState, art: UnitTypeArtRef, animation_kind: u32) -> u32 {
		centre(es, art, animation_kind, true)
	}
}

fn centre(es: &EngineState, art: UnitTypeArtRef, animation_kind: u32, vertical: bool) -> u32 {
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
		a.set_position(-0x40, 0);
		a.set_target(0, 0);
		assert_eq!((a.x, a.y, a.to_x, a.to_y), (0, 0x20, 0x40, 0x20));
		assert!(!AnimationSummary::complete(&a));
		a.direction = 5;
		a.queued_kind = 2;
		AnimationSummary::arrive(&mut a);
		assert!(AnimationSummary::complete(&a));
		a.set_position(1, 1);
		a.hold_position();
		assert_eq!((a.to_x, a.to_y), (0x41, 0x21));
	}
}
