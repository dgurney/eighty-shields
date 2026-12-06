//! The art and texts that a scenario's load reads anew for the interface.

use civ3_base::{FixedString, Vtable};
use civ3_engine::flc::{Sprite, SpriteRef};
use civ3_engine::state::EngineState;

use crate::windows::Held;

/// The citizens' art (citizen_art), as far as its loaders write it:
/// Text\labels.txt's CITIZEN_DESCRIPTIONS and CITIZEN_UNHAPPY_REASONS,
/// lines of 0x104 bytes; the paths of the heads' picture and of the labels
/// that it read last; the heads' sprites by era, kind and mood, and the
/// specialists'. Its sprites are entries of the engine's arena, made with
/// the interface's state.
#[derive(Clone, Debug)]
pub struct CitizenArt {
	pub vtable: Vtable,
	/// CitizenArt::load_texts, 0x004abb40
	pub description_templates: [FixedString<0x104>; 5],
	pub unhappiness_reasons: [FixedString<0x104>; 9],
	pub heads_file: FixedString<0x104>,
	pub texts_file: FixedString<0x104>,
	pub sprites: Box<[Held<Sprite>; CitizenArt::sprite_count]>,
}

impl CitizenArt {
	pub const sprite_count: usize = 0x208;

	/// The art zero-filled, its sprites made in the engine's arena.
	pub fn zeroed(es: &mut EngineState) -> Self {
		Self {
			vtable: Vtable::NONE,
			description_templates: [FixedString::new(); 5],
			unhappiness_reasons: [FixedString::new(); 9],
			heads_file: FixedString::new(),
			texts_file: FixedString::new(),
			sprites: Box::new(std::array::from_fn(|_| {
				Held(es.sprites.insert(Sprite::default()))
			})),
		}
	}

	/// (0x004abc90) The head of `era`, `kind` (the scenario's default
	/// citizen by its mood and culture group, a specialist by its kind) and
	/// `variant`, as the loader cuts them. A head past the 0x208 sprites (a
	/// specialist of kind 61 or more, of an edited scenario, or an era,
	/// mood or variant past the art's, of an edited save) is none, where
	/// the original answers a sprite past the art.
	pub fn head_sprite(
		&self,
		default_citizen: i32,
		era: u32,
		kind: u32,
		mood: u32,
		variant: u32,
		culture: i32,
	) -> Option<SpriteRef> {
		let mut group = if (0..5).contains(&culture) {
			culture as u32
		} else {
			0
		};
		let mut row = mood;
		if kind as i32 != default_citizen {
			row = kind + 4;
			group = 0;
		}
		let at = era.wrapping_add(4u32.wrapping_mul(
			row.wrapping_add(13u32.wrapping_mul(5u32.wrapping_mul(variant).wrapping_add(group))),
		));
		self.sprites.get(at as usize).map(|sprite| sprite.0)
	}
}
