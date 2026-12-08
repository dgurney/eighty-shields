//! The arena's objects' and the list template's classes: each class's
//! identity, its original vtable, and the methods called through it, each
//! the function its vtable's slot holds. The classes' identities are
//! their `CLASS` vtables (`ArenaObjectKind`) and the lists' `vtable`
//! fields, which their constructors write.

use civ3_base::Vtable;

use crate::arena_list::ArenaList;
use crate::flc::{PaletteList, PaletteListItem};
use crate::ui::name_list::{NameItem, NameList, PictureItem, PictureList};

/// arena_object_vtable, 0x006653c8, which the ArenaObject base's
/// constructor writes before the derived class's constructor writes its own.
pub const ARENA_OBJECT_CLASS: Vtable = civ3_base::vtable!(ARENA_OBJECT_VTABLE);

/// name_list_base_vtable, 0x006653c0, and name_list_base_vbase_vtable,
/// 0x006653bc
impl ArenaList<NameItem> {
	pub const LIST_CLASS: Vtable = civ3_base::vtable!(NAME_LIST_BASE_VTABLE);
	pub const CLASS_VTABLE: Vtable = civ3_base::vtable!(NAME_LIST_BASE_VBASE_VTABLE);
}

/// name_list_base_vtable2, 0x00665424, and name_list_base_vbase_vtable2,
/// 0x00665420
impl ArenaList<PictureItem> {
	pub const LIST_CLASS: Vtable = civ3_base::vtable!(NAME_LIST_BASE_VTABLE2);
	pub const CLASS_VTABLE: Vtable = civ3_base::vtable!(NAME_LIST_BASE_VBASE_VTABLE2);
}

/// palette_list_base_vtable, 0x0066540c, and
/// palette_list_base_virtual_vtable, 0x00665408
impl ArenaList<PaletteListItem> {
	pub const LIST_CLASS: Vtable = civ3_base::vtable!(PALETTE_LIST_BASE_VTABLE);
	pub const CLASS_VTABLE: Vtable = civ3_base::vtable!(PALETTE_LIST_BASE_VIRTUAL_VTABLE);
}

/// name_list_vtable, 0x00666224, and name_list_vbase_vtable, 0x00666220
impl NameList {
	pub const LIST_CLASS: Vtable = civ3_base::vtable!(NAME_LIST_VTABLE);
	pub const CLASS_VTABLE: Vtable = civ3_base::vtable!(NAME_LIST_VBASE_VTABLE);
}

/// choice_grid_names_vtable, 0x006718a4, and
/// choice_grid_names_vbase_vtable, 0x006718a0
impl PictureList {
	pub const LIST_CLASS: Vtable = civ3_base::vtable!(CHOICE_GRID_NAMES_VTABLE);
	pub const CLASS_VTABLE: Vtable = civ3_base::vtable!(CHOICE_GRID_NAMES_VBASE_VTABLE);
}

/// palette_list_vtable, 0x006711b8, and palette_list_virtual_vtable,
/// 0x006711b4
impl PaletteList {
	pub const LIST_CLASS: Vtable = civ3_base::vtable!(PALETTE_LIST_VTABLE);
	pub const CLASS_VTABLE: Vtable = civ3_base::vtable!(PALETTE_LIST_VIRTUAL_VTABLE);
}

#[cfg(test)]
mod tests {
	use super::*;
	use crate::arena_list::{ArenaListNode, ArenaObjectKind};
	use crate::list_template::{add, make};
	use crate::state::EngineState;

	#[test]
	fn objects_keep_the_arena_they_were_made_in() {
		let mut es = EngineState::new();
		let mut made = crate::arena::Arena::new();
		made.resize(0x100);
		let arena = es.arenas.insert(made);
		let item = make::<NameItem>(&mut es, Some(arena));
		assert_eq!(es.object_arena, None);
		assert_eq!(es.name_items[item].arena, Some(arena));
		assert_eq!(es.name_items[item].vtable, NameItem::CLASS);
		assert_eq!(es.arenas[arena].free, 0x100 - 0x18);
		let heap = make::<NameItem>(&mut es, None);
		assert_eq!(es.name_items[heap].arena, None);

		let mut list = ArenaList::<NameItem>::default();
		assert_eq!(add(&mut es, &mut list, 7, |_, _| {}), 0);
		assert_eq!(add(&mut es, &mut list, 8, |_, _| {}), 0);
		assert_eq!((list.count, list.index), (2, 1));
		let first = list.first.unwrap();
		assert_eq!(
			es.name_nodes[first].vtable,
			ArenaListNode::<NameItem>::CLASS
		);
		assert_eq!(es.name_nodes.len(), 2);
		list.destruct(&mut es);
		assert_eq!((es.name_nodes.len(), es.name_items.len()), (0, 2));
		assert_eq!((list.count, list.first), (0, None));
	}
}
