//! The engine's palette list (`EngineState::palette_list`), the
//! template's instance, and the static palettes, palette list and sprite
//! with their start-up and exit.

use civ3_base::Handle;
use civ3_jgl::graphsy::Graphsy;
use civ3_jgl::palette::PaletteHolder;

use crate::arena_list::ArenaList;
use crate::flc::{Palette, PaletteList, PaletteListItem, PaletteRef, Sprite, SpriteRef};
use crate::graphics::drawing::HeldPalette;
use crate::graphics::surface::delete_palette;
use crate::list_template;
use crate::state::EngineState;

impl PaletteList {
	/// The constructor: its ArenaObject base's (the arena of the object being
	/// made, `object_arena`, kept and cleared), the template's, and its
	/// vtable; `made` is the static's zero.
	pub fn new(es: &mut EngineState) -> Self {
		let base_arena = es.object_arena.take();
		Self {
			list: ArenaList {
				vtable: civ3_base::vtable!(palette_list_vtable),
				base_arena,
				..ArenaList::default()
			},
			made: None,
		}
	}

	/// The list's add, which `Flc::open` and the PCX reader inline: a node
	/// of `id` and an item, which `fill_item` fills.
	pub fn add(es: &mut EngineState, id: u32) -> u32 {
		let mut list = std::mem::take(&mut es.palette_list.list);
		let r = list_template::add(es, &mut list, id, |es, item| {
			PaletteList::fill_item(es, Some(item))
		});
		es.palette_list.list = list;
		r
	}

	/// Its clear, through its slot 4 (`free_item`).
	pub fn clear(es: &mut EngineState) {
		let mut list = std::mem::take(&mut es.palette_list.list);
		list.clear(es, PaletteList::free_item);
		es.palette_list.list = list;
	}

	/// The scalar deleting destructor of the engine's list: the destructor,
	/// then `delete_arena_object`'s part for a list that is the engine
	/// state's, not the heap's: for bit 0 of `flags`, no arena being
	/// deleted.
	pub fn scalar_deleting_destructor(es: &mut EngineState, flags: u32) {
		PaletteList::destruct(es);
		if flags & 1 != 0 {
			es.object_arena = None;
		}
	}

	/// The list's slot 0: a new palette made for the item, and left in
	/// `made`. 0.
	pub fn fill_item(es: &mut EngineState, item: Option<Handle<PaletteListItem>>) -> u32 {
		let item = item.expect("the list fills an item it made");
		let palette = es.palettes.insert(Palette::new());
		es.palette_items[item].palette = Some(palette);
		es.palette_list.made = Some(palette);
		0
	}

	/// The list's slot 4: the item's palette deleted.
	pub fn free_item(es: &mut EngineState, item: Option<Handle<PaletteListItem>>) {
		let item = item.expect("the list frees an item it holds");
		if let Some(palette) = es.palette_items[item].palette {
			delete_palette(es, palette);
			es.palette_items[item].palette = None;
		}
	}

	/// Its destructor: its clear and the cursor's index back to 0, then the
	/// template's destructor, of its vtable, and its ArenaObject base's,
	/// which makes its arena the one being deleted (`object_arena`).
	pub fn destruct(es: &mut EngineState) {
		PaletteList::clear(es);
		es.palette_list.list.index = 0;
		let mut list = std::mem::take(&mut es.palette_list.list);
		list.vtable = civ3_base::vtable!(palette_list_base_vtable);
		list.destruct(es);
		es.object_arena = list.base_arena;
		es.palette_list.list = list;
	}
}

/// The palettes' exit: the palette list's clear, and graphsy's global
/// palette released where there is a graphics object.
pub fn palette_manager_shutdown(es: &mut EngineState) {
	PaletteList::clear(es);
	if es.jgl.is_some() {
		Graphsy::release_global_palette(&mut es.jgl_state);
	}
}

/// The palettes' start: their exit, then graphsy's global palette made of
/// the primary and secondary palettes.
pub fn palette_manager_init(es: &mut EngineState) -> u32 {
	palette_manager_shutdown(es);
	let (primary, secondary) = (es.palette_primary, es.palette_secondary);
	let (first, second) = es
		.palettes
		.get_pair_mut(primary, secondary)
		.expect("the static palettes are live");
	let mut first = HeldPalette {
		palette: primary,
		fields: first,
	};
	let mut second = HeldPalette {
		palette: secondary,
		fields: second,
	};
	Graphsy::init_global_palette(
		&mut es.jgl_state,
		Some(primary.cast()),
		Some(&mut first as &mut dyn PaletteHolder),
		Some(secondary.cast()),
		Some(&mut second as &mut dyn PaletteHolder),
	)
}

/// The static palette at `palette` constructed in its place.
fn construct_palette(es: &mut EngineState, palette: PaletteRef) -> PaletteRef {
	es.palettes[palette] = Palette::new();
	palette
}

pub fn palette_primary_initialize(es: &mut EngineState) -> u32 {
	palette_primary_construct(es);
	palette_primary_register(es)
}

/// The primary palette (`EngineState::palette_primary`) constructed in its
/// place.
pub fn palette_primary_construct(es: &mut EngineState) -> PaletteRef {
	construct_palette(es, es.palette_primary)
}

pub fn palette_primary_register(es: &mut EngineState) -> u32 {
	es.on_exit(palette_primary_destruct)
}

pub fn palette_primary_destruct(es: &mut EngineState) {
	Palette::destruct(es, es.palette_primary);
}

pub fn palette_secondary_initialize(es: &mut EngineState) -> u32 {
	palette_secondary_construct(es);
	palette_secondary_register(es)
}

/// The secondary palette (`EngineState::palette_secondary`) constructed in
/// its place.
pub fn palette_secondary_construct(es: &mut EngineState) -> PaletteRef {
	construct_palette(es, es.palette_secondary)
}

pub fn palette_secondary_register(es: &mut EngineState) -> u32 {
	es.on_exit(palette_secondary_destruct)
}

pub fn palette_secondary_destruct(es: &mut EngineState) {
	Palette::destruct(es, es.palette_secondary);
}

pub fn palette_list_global_initialize(es: &mut EngineState) -> u32 {
	palette_list_global_construct(es);
	palette_list_global_register(es)
}

/// The engine's palette list constructed in its place.
pub fn palette_list_global_construct(es: &mut EngineState) {
	es.palette_list = PaletteList::new(es);
}

pub fn palette_list_global_register(es: &mut EngineState) -> u32 {
	es.on_exit(palette_list_global_destruct)
}

/// The list's exit destructor, which runs once.
pub fn palette_list_global_destruct(es: &mut EngineState) {
	if es.palette_list_destroyed & 1 == 0 {
		es.palette_list_destroyed |= 1;
		PaletteList::destruct(es);
	}
}

pub fn sprite_global_initialize(es: &mut EngineState) -> u32 {
	sprite_global_construct(es);
	sprite_global_register(es)
}

/// The static sprite (`EngineState::sprite_global`) constructed in its
/// place.
pub fn sprite_global_construct(es: &mut EngineState) -> SpriteRef {
	es.sprites[es.sprite_global] = Sprite::new();
	es.sprite_global
}

pub fn sprite_global_register(es: &mut EngineState) -> u32 {
	es.on_exit(sprite_global_destruct)
}

/// The static sprite's exit destructor, which runs once.
pub fn sprite_global_destruct(es: &mut EngineState) {
	if es.sprite_global_destroyed & 1 == 0 {
		es.sprite_global_destroyed |= 1;
		destruct_sprite(es, es.sprite_global);
	}
}

/// The destructor of the engine state's sprite at `sprite`, which is taken
/// out of its arena while it runs.
pub(crate) fn destruct_sprite(es: &mut EngineState, sprite: SpriteRef) {
	let mut s = std::mem::take(&mut es.sprites[sprite]);
	s.destruct(es);
	es.sprites[sprite] = s;
}

/// The release of the engine state's sprite at `sprite`, likewise.
pub(crate) fn release_sprite(es: &mut EngineState, sprite: SpriteRef) {
	let mut s = std::mem::take(&mut es.sprites[sprite]);
	s.release(es);
	es.sprites[sprite] = s;
}
