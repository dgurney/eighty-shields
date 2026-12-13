//! The making and the ends of the animations and their parts: the
//! animation's, the FLC player's, the animation's base's, its status's
//! (C3X's AnimationStatus, at 4), its lists', and the base of the
//! animations' info (C3X's Animation_Info, whose destructor, 0x00405c70,
//! frees its data and ends with it). A destructor writes the vtable its
//! class's destructor restores; a deleting destructor's block is its
//! holder's place, or the engine state's arena's slot for the units' art.

use civ3_base::{F32, Vtable};

use crate::animation::{
	Animation, AnimationBase, AnimationFlags, AnimationInfo, AnimationInfoBase, AnimationStatus,
	ArtArray, UnitArtInfoDisplays, UnitArtPalettes, UnitTypeArtRef,
};
use crate::audio::{SoundDevice, SoundDevicePlace, SoundProxy};
use crate::audio_boot::wave_device_ended;
use crate::flc::FlicSprite;
use crate::state::EngineState;

/// The animation's random wait to its next idle fidget, of 90 to 189.9
/// seconds: (rand() % 1000) * 0.1f + 90.0, stored as a float.
fn fidget_delay(r: i32) -> F32 {
	F32::new((f64::from(r % 1000) * f64::from(0.1f32) + 90.0) as f32)
}

/// A list of `class`, empty (the base's constructor, then the class's
/// vtable).
pub(crate) fn list<T>(class: Vtable) -> ArtArray<T> {
	ArtArray {
		vtable: class,
		..ArtArray::new()
	}
}

impl<T> ArtArray<T> {
	/// Empty, with no array; its class's vtable is its own constructor's to
	/// write.
	pub fn new() -> Self {
		Self {
			vtable: Vtable::NONE,
			array: None,
			capacity: 0,
			count: 0,
		}
	}

	/// At the end its array freed.
	pub fn destruct(&mut self) {
		if self.array.is_some() {
			self.array = None;
		}
	}
}

impl AnimationFlags {
	/// Its vtable's slot: the scalar deleting destructor, the destructor
	/// (the list's place is its owner's).
	pub fn delete_with(&mut self) {
		self.destruct();
	}
}

impl UnitArtPalettes {
	pub fn delete_with(&mut self) {
		self.destruct();
	}
}

impl UnitArtInfoDisplays {
	pub fn delete_with(&mut self) {
		self.destruct();
	}
}

impl Animation {
	/// The animation's constructor (0x00402270): its base, its two FLC
	/// players, its vtable and its state, and its idle wait drawn from rand
	/// (the C runtime's, as the step's later waits are).
	pub fn new(es: &mut EngineState) -> Self {
		let mut a = Self::default();
		AnimationBase::construct(&mut a);
		a.player = FlicSprite::new();
		a.player2 = FlicSprite::new();
		a.vtable = civ3_base::vtable!(ANIMATION_VTABLE);
		a.sounds = [None; 19];
		a.info = None;
		a.frame_time = F32::new(0.0);
		a.elapsed_x = F32::new(0.0);
		a.elapsed_y = F32::new(0.0);
		let r = es.rand.rand() as i32;
		a.frame = 0;
		a.speed = F32::new(1.0);
		a.sound_result = -1;
		a.movement_animation = Animation::RUN;
		a.unused_step_flag = 0;
		a.redraw_underlying_unit = 0;
		a.object = None;
		a.holds_last_frame = 0;
		a.holds_art = 0;
		a.visible = 1;
		a.moving = 0;
		a.defer_required_animation = 0;
		a.restarted = 0;
		a.started = 1;
		a.fidget_countdown = fidget_delay(r);
		a
	}

	/// Its destructor (0x004023a0): each kind's sound taken out of the sound
	/// mixer (while the wave manager lives) and deleted (its slot 0), its
	/// FLC players ended, the last first, then its base.
	pub fn destruct(&mut self, es: &mut EngineState) {
		let mixing = !wave_device_ended(es);
		for kind in 0..self.sounds.len() {
			let Some(sound) = self.sounds[kind] else {
				continue;
			};
			if mixing {
				SoundDevice::mixer_remove(es, SoundDevicePlace::Wave, Some(sound));
			}
			if let Some(held) = self.sounds[kind] {
				SoundProxy::delete(es, held);
			}
			self.sounds[kind] = None;
		}
		self.player2.destruct(es);
		self.player.destruct(es);
		AnimationBase::destruct(self);
	}
}

impl AnimationBase {
	/// The base's constructor (0x004036a0): its status at 4, its flag array
	/// empty, its vtable and its state.
	pub fn construct(animation: &mut Animation) {
		animation.status = AnimationStatus::new();
		animation.flags = list(civ3_base::vtable!(ANIMATION_FLAGS_VTABLE));
		animation.vtable = civ3_base::vtable!(ANIMATION_BASE_VTABLE);
		animation.reserved_base_words = [0; 2];
		animation.art_load_flags = -1;
		animation.unused_base_flag = 1;
	}

	/// The base's destructor (0x00403700), which the animation's destructor
	/// and the base's deleting destructor (0x004036e0) end with: its vtable
	/// and its flag array's (at 0x44), the array freed, then its status's
	/// (a tail jump), which only restores its vtable.
	pub fn destruct(animation: &mut Animation) {
		animation.vtable = civ3_base::vtable!(ANIMATION_BASE_VTABLE);
		animation.flags.vtable = civ3_base::vtable!(ANIMATION_FLAGS_VTABLE);
		animation.flags.destruct();
		animation.status.vtable = civ3_base::vtable!(ANIMATION_STATUS_VTABLE);
	}
}

impl AnimationStatus {
	/// Status::init (0x00403c00) starts idle with no outstanding request.
	pub fn new() -> Self {
		Self {
			vtable: civ3_base::vtable!(ANIMATION_STATUS_VTABLE),
			required_direction: 3,
			current_animation: Animation::IDLE,
			current_direction: 3,
			reserved: F32::new(0.5),
			..Self::default()
		}
	}
}

impl AnimationInfoBase {
	/// Its vtable's slot 0, the scalar deleting destructor, its destructor
	/// inlined: the vtable, then the art freed where `free`.
	pub fn delete_with(es: &mut EngineState, art: UnitTypeArtRef, free: bool) {
		es.unit_type_arts[art].vtable = civ3_base::vtable!(ANIMATION_INFO_BASE_VTABLE);
		if free {
			es.unit_type_arts.remove(art);
		}
	}
}

impl AnimationInfo {
	/// The destructor (0x00405c70): its INI's path freed, then its base's,
	/// which only restores its vtable.
	pub fn destruct(es: &mut EngineState, art: UnitTypeArtRef) {
		let info = &mut es.unit_type_arts[art];
		info.vtable = civ3_base::vtable!(ANIMATION_INFO_VTABLE);
		if info.path.is_some() {
			info.path = None;
		}
		info.vtable = civ3_base::vtable!(ANIMATION_INFO_BASE_VTABLE);
	}

	pub fn delete_with(es: &mut EngineState, art: UnitTypeArtRef, free: bool) {
		AnimationInfo::destruct(es, art);
		if free {
			es.unit_type_arts.remove(art);
		}
	}
}

impl FlicSprite {
	/// Its vtable's slot 1: the scalar deleting destructor (the player's
	/// place is its owner's).
	pub fn delete_with(&mut self, es: &mut EngineState) {
		self.destruct(es);
	}

	/// The destructor (0x004034e0): its vtable, its release, then its
	/// sprite's destructor.
	pub fn destruct(&mut self, es: &mut EngineState) {
		self.vtable = civ3_base::vtable!(FLIC_SPRITE_VTABLE);
		self.close(es);
		self.sprite.destruct(es);
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn fidget_delays() {
		// Expected stored float bits for idle waits from each RNG draw.
		let waits: Vec<u32> = [0, 41, 999, 1999, 32767, 12345]
			.into_iter()
			.map(|r| fidget_delay(r).stored())
			.collect();
		assert_eq!(
			waits,
			[
				0x42b4_0000,
				0x42bc_3333,
				0x433d_e666,
				0x433d_e666,
				0x4326_b333,
				0x42f9_0000
			]
		);
	}
}
