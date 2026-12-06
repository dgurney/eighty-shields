//! The making and the ends of the animations and their parts: the
//! animation's, the FLC player's, the animation's base's, its summary's
//! (C3X's AnimationSummary, at 4), its lists', and the base of the
//! animations' info (C3X's Animation_Info, whose destructor, 0x00405c70,
//! frees its data and ends with it). A destructor writes the vtable its
//! class's destructor restores; a deleting destructor's block is its
//! holder's place, or the engine state's arena's slot for the units' art.

use civ3_base::{F32, Vtable};

use crate::animation::{
	Animation, AnimationBase, AnimationInfo, AnimationInfoBase, AnimationList, AnimationSummary,
	DwordList, UnitArtPalettes, UnitArtSheets, UnitTypeArtRef,
};
use crate::audio::{SoundDevice, SoundDevicePlace, SoundProxy};
use crate::audio_boot::sound_wave_manager_ended;
use crate::flc::FlcPlayer;
use crate::state::EngineState;

/// The animation's random wait to its next idle fidget, of 90 to 189.9
/// seconds: (rand() % 1000) * 0.1f + 90.0, stored as a float.
fn idle_wait(r: i32) -> F32 {
	F32::new((f64::from(r % 1000) * f64::from(0.1f32) + 90.0) as f32)
}

/// A list of `class`, empty (the base's constructor, then the class's
/// vtable).
pub(crate) fn list<T>(class: Vtable) -> DwordList<T> {
	DwordList {
		vtable: class,
		..DwordList::new()
	}
}

impl<T> DwordList<T> {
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

impl AnimationList {
	/// Its vtable's slot: the scalar deleting destructor, the destructor
	/// (the list's place is its owner's).
	pub fn delete_with(&mut self, flags: u32) {
		self.destruct();
	}
}

impl UnitArtPalettes {
	pub fn delete_with(&mut self, flags: u32) {
		self.destruct();
	}
}

impl UnitArtSheets {
	pub fn delete_with(&mut self, flags: u32) {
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
		a.player = FlcPlayer::new();
		a.player2 = FlcPlayer::new();
		a.vtable = civ3_base::vtable!(animation_vtable);
		a.sounds = [None; 19];
		a.info = None;
		a.frame_time = F32::new(0.0);
		a.move_x = F32::new(0.0);
		a.move_y = F32::new(0.0);
		let r = es.rand.rand() as i32;
		a.frame = 0;
		a.speed = F32::new(1.0);
		a.sound_id = -1;
		a.rest_kind = 2;
		a.unknown_124 = 0;
		a.unknown_12c = 0;
		a.object = None;
		a.holds_last_frame = 0;
		a.holds_art = 0;
		a.unknown_184 = 1;
		a.moving = 0;
		a.unknown_186 = 0;
		a.restarted = 0;
		a.started = 1;
		a.idle_countdown = idle_wait(r);
		a
	}

	/// Its destructor (0x004023a0): each kind's sound taken out of the sound
	/// mixer (while the wave manager lives) and deleted (its slot 0), its
	/// FLC players ended, the last first, then its base.
	pub fn destruct(&mut self, es: &mut EngineState) {
		let mixing = !sound_wave_manager_ended(es);
		for kind in 0..self.sounds.len() {
			let Some(sound) = self.sounds[kind] else {
				continue;
			};
			if mixing {
				SoundDevice::mixer_remove(es, SoundDevicePlace::Wave, Some(sound));
			}
			if let Some(held) = self.sounds[kind] {
				SoundProxy::delete_sound(es, held, 1);
			}
			self.sounds[kind] = None;
		}
		self.player2.destruct(es);
		self.player.destruct(es);
		AnimationBase::destruct(self);
	}

	/// The scalar deleting destructor's destruction (the animation's place
	/// is its holder's).
	pub fn scalar_deleting_destructor(&mut self, es: &mut EngineState, flags: u32) {
		self.destruct(es);
	}
}

impl AnimationBase {
	/// The base's constructor (0x004036a0): its summary at 4, its list
	/// empty, its vtable and its state.
	pub fn construct(animation: &mut Animation) {
		AnimationSummary::construct(animation);
		animation.list = list(civ3_base::vtable!(animation_list_vtable));
		animation.vtable = civ3_base::vtable!(animation_base_vtable);
		animation.base_unknown_38 = 0;
		animation.base_unknown_3c = 0;
		animation.base_unknown_34 = -1;
		animation.base_unknown_40 = 1;
	}

	/// The base's destructor (0x00403700), which the animation's destructor
	/// and the base's deleting destructor (0x004036e0) end with: its vtable
	/// and its list's (at 0x44), the list's array freed, then its summary's
	/// (a tail jump), which only restores its vtable.
	pub fn destruct(animation: &mut Animation) {
		animation.vtable = civ3_base::vtable!(animation_base_vtable);
		animation.list.vtable = civ3_base::vtable!(animation_list_vtable);
		animation.list.destruct();
		animation.summary_vtable = civ3_base::vtable!(animation_summary_vtable);
	}

	pub fn scalar_deleting_destructor(animation: &mut Animation, flags: u32) {
		AnimationBase::destruct(animation);
	}
}

impl AnimationSummary {
	/// The summary's constructor (0x00403c00): facing 3, the idle kind in
	/// direction 3, nothing queued, at 0, and its 0x2c 0.5.
	pub fn construct(animation: &mut Animation) {
		animation.summary_vtable = civ3_base::vtable!(animation_summary_vtable);
		animation.x = 0;
		animation.y = 0;
		animation.kind = Animation::idle;
		animation.playing_direction = 3;
		animation.to_x = 0;
		animation.to_y = 0;
		animation.tile_x = 0;
		animation.tile_y = 0;
		animation.queued_kind = 0;
		animation.direction = 3;
		animation.unknown_2c = F32::new(0.5);
	}

	/// Its deleting destructor, its destructor inlined: the vtable.
	pub fn scalar_deleting_destructor(animation: &mut Animation, flags: u32) {
		animation.summary_vtable = civ3_base::vtable!(animation_summary_vtable);
	}
}

impl AnimationInfoBase {
	/// Its vtable's slot 0, the scalar deleting destructor, its destructor
	/// inlined: the vtable, then the art freed for bit 0 of `flags`.
	pub fn delete_with(es: &mut EngineState, art: UnitTypeArtRef, flags: u32) {
		es.unit_type_arts[art].vtable = civ3_base::vtable!(animation_info_base_vtable);
		if flags & 1 != 0 {
			es.unit_type_arts.remove(art);
		}
	}
}

impl AnimationInfo {
	/// The destructor (0x00405c70): its INI's path freed, then its base's,
	/// which only restores its vtable.
	pub fn destruct(es: &mut EngineState, art: UnitTypeArtRef) {
		let info = &mut es.unit_type_arts[art];
		info.vtable = civ3_base::vtable!(animation_info_vtable);
		if info.path.is_some() {
			info.path = None;
		}
		info.vtable = civ3_base::vtable!(animation_info_base_vtable);
	}

	pub fn delete_with(es: &mut EngineState, art: UnitTypeArtRef, flags: u32) {
		AnimationInfo::destruct(es, art);
		if flags & 1 != 0 {
			es.unit_type_arts.remove(art);
		}
	}
}

impl FlcPlayer {
	/// Its vtable's slot 1: the scalar deleting destructor (the player's
	/// place is its owner's).
	pub fn delete_with(&mut self, es: &mut EngineState, flags: u32) {
		self.destruct(es);
	}

	/// The destructor (0x004034e0): its vtable, its release, then its
	/// sprite's destructor.
	pub fn destruct(&mut self, es: &mut EngineState) {
		self.vtable = civ3_base::vtable!(flc_player_vtable);
		self.release(es);
		self.sprite.destruct(es);
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn idle_waits() {
		// Expected stored float bits for idle waits from each RNG draw.
		let waits: Vec<u32> = [0, 41, 999, 1999, 32767, 12345]
			.into_iter()
			.map(|r| idle_wait(r).stored())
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
