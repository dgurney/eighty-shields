//! The engine's part of the animation step, whose step is the interface's:
//! a unit type's art's sound stopped, which the rules' `Unit::animate_sdi`
//! calls.

use crate::animation::{Animation, UnitTypeArt, UnitTypeArtRef};
use crate::audio::Sound;
use crate::state::EngineState;

impl UnitTypeArt {
	/// (0x004059b0, its slots 0x5c and 0x20) The art's sound of `kind`
	/// stopped where it plays. 0.
	pub fn stop_sound(
		es: &mut EngineState,
		art: UnitTypeArtRef,
		kind: u32,
		animation: &mut Animation,
	) -> u32 {
		let _ = animation;
		let sound = es.unit_type_arts[art].sounds.items()[kind as usize];
		if let Some(sound) = sound {
			if Sound::is_playing(es, sound) != 0 {
				Sound::stop(es, sound);
			}
		}
		0
	}
}
