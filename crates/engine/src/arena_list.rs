//! The engine's list template, of which the name, picture and palette lists
//! are instances: a circle of nodes, each holding an item. The lists, their
//! nodes and their items derive from ArenaObject and are made in a memory
//! arena or on the heap; in Rust the nodes and items of each kind are
//! values of an arena of the engine state, and a list holds their handles.
//!
//! The classes place the ArenaObject base fields first rather than modelling
//! the original's virtual-base layout (where ArenaObject sits after derived
//! fields, e.g. the name list's `pending_metadata` at 0x20), since no value hash
//! or save reaches them.

use civ3_base::layout::OriginalLayout;
use civ3_base::{Fields, Handle, Vtable};

use crate::arena::ArenaRef;
use crate::state::EngineState;

/// The base of objects that a memory arena can hold: its vtable, whose
/// slot 0 is the object's scalar deleting destructor, and the arena it was
/// made in, which its destructor makes the one being deleted
/// (`object_arena`).
#[derive(Fields, Clone, Copy, Debug, Default, PartialEq, Eq)]
#[save(none)]
pub struct ArenaObject {
	pub vtable: Vtable,
	#[hash(skip)]
	pub arena: Option<ArenaRef>,
}

/// A kind of arena object: where the engine state keeps the objects of the
/// kind, its ArenaObject base, and its slot 0.
pub trait ArenaObjectKind: Sized + Default + OriginalLayout + 'static {
	/// Its class's vtable, which its constructor writes.
	const CLASS: Vtable;
	/// The original's size of its object, which `operator new(size, arena)`
	/// takes from a memory arena: its fields and its virtual base's (the
	/// ArenaObject's vtable and arena), and the pointer to that base, which
	/// the class's Rust layout leaves out.
	const SIZE: u32;
	/// The engine state's arena of the kind's objects.
	fn objects(es: &mut EngineState) -> &mut civ3_base::Arena<Self>;
	/// Its ArenaObject base's vtable and arena.
	fn base(&mut self) -> (&mut Vtable, &mut Option<ArenaRef>);
	/// Slot 0 of its vtable, its scalar deleting destructor, which every
	/// caller asks to free the object: its base's destructor makes its arena
	/// the one being deleted (`object_arena`), and the delete frees it and
	/// clears that again. The original leaves an object of a memory arena in
	/// its block, which nothing reads again; here it is taken out of its
	/// arena either way, so that no value outlives its object.
	fn destroy(es: &mut EngineState, object: Handle<Self>) {
		Self::objects(es).remove(object);
		es.object_arena = None;
	}
}

/// A kind of item that a list's nodes hold.
pub trait ListItem: ArenaObjectKind {
	/// The engine state's arena of the nodes that hold items of the kind.
	fn nodes(es: &mut EngineState) -> &mut civ3_base::Arena<ArenaListNode<Self>>;
}

/// A node, in a circle through `next` and `prev`. Every list's nodes share
/// one vtable (name_node_vtable).
#[derive(Fields, Debug)]
#[save(none)]
pub struct ArenaListNode<Item: 'static> {
	pub vtable: Vtable,
	/// Its ArenaObject base's arena.
	#[hash(skip)]
	pub arena: Option<ArenaRef>,
	/// add's argument
	pub id: i32,
	#[hash(skip)]
	pub item: Option<Handle<Item>>,
	#[hash(skip)]
	pub next: Option<Handle<ArenaListNode<Item>>>,
	#[hash(skip)]
	pub prev: Option<Handle<ArenaListNode<Item>>>,
}
pub type ArenaListNodeRef<Item> = Handle<ArenaListNode<Item>>;

impl<Item> Default for ArenaListNode<Item> {
	fn default() -> Self {
		Self {
			vtable: Vtable::NONE,
			arena: None,
			id: 0,
			item: None,
			next: None,
			prev: None,
		}
	}
}

impl<Item> Clone for ArenaListNode<Item> {
	fn clone(&self) -> Self {
		Self {
			vtable: self.vtable,
			arena: self.arena,
			id: self.id,
			item: self.item,
			next: self.next,
			prev: self.prev,
		}
	}
}

impl<Item: ListItem> ArenaObjectKind for ArenaListNode<Item> {
	/// name_node_vtable, 0x006653e0, which every list's nodes share
	const CLASS: Vtable = civ3_base::vtable!(NAME_NODE_VTABLE);
	/// The lists' adds' first allocation (0x00401130, 0x004017e0,
	/// 0x00401bf0).
	const SIZE: u32 = 0x1c;
	fn objects(es: &mut EngineState) -> &mut civ3_base::Arena<Self> {
		Item::nodes(es)
	}
	fn base(&mut self) -> (&mut Vtable, &mut Option<ArenaRef>) {
		(&mut self.vtable, &mut self.arena)
	}
}

/// The list, with a cursor. Its add (`list_template::add`) makes a node with
/// the id it is given and an item, which the list's slot 0 fills from the
/// derived list's staged fields, and appends it; slot 4 frees what the fill
/// gave an item. The template's own slots fill nothing and free nothing.
#[derive(Fields, Debug)]
#[save(none)]
pub struct ArenaList<Item: 'static> {
	pub vtable: Vtable,
	/// Its ArenaObject base's arena, that the list was made in.
	#[hash(skip)]
	pub base_arena: Option<ArenaRef>,
	/// or null
	#[hash(skip)]
	pub first: Option<ArenaListNodeRef<Item>>,
	#[hash(skip)]
	pub cursor: Option<ArenaListNodeRef<Item>>,
	pub count: i32,
	/// the cursor's
	pub index: i32,
	/// that the nodes and items are made in, or null
	#[hash(skip)]
	pub arena: Option<ArenaRef>,
}

impl<Item> Clone for ArenaList<Item> {
	fn clone(&self) -> Self {
		Self {
			vtable: self.vtable,
			base_arena: self.base_arena,
			first: self.first,
			cursor: self.cursor,
			count: self.count,
			index: self.index,
			arena: self.arena,
		}
	}
}

impl<Item> Default for ArenaList<Item> {
	/// The template's constructor's own fields; its ArenaObject base's are
	/// the base constructor's.
	fn default() -> Self {
		Self {
			vtable: Vtable::NONE,
			base_arena: None,
			first: None,
			cursor: None,
			count: 0,
			index: 0,
			arena: None,
		}
	}
}

impl<Item: ListItem> ArenaList<Item> {
	/// The template's destructor's own part: the template's clear, which
	/// frees no item, and the cursor's index back to 0.
	pub fn destruct(&mut self, es: &mut EngineState) {
		self.clear(es, |_, _| {});
		self.index = 0;
	}

	pub fn at_cursor(&self) -> Option<ArenaListNodeRef<Item>> {
		self.cursor
	}

	/// The cursor's item, which a list with nodes has.
	pub fn current(&self, nodes: &civ3_base::Arena<ArenaListNode<Item>>) -> Option<Handle<Item>> {
		nodes[self.cursor.expect("the list has a cursor")].item
	}

	/// The cursor at the first node, where the list has one.
	pub fn rewind(&mut self) {
		if self.count > 0 {
			self.index = 0;
			self.cursor = self.first;
		}
	}

	/// The cursor at the next node, its index back to 0 past the last.
	pub fn advance(&mut self, nodes: &civ3_base::Arena<ArenaListNode<Item>>) {
		if self.first.is_none() {
			return;
		}
		self.cursor = nodes[self.cursor.expect("the list has a cursor")].next;
		self.index += 1;
		if self.index == self.count {
			self.index = 0;
		}
	}

	/// The clear: each node's item given to `free_item` (the list's slot 4,
	/// or for the destructors, which clear the list once they have made it
	/// the template's, the template's own, which frees nothing), then each
	/// item and node deleted through its arena base. A list with no first
	/// node stays as it is.
	pub fn clear(
		&mut self,
		es: &mut EngineState,
		mut free_item: impl FnMut(&mut EngineState, Option<Handle<Item>>),
	) {
		if self.first.is_none() {
			return;
		}
		for _ in 0..self.count {
			let node = self.first.expect("a list's node");
			let (next, item) = {
				let n = &Item::nodes(es)[node];
				(n.next, n.item)
			};
			self.cursor = next;
			free_item(es, item);
			if let Some(item) = item {
				Item::destroy(es, item);
			}
			Item::nodes(es)[node].item = None;
			ArenaListNode::destroy(es, node);
			self.first = self.cursor;
		}
		self.first = None;
		self.index = 0;
		self.count = 0;
	}
}

#[cfg(test)]
mod tests {
	use super::*;
	use crate::ui::name_list::NameItem;

	#[test]
	fn cursor_moves_round_the_circle() {
		let mut nodes = civ3_base::Arena::new();
		let a = nodes.insert(ArenaListNode::<NameItem>::default());
		let b = nodes.insert(ArenaListNode::<NameItem>::default());
		nodes[a].next = Some(b);
		nodes[b].next = Some(a);
		let mut list = ArenaList::<NameItem> {
			first: Some(a),
			count: 2,
			..ArenaList::default()
		};
		list.rewind();
		assert_eq!((list.cursor, list.index), (Some(a), 0));
		list.advance(&nodes);
		assert_eq!((list.cursor, list.index), (Some(b), 1));
		list.advance(&nodes);
		assert_eq!((list.cursor, list.index), (Some(a), 0));
	}
}
