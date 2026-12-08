//! The list template's add, which the name, picture and palette lists share;
//! and the node of an MSVC 6 std::list (`ListNode`, from the replay's
//! header), whose lists unit art and the replay keep.

use civ3_base::{Fields, Handle};

use crate::arena::ArenaRef;
use crate::arena_list::{ArenaList, ArenaListNode, ArenaObjectKind, ListItem};
use crate::memory::new_in_arena;
use crate::state::EngineState;

/// A node of an MSVC 6 std::list, whose head is a node without a value.
#[derive(Fields, Debug)]
#[save(none)]
pub struct ListNode<T: 'static> {
	/// 0x0
	#[hash(skip)]
	pub next: Option<ListNodeRef<T>>,
	/// 0x4
	#[hash(skip)]
	pub prev: Option<ListNodeRef<T>>,
	/// 0x8, the item's address
	#[hash(skip)]
	pub value: Option<Handle<T>>,
}
pub type ListNodeRef<T> = Handle<ListNode<T>>;

impl<T> Default for ListNode<T> {
	fn default() -> Self {
		Self {
			next: None,
			prev: None,
			value: None,
		}
	}
}

impl<T> Clone for ListNode<T> {
	fn clone(&self) -> Self {
		Self {
			next: self.next,
			prev: self.prev,
			value: self.value,
		}
	}
}

/// The item and node constructors inlined by add (0x004017e0 and
/// 0x00401130): an object made in `arena` (the heap for none), whose arena
/// object base keeps the arena it was made in, of its class's vtable. An
/// arena that cannot take it ends the process (`new_in_arena`).
pub fn make<T: ArenaObjectKind>(es: &mut EngineState, arena: Option<ArenaRef>) -> Handle<T> {
	new_in_arena(es, T::SIZE, arena);
	let object = T::objects(es).insert(T::default());
	let (vtable, own) = T::objects(es)[object].base();
	*vtable = T::CLASS;
	*own = arena;
	es.object_arena = None;
	object
}

/// A node of `id` and an item, made in the list's arena or else its
/// virtual base's, the node appended, and the item filled by the list's
/// slot 0 (`fill_item`): 0. The original answers 4 where making a node or
/// an item fails, which here ends the process first.
pub fn add<Item: ListItem>(
	es: &mut EngineState,
	list: &mut ArenaList<Item>,
	id: u32,
	fill_item: impl FnOnce(&mut EngineState, Handle<Item>),
) -> u32 {
	let arena = list.arena.or(list.base_arena);
	let node = make::<ArenaListNode<Item>>(es, arena);
	let nodes = Item::nodes(es);
	nodes[node].id = id as i32;
	if list.count == 0 {
		list.first = Some(node);
		nodes[node].next = Some(node);
		nodes[node].prev = Some(node);
	} else {
		let first = list.first.expect("a list with a count has a first node");
		let last = nodes[first].prev.expect("a list's nodes are in a circle");
		nodes[last].next = Some(node);
		nodes[node].prev = Some(last);
		nodes[node].next = Some(first);
		nodes[first].prev = Some(node);
	}
	list.cursor = Some(node);
	let item = make::<Item>(es, arena);
	Item::nodes(es)[node].item = Some(item);
	fill_item(es, item);
	list.index = list.count;
	list.count += 1;
	0
}
