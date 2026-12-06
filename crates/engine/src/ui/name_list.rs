//! The name list: the list template's instance that the interface's
//! controls keep their rows and lines in, 0x30 bytes with a cursor, its
//! nodes and its items, and its methods (`ui::controls::name_list`). The
//! picture list's clear and its virtual base's slot, and the name list's
//! search by id, its next name and its inlined clear, are the interface's.

use civ3_base::{Fields, Handle, Vtable};

use crate::arena::ArenaRef;
use crate::arena_list::{ArenaList, ArenaListNode, ArenaObjectKind, ListItem};
use crate::flc::SpriteRef;
use crate::state::EngineState;
use crate::timer::Word;

/// A name list's item: its text, and what the list's other staged fields
/// gave it.
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct NameItem {
	pub vtable: Vtable,
	/// Its ArenaObject base's arena.
	#[hash(skip)]
	pub arena: Option<ArenaRef>,
	/// a copy of the list's `name`
	#[hash(skip)]
	pub name: Option<Vec<u8>>,
	/// the list's unknown_20
	pub unknown_8: u32,
	/// the list's tag
	pub tag: u32,
}

/// A picture list's item: the choice grid's picture and its caption.
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct PictureItem {
	pub vtable: Vtable,
	/// Its ArenaObject base's arena.
	#[hash(skip)]
	pub arena: Option<ArenaRef>,
	#[hash(skip)]
	pub picture: Option<SpriteRef>,
	#[hash(skip)]
	pub text: Option<Vec<u8>>,
	pub kind: u32,
	pub values: [u32; 2],
}

pub type NameNode = ArenaListNode<NameItem>;

/// The name list, whose add's item takes `name` (copied), unknown_20 and
/// `tag`; slot 4 frees an item's name. 0x30 bytes as the original lays it
/// out: its fields to 0x28, then its virtual base, the arena object (its
/// vtable and arena), which `list`'s first words stand for here.
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
#[layout(size = 0x30)]
pub struct NameList {
	/// The template's part.
	#[hash(skip)]
	pub list: ArenaList<NameItem>,
	/// what add's item takes
	#[hash(skip)]
	pub name: Option<Vec<u8>>,
	#[hash(skip)]
	pub unknown_20: Word,
	pub tag: u32,
}

/// The choice grid's list of pictures, whose add's item takes the picture,
/// a copy of its caption, and its kind.
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct PictureList {
	/// The template's part.
	#[hash(skip)]
	pub list: ArenaList<PictureItem>,
	#[hash(skip)]
	pub picture: Option<SpriteRef>,
	#[hash(skip)]
	pub text: Option<Vec<u8>>,
	pub kind: u32,
}

impl ArenaObjectKind for NameItem {
	/// name_item_vtable, 0x006653d4
	const CLASS: Vtable = civ3_base::vtable!(name_item_vtable);
	/// The name list's add's item (0x00401130).
	const SIZE: u32 = 0x18;
	fn objects(es: &mut EngineState) -> &mut civ3_base::Arena<Self> {
		&mut es.name_items
	}
	fn base(&mut self) -> (&mut Vtable, &mut Option<ArenaRef>) {
		(&mut self.vtable, &mut self.arena)
	}
	fn destroy(es: &mut EngineState, object: Handle<Self>, flags: u32) {
		NameItem::destroy(es, object, flags)
	}
}

impl ListItem for NameItem {
	fn nodes(es: &mut EngineState) -> &mut civ3_base::Arena<ArenaListNode<Self>> {
		&mut es.name_nodes
	}
}

impl ArenaObjectKind for PictureItem {
	/// picture_item_vtable, 0x0066542c
	const CLASS: Vtable = civ3_base::vtable!(picture_item_vtable);
	/// The picture list's add's item (0x00401bf0).
	const SIZE: u32 = 0x20;
	fn objects(es: &mut EngineState) -> &mut civ3_base::Arena<Self> {
		&mut es.picture_items
	}
	fn base(&mut self) -> (&mut Vtable, &mut Option<ArenaRef>) {
		(&mut self.vtable, &mut self.arena)
	}
	fn destroy(es: &mut EngineState, object: Handle<Self>, flags: u32) {
		PictureItem::destroy(es, object, flags)
	}
}

impl ListItem for PictureItem {
	fn nodes(es: &mut EngineState) -> &mut civ3_base::Arena<ArenaListNode<Self>> {
		&mut es.picture_nodes
	}
}

#[cfg(test)]
mod layout_tests {
	use super::*;
	use civ3_base::layout::OriginalLayout;
	use civ3_base::original_offset;

	#[test]
	fn name_list_is_0x30() {
		assert_eq!(NameList::LAYOUT.size, 0x30);
		assert_eq!(original_offset!(NameList, "unknown_20"), 0x20);
		assert_eq!(original_offset!(NameList, "tag"), 0x24);
	}
}
