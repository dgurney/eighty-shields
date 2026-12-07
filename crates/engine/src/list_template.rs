//! The list template's add, which the name, picture and palette lists share;
//! and the node of an MSVC 6 std::list (`ListNode`, from the replay's
//! header), whose lists unit art and the replay keep.

use civ3_base::{Fields, Handle};

use crate::arena::ArenaRef;
use crate::arena_list::{ArenaList, ArenaListNode, ArenaObjectKind, ListItem};
use crate::arena_list_classes::arena_object_construct;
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
/// object takes the arena it was made in.
pub fn make<T: ArenaObjectKind>(
	es: &mut EngineState,
	arena: Option<ArenaRef>,
) -> Option<Handle<T>> {
	new_in_arena(es, T::SIZE, arena)?;
	let object = T::objects(es).insert(T::default());
	arena_object_construct(es, object);
	*T::objects(es)[object].base().0 = T::CLASS;
	Some(object)
}

/// A node of `id` and an item, made in the list's arena or else its
/// virtual base's, the node appended, and the item filled by the list's
/// slot 0 (`fill_item`). If making a node or an item fails, add leaves the
/// list as far as it got. In particular, the old tail's next is written
/// before the null check.
pub fn add<Item: ListItem>(
	es: &mut EngineState,
	list: &mut ArenaList<Item>,
	id: u32,
	fill_item: impl FnOnce(&mut EngineState, Handle<Item>) -> u32,
) -> u32 {
	const OUT_OF_MEMORY: u32 = 4;
	let arena = |list: &ArenaList<Item>| {
		if list.arena.is_some() {
			list.arena
		} else {
			list.base_arena
		}
	};
	let empty = list.count == 0;
	let first = list.first;
	let made = make::<ArenaListNode<Item>>(es, arena(list));
	let node = if empty {
		list.first = made;
		let Some(node) = made else {
			return OUT_OF_MEMORY;
		};
		let n = &mut Item::nodes(es)[node];
		n.id = id as i32;
		n.next = Some(node);
		n.prev = Some(node);
		node
	} else {
		let nodes = Item::nodes(es);
		let first = first.expect("a list with a count has a first node");
		let last = nodes[first].prev.expect("a list's nodes are in a circle");
		nodes[last].next = made;
		let Some(node) = made else {
			return OUT_OF_MEMORY;
		};
		nodes[node].prev = Some(last);
		nodes[node].next = Some(first);
		nodes[first].prev = Some(node);
		list.cursor = Some(node);
		nodes[node].id = id as i32;
		node
	};
	let item = make::<Item>(es, arena(list));
	Item::nodes(es)[node].item = item;
	let Some(item) = item else {
		return OUT_OF_MEMORY;
	};
	fill_item(es, item);
	if empty {
		list.cursor = Some(node);
	}
	list.index = list.count;
	list.count += 1;
	0
}
