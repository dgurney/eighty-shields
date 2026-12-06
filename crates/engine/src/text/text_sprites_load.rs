//! The text sprites' load at the engine's start-up (0x0061dbf0) and their
//! release at its shutdown (0x0061dcf0): three pictures cut from
//! jackal.pcx, read into a surface of the load's frame.

use civ3_base::literals::source::str_jackal_pcx;

use crate::pcx::{Surface, SurfaceOwner};
use crate::state::EngineState;

/// The text sprites cut from jackal.pcx: 0, or pcx_read's error. `owner` is
/// the game's context, which the frame's surface is made, read and ended
/// with.
pub fn text_sprites_load(owner: &mut dyn SurfaceOwner) -> u32 {
	let mut surface = Surface::new(owner);
	let error = surface.read_pcx(owner, str_jackal_pcx.get(), None, 0, 0x100, 2);
	if error != 0 {
		surface.destruct(owner);
		return error;
	}
	// The first and third at (1, 0x23), the second at (0x22, 0x23), 32 by
	// 32.
	let es = owner.es();
	for (k, x) in [(0, 1), (2, 1), (1, 0x22)] {
		let sprite = es.text_sprites[k];
		let mut taken = std::mem::take(&mut es.sprites[sprite]);
		taken.from_surface(es, Some(&surface), x, 0x23, 0x20, 0x20, 1, 1);
		es.sprites[sprite] = taken;
	}
	surface.destruct(owner);
	0
}

pub fn text_sprites_release(es: &mut EngineState) -> u32 {
	for k in [1, 2, 0] {
		let sprite = es.text_sprites[k];
		let mut taken = std::mem::take(&mut es.sprites[sprite]);
		taken.release(es);
		es.sprites[sprite] = taken;
	}
	0
}
