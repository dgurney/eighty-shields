//! The engine's three static check box sprites released at shutdown
//! (0x0061f330), in the order the original releases them: the first, the
//! third and the second. The start's step that would cut them from
//! jackal.pcx (0x0061f230) never runs.

use crate::graphics::palette_list::release_sprite;
use crate::state::EngineState;

pub fn engine_radio_sprites_shutdown(es: &mut EngineState) -> u32 {
	let sprites = es.engine_check_box_sprites;
	release_sprite(es, sprites[0]);
	release_sprite(es, sprites[2]);
	release_sprite(es, sprites[1]);
	0
}
