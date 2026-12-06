//! The three sprites that text controls use
//! (`EngineState::text_sprites`), their static constructors and their
//! exit, each released once by its own guard bit
//! (`EngineState::text_sprite_destructed`).

use crate::flc::{Sprite, SpriteRef};
use crate::graphics::palette_list::release_sprite;
use crate::state::EngineState;

fn construct(es: &mut EngineState, index: usize) -> SpriteRef {
	let sprite = es.text_sprites[index];
	es.sprites[sprite] = Sprite::new();
	sprite
}

fn destroy(es: &mut EngineState, index: usize, bit: u8) {
	let old = es.text_sprite_destructed;
	if old & bit != 0 {
		return;
	}
	es.text_sprite_destructed = old | bit;
	release_sprite(es, es.text_sprites[index]);
}

pub fn text_sprite_first_initialize(es: &mut EngineState) -> u32 {
	construct(es, 0);
	text_sprite_first_register(es)
}

/// The first text sprite constructed in its place.
pub fn text_sprite_first_construct(es: &mut EngineState) -> SpriteRef {
	construct(es, 0)
}

pub fn text_sprite_first_register(es: &mut EngineState) -> u32 {
	es.on_exit(text_sprite_first_destroy)
}

pub fn text_sprite_first_destroy(es: &mut EngineState) {
	destroy(es, 0, 1);
}

pub fn text_sprite_third_initialize(es: &mut EngineState) -> u32 {
	construct(es, 2);
	text_sprite_third_register(es)
}

/// The third text sprite constructed in its place.
pub fn text_sprite_third_construct(es: &mut EngineState) -> SpriteRef {
	construct(es, 2)
}

pub fn text_sprite_third_register(es: &mut EngineState) -> u32 {
	es.on_exit(text_sprite_third_destroy)
}

pub fn text_sprite_third_destroy(es: &mut EngineState) {
	destroy(es, 2, 2);
}

pub fn text_sprite_second_initialize(es: &mut EngineState) -> u32 {
	construct(es, 1);
	text_sprite_second_register(es)
}

/// The second text sprite constructed in its place.
pub fn text_sprite_second_construct(es: &mut EngineState) -> SpriteRef {
	construct(es, 1)
}

pub fn text_sprite_second_register(es: &mut EngineState) -> u32 {
	es.on_exit(text_sprite_second_destroy)
}

pub fn text_sprite_second_destroy(es: &mut EngineState) {
	destroy(es, 1, 4);
}
