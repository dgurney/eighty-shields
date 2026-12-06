//! The engine's three static check box sprites
//! (`EngineState::engine_check_box_sprites`), which check_box_images points to
//! until the front end cuts its own, cut from jackal.pcx at start-up
//! (0x0061f230) and released at shutdown (0x0061f330), each with its C
//! runtime's start-up initializer, constructor, exit registration and guarded
//! exit destructor (`EngineState::engine_check_box_sprite_destructed`).

use crate::flc::{Sprite, SpriteRef};
use crate::graphics::palette_list::release_sprite;
use crate::state::EngineState;

fn construct(es: &mut EngineState, index: usize) -> SpriteRef {
	let sprite = es.engine_check_box_sprites[index];
	es.sprites[sprite] = Sprite::new();
	sprite
}

/// The sprite at `index` released, once (by `bit`): 0.
fn destroy(es: &mut EngineState, index: usize, bit: u8) -> u32 {
	let old = es.engine_check_box_sprite_destructed;
	if old & bit != 0 {
		return 0;
	}
	es.engine_check_box_sprite_destructed = old | bit;
	release_sprite(es, es.engine_check_box_sprites[index]);
	0
}

pub fn engine_check_box_sprite_first_initialize(es: &mut EngineState) -> u32 {
	construct(es, 0);
	engine_check_box_sprite_first_register(es)
}

/// The first check box sprite constructed in its place.
pub fn engine_check_box_sprite_first_construct(es: &mut EngineState) -> SpriteRef {
	construct(es, 0)
}

pub fn engine_check_box_sprite_first_register(es: &mut EngineState) -> u32 {
	es.on_exit(|es| {
		engine_check_box_sprite_first_destroy(es);
	})
}

pub fn engine_check_box_sprite_first_destroy(es: &mut EngineState) -> u32 {
	destroy(es, 0, 1)
}

pub fn engine_check_box_sprite_second_initialize(es: &mut EngineState) -> u32 {
	construct(es, 1);
	engine_check_box_sprite_second_register(es)
}

/// The second check box sprite constructed in its place.
pub fn engine_check_box_sprite_second_construct(es: &mut EngineState) -> SpriteRef {
	construct(es, 1)
}

pub fn engine_check_box_sprite_second_register(es: &mut EngineState) -> u32 {
	es.on_exit(|es| {
		engine_check_box_sprite_second_destroy(es);
	})
}

pub fn engine_check_box_sprite_second_destroy(es: &mut EngineState) -> u32 {
	destroy(es, 1, 2)
}

pub fn engine_check_box_sprite_third_initialize(es: &mut EngineState) -> u32 {
	construct(es, 2);
	engine_check_box_sprite_third_register(es)
}

/// The third check box sprite constructed in its place.
pub fn engine_check_box_sprite_third_construct(es: &mut EngineState) -> SpriteRef {
	construct(es, 2)
}

pub fn engine_check_box_sprite_third_register(es: &mut EngineState) -> u32 {
	es.on_exit(|es| {
		engine_check_box_sprite_third_destroy(es);
	})
}

pub fn engine_check_box_sprite_third_destroy(es: &mut EngineState) -> u32 {
	destroy(es, 2, 4)
}
