//! The arena's objects' and the list template's classes: each class's
//! identity, its original vtable, and the methods called through it, each
//! the function its vtable's slot holds. The classes' identities are
//! their `CLASS` vtables (`ArenaObjectKind`) and the lists' `vtable`
//! fields, which their constructors write.

use civ3_base::{Handle, Vtable};

use crate::arena::ArenaRef;
use crate::arena_list::{ArenaList, ArenaListNode, ArenaObjectKind, ListItem};
use crate::flc::{PaletteList, PaletteListItem};
use crate::game::folded_methods::{method_noop_1, method_zero_1};
use crate::state::EngineState;
use crate::timer::Word;
use crate::ui::name_list::{NameItem, NameList, PictureItem, PictureList};

/// arena_object_vtable, 0x006653c8
pub const arena_object_class: Vtable = civ3_base::vtable!(arena_object_vtable);

/// The ArenaObject base's constructor: its vtable, and the arena of the
/// object being made (`object_arena`, then cleared) kept as its own.
pub fn arena_object_construct<T: ArenaObjectKind>(es: &mut EngineState, object: Handle<T>) {
	let arena = es.object_arena;
	let (vtable, own) = T::objects(es)[object].base();
	*vtable = arena_object_class;
	*own = arena;
	es.object_arena = None;
}

/// The ArenaObject base's destructor: its arena made the one being deleted
/// (`object_arena`).
pub fn arena_object_destruct<T: ArenaObjectKind>(es: &mut EngineState, object: Handle<T>) {
	let arena = *T::objects(es)[object].base().1;
	es.object_arena = arena;
}

/// The scalar deleting destructors' last part, once the object's
/// destructor has run: for bit 0 of `flags`, the object freed where it is
/// the heap's, that is where the arena its base's destructor left in
/// `object_arena` is none, and `object_arena` then cleared. The original
/// leaves an object of a memory arena in its block, which nothing reads
/// again; here it is taken out of `objects` either way, so that no value
/// outlives its object. Returns the object.
pub fn delete_arena_object<T>(
	object_arena: &mut Option<ArenaRef>,
	objects: &mut civ3_base::Arena<T>,
	object: Option<Handle<T>>,
	flags: u32,
	may_be_null: bool,
) -> Option<Handle<T>> {
	if flags & 1 != 0 && (object.is_some() || !may_be_null) {
		if let Some(object) = object {
			objects.remove(object);
		}
		*object_arena = None;
	}
	object
}

/// `delete_arena_object` of an object of the engine state's arena of its
/// kind.
pub fn delete_object<T: ArenaObjectKind>(
	es: &mut EngineState,
	object: Option<Handle<T>>,
	flags: u32,
	may_be_null: bool,
) -> Option<Handle<T>> {
	let mut object_arena = es.object_arena;
	let deleted = delete_arena_object(
		&mut object_arena,
		T::objects(es),
		object,
		flags,
		may_be_null,
	);
	es.object_arena = object_arena;
	deleted
}

/// The scalar deleting destructors' last part for an object whose place is
/// its owner's (a list in its control): `object_arena` cleared for bit 0
/// of `flags`, the owner's to free.
pub fn delete_owned_object(es: &mut EngineState, flags: u32) {
	if flags & 1 != 0 {
		es.object_arena = None;
	}
}

impl<Item: ListItem> ArenaListNode<Item> {
	/// The node's slot 0 (name_node_vtable, 0x006653e0, which every list's
	/// nodes share): its destructor, then `delete_arena_object`.
	pub fn destroy_node(es: &mut EngineState, node: Handle<ArenaListNode<Item>>, flags: u32) {
		arena_object_destruct(es, node);
		delete_object(es, Some(node), flags, true);
	}
}

/// The template's own slots, which every list's base vtable holds (its
/// vtable, and its virtual base's below): its fill makes nothing of an
/// item, and its free frees nothing. Its virtual base's slot 0 deletes the
/// list with its clear, which frees no item.
impl<Item: ListItem> ArenaList<Item> {
	pub fn fill_item(&mut self, item: Option<Handle<Item>>) -> u32 {
		method_zero_1(item_word(item))
	}

	pub fn free_item(&mut self, item: Option<Handle<Item>>) {
		method_noop_1(item_word(item));
	}

	/// The virtual base's slot 0: the list destroyed (its destructor), then
	/// `delete_arena_object` (the list's place is its owner's).
	pub fn destroy(&mut self, es: &mut EngineState, flags: u32) {
		self.destruct(es);
		es.object_arena = self.base_arena;
		delete_owned_object(es, flags);
	}
}

/// An item's pointer as the folded methods take it.
fn item_word<Item>(item: Option<Handle<Item>>) -> Word {
	item.map_or(Word::Integer(0), |item| Word::Object(item.cast()))
}

/// name_list_base_vtable, 0x006653c0, and name_list_base_vbase_vtable,
/// 0x006653bc
impl ArenaList<NameItem> {
	pub const list_class: Vtable = civ3_base::vtable!(name_list_base_vtable);
	pub const class_vtable: Vtable = civ3_base::vtable!(name_list_base_vbase_vtable);
}

/// name_list_base_vtable2, 0x00665424, and name_list_base_vbase_vtable2,
/// 0x00665420
impl ArenaList<PictureItem> {
	pub const list_class: Vtable = civ3_base::vtable!(name_list_base_vtable2);
	pub const class_vtable: Vtable = civ3_base::vtable!(name_list_base_vbase_vtable2);
}

/// palette_list_base_vtable, 0x0066540c, and
/// palette_list_base_virtual_vtable, 0x00665408
impl ArenaList<PaletteListItem> {
	pub const list_class: Vtable = civ3_base::vtable!(palette_list_base_vtable);
	pub const class_vtable: Vtable = civ3_base::vtable!(palette_list_base_virtual_vtable);
}

/// name_list_vtable, 0x00666224, and name_list_vbase_vtable, 0x00666220
impl NameList {
	pub const list_class: Vtable = civ3_base::vtable!(name_list_vtable);
	pub const class_vtable: Vtable = civ3_base::vtable!(name_list_vbase_vtable);
}

/// choice_grid_names_vtable, 0x006718a4, and
/// choice_grid_names_vbase_vtable, 0x006718a0
impl PictureList {
	pub const list_class: Vtable = civ3_base::vtable!(choice_grid_names_vtable);
	pub const class_vtable: Vtable = civ3_base::vtable!(choice_grid_names_vbase_vtable);
}

/// palette_list_vtable, 0x006711b8, and palette_list_virtual_vtable,
/// 0x006711b4
impl PaletteList {
	pub const list_class: Vtable = civ3_base::vtable!(palette_list_vtable);
	pub const class_vtable: Vtable = civ3_base::vtable!(palette_list_virtual_vtable);

	/// Its virtual base's slot 0: its scalar deleting destructor.
	pub fn destroy(es: &mut EngineState, flags: u32) {
		PaletteList::scalar_deleting_destructor(es, flags);
	}
}

#[cfg(test)]
mod tests {
	use super::*;
	use crate::list_template::{add, make};

	#[test]
	fn objects_keep_the_arena_they_were_made_in() {
		let mut es = EngineState::new();
		let mut made = crate::arena::Arena::new();
		made.resize(0x100);
		let arena = es.arenas.insert(made);
		let item = make::<NameItem>(&mut es, Some(arena)).unwrap();
		assert_eq!(es.object_arena, None);
		assert_eq!(es.name_items[item].arena, Some(arena));
		assert_eq!(es.name_items[item].vtable, NameItem::CLASS);
		assert_eq!(es.arenas[arena].free, 0x100 - 0x18);
		let heap = make::<NameItem>(&mut es, None).unwrap();
		assert_eq!(es.name_items[heap].arena, None);

		let mut list = ArenaList::<NameItem>::default();
		assert_eq!(add(&mut es, &mut list, 7, |_, _| 0), 0);
		assert_eq!(add(&mut es, &mut list, 8, |_, _| 0), 0);
		assert_eq!((list.count, list.index), (2, 1));
		let first = list.first.unwrap();
		assert_eq!(
			es.name_nodes[first].vtable,
			ArenaListNode::<NameItem>::CLASS
		);
		assert_eq!(es.name_nodes.len(), 2);
		list.destroy(&mut es, 1);
		assert_eq!((es.name_nodes.len(), es.name_items.len()), (0, 2));
		assert_eq!((list.count, list.first), (0, None));
	}
}
