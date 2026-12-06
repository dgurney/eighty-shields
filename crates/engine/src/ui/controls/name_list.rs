//! The name list's methods, the picture list's add, and the arena
//! objects' and items' slot 0. The compiler inlines some of them (the
//! count, the staged add, the cursor's id and name), whose callers call
//! them as functions. A name list lives in its control; its nodes and
//! items in the engine state.

use civ3_base::Handle;
use civ3_base::crt::strings::compare_ignoring_case;
use civ3_base::x86::wrapping_abs;

use crate::arena::ArenaRef;
use crate::arena_list::ArenaObjectKind;
use crate::arena_list_classes::{arena_object_destruct, delete_object, delete_owned_object};
use crate::flc::PaletteListItem;
use crate::list_template;
use crate::state::EngineState;
use crate::text::text_list::fill_picture;
use crate::timer::Word;
use crate::ui::name_list::{NameItem, NameList, NameNode, PictureItem, PictureList};

/// The cursor at index `k` (from the end for a negative one), as
/// `NameList::seek`, inlined where `add_first` calls it.
fn seek_index(list: &mut NameList, nodes: &civ3_base::Arena<NameNode>, k: i32) -> bool {
	let count = list.list.count;
	if k > count - 1 {
		return false;
	}
	list.list.cursor = list.list.first;
	if k >= 0 {
		for _ in 0..k {
			list.list.cursor = nodes[cursor(list)].next;
		}
		list.list.index = k;
		return true;
	}
	let back = -k;
	if back > count {
		return false;
	}
	for _ in 0..back {
		list.list.cursor = nodes[cursor(list)].prev;
	}
	list.list.index = count + k;
	true
}

fn cursor(list: &NameList) -> Handle<NameNode> {
	list.list.cursor.expect("the list has a cursor")
}

/// The ids and items of the nodes at `a` and `b` swapped (name_list_swap).
fn swap(list: &mut NameList, es: &mut EngineState, a: i32, b: i32) -> i32 {
	if list.seek(es, a) == 0 {
		return 0;
	}
	let x = cursor(list);
	if list.seek(es, b) == 0 {
		return 0;
	}
	let y = cursor(list);
	swap_nodes(&mut es.name_nodes, x, y);
	1
}

/// Two nodes' ids swapped as the original xors them (which zeroes the id
/// of a node swapped with itself), and their items.
fn swap_nodes(nodes: &mut civ3_base::Arena<NameNode>, x: Handle<NameNode>, y: Handle<NameNode>) {
	nodes[x].id ^= nodes[y].id;
	nodes[y].id ^= nodes[x].id;
	nodes[x].id ^= nodes[y].id;
	let item = nodes[x].item;
	nodes[x].item = nodes[y].item;
	nodes[y].item = item;
}

/// strcmp's order of two names: as their bytes compare, unsigned.
fn strcmp(left: &[u8], right: &[u8]) -> i32 {
	match left.cmp(right) {
		std::cmp::Ordering::Less => -1,
		std::cmp::Ordering::Equal => 0,
		std::cmp::Ordering::Greater => 1,
	}
}

/// The name list's slot 4: an item's name freed where the list, of the
/// arena `arena`, has none.
fn free_name(es: &mut EngineState, arena: Option<ArenaRef>, item: Option<Handle<NameItem>>) {
	let item = item.expect("a name list's node has an item");
	let item = &mut es.name_items[item];
	if item.name.is_some() && arena.is_none() {
		item.name = None;
	}
}

/// The name list's slot 0: the item's fill from the staged fields (its
/// name a copy, in the list's arena if it has one; 4 if none is made).
fn fill_name(
	es: &mut EngineState,
	item: Handle<NameItem>,
	arena: Option<ArenaRef>,
	name: Option<&[u8]>,
	unknown_20: Word,
	tag: u32,
) -> u32 {
	if let Some(name) = name {
		let size = name.len() as u32 + 1;
		if let Some(arena) = arena
			&& es.arenas[arena].alloc(size as i32).is_none()
		{
			es.name_items[item].name = None;
			return 4;
		}
		es.name_items[item].name = Some(name.to_vec());
	}
	let Word::Integer(unknown_8) = unknown_20 else {
		unreachable!("a name list's unknown_20 is a number")
	};
	let item = &mut es.name_items[item];
	item.unknown_8 = unknown_8;
	item.tag = tag;
	0
}

impl NameList {
	/// The clear: each node's item given to the list's slot 4 (its free),
	/// then each item and node deleted through its arena base; the list
	/// then empty. A list with no first node is left as it is.
	pub fn clear_names(&mut self, es: &mut EngineState) {
		let arena = self.list.arena;
		self.list.clear(es, |es, item| free_name(es, arena, item));
	}

	/// 0x00401540: the cursor's node taken out: its item given to the
	/// list's slot 4 and deleted, the node deleted, the cursor on to the
	/// next node.
	pub fn remove_cursor(&mut self, es: &mut EngineState) {
		if self.list.first.is_none() {
			return;
		}
		let at = cursor(self);
		let (next, prev) = {
			let node = &es.name_nodes[at];
			(node.next.expect("a circle"), node.prev.expect("a circle"))
		};
		es.name_nodes[next].prev = Some(prev);
		es.name_nodes[prev].next = Some(next);
		let node = cursor(self);
		let next = es.name_nodes[node].next;
		if Some(node) == self.list.first {
			self.list.first = next;
		}
		self.list.cursor = next;
		let item = es.name_nodes[node].item;
		self.free_item(es, item);
		if let Some(item) = item {
			NameItem::destroy(es, item, 1);
		}
		es.name_nodes[node].item = None;
		NameNode::destroy_node(es, node, 1);
		let count = self.list.count - 1;
		self.list.count = count;
		if count == 0 {
			self.list.first = None;
		}
		if self.list.index > count - 1 {
			self.list.index = count - 1;
		}
	}

	/// The destructor: the list's clear, then its template's destructor and
	/// its arena base's, which makes the list's arena the one being deleted.
	pub fn destruct(&mut self, es: &mut EngineState) {
		self.clear_names(es);
		self.list.index = 0;
		self.list.destruct(es);
		es.object_arena = self.list.base_arena;
	}

	/// The count.
	pub fn item_count(&self) -> i32 {
		self.list.count
	}

	/// The cursor at index `at` (from the end for a negative one), with the
	/// index of its node: 1, or 0 where the list is too short.
	pub fn seek(&mut self, es: &EngineState, at: i32) -> i32 {
		let count = self.list.count;
		if at > count - 1 {
			return 0;
		}
		self.list.cursor = self.list.first;
		if at < 0 {
			// The original's cdq/xor/sub magnitude, where INT32_MIN stays
			// negative.
			let back = wrapping_abs(at);
			if back > count {
				return 0;
			}
			for _ in 0..back {
				self.list.cursor = es.name_nodes[cursor(self)].prev;
			}
			self.list.index = at + count;
		} else {
			for _ in 0..at {
				self.list.cursor = es.name_nodes[cursor(self)].next;
			}
			self.list.index = at;
		}
		1
	}

	/// The cursor on to the next node (back to index 0 past the last), and
	/// that node's item; none for an empty list.
	pub fn next(&mut self, es: &EngineState) -> Option<Handle<NameItem>> {
		self.list.first?;
		self.list.advance(&es.name_nodes);
		es.name_nodes[cursor(self)].item
	}

	/// The cursor's id, or 0 for an empty list.
	pub fn cursor_id(&self, es: &EngineState) -> i32 {
		if self.list.first.is_some() {
			es.name_nodes[cursor(self)].id
		} else {
			0
		}
	}

	/// The cursor's name, or none for an empty list.
	pub fn cursor_name<'a>(&self, es: &'a EngineState) -> Option<&'a [u8]> {
		self.list.first?;
		let item = self.list.current(&es.name_nodes)?;
		es.name_items[item].name.as_deref()
	}

	/// An item of `name`, `id`, `unknown_20` and `tag` added, as the staged
	/// fields take it: add's result. Inlined in the original.
	pub fn add_named(
		&mut self,
		es: &mut EngineState,
		name: &[u8],
		id: i32,
		unknown_20: u32,
		tag: u32,
	) -> i32 {
		self.name = Some(name.to_vec());
		self.unknown_20 = Word::Integer(unknown_20);
		self.tag = tag;
		self.add(es, id) as i32
	}

	/// The list sorted by name, a selection sort that swaps nodes' places
	/// (name_list_swap): without case for `mode` 1 (the host's strcasecmp,
	/// which folds ASCII only), else by strcmp.
	pub fn sort(&mut self, es: &mut EngineState, mode: i32) {
		let mut i = 0;
		while i < self.list.count - 1 {
			self.seek(es, i);
			let mut best = self.cursor_name(es).map(<[u8]>::to_vec);
			let mut best_at = i;
			for _ in i + 1..self.list.count {
				let name = match self.next(es) {
					Some(_) => {
						let item = self.list.current(&es.name_nodes).expect("an item");
						es.name_items[item].name.clone()
					}
					None => None,
				};
				// An item without a name sorts as an empty one, where the
				// original compares through its null name and faults.
				let left = name.as_deref().unwrap_or_default();
				let right = best.as_deref().unwrap_or_default();
				let order = if mode == 1 {
					compare_ignoring_case(left, right)
				} else {
					strcmp(left, right)
				};
				if order < 0 {
					best = self.cursor_name(es).map(<[u8]>::to_vec);
					best_at = self.list.index;
				}
			}
			if best_at != i {
				swap(self, es, best_at, i);
			}
			i += 1;
		}
	}

	pub fn add(&mut self, es: &mut EngineState, id: i32) -> u32 {
		let (arena, unknown_20, tag) = (self.list.arena, self.unknown_20, self.tag);
		let name = self.name.clone();
		list_template::add(es, &mut self.list, id as u32, |es, item| {
			fill_name(es, item, arena, name.as_deref(), unknown_20, tag)
		})
	}

	/// 0x0061b850: an item of `text`, `id`, `metadata` and `tag` added, and
	/// the nodes' ids and items then rotated, the new one first.
	pub fn add_first(
		&mut self,
		es: &mut EngineState,
		text: &[u8],
		id: i32,
		metadata: u32,
		tag: u32,
	) -> u32 {
		self.name = Some(text.to_vec());
		self.unknown_20 = Word::Integer(metadata);
		self.tag = tag;
		let result = self.add(es, id);
		if result != 0 {
			return result;
		}
		let mut slot = self.list.count;
		let mut i = self.list.count - 1;
		while i > 0 {
			if seek_index(self, &es.name_nodes, i) {
				let count = self.list.count;
				let j = slot % count;
				let a = cursor(self);
				if seek_index(self, &es.name_nodes, j) {
					let b = cursor(self);
					swap_nodes(&mut es.name_nodes, a, b);
				}
			}
			i -= 1;
			slot -= 1;
		}
		0
	}

	/// The item's fill from the staged fields (its name a copy, in the
	/// list's arena if it has one; 4 if none is made).
	pub fn fill_item(&mut self, es: &mut EngineState, item: Option<Handle<NameItem>>) -> u32 {
		let item = item.expect("a name list's fill has an item");
		fill_name(
			es,
			item,
			self.list.arena,
			self.name.as_deref(),
			self.unknown_20,
			self.tag,
		)
	}

	/// The free of an item's name where the list has no arena.
	pub fn free_item(&mut self, es: &mut EngineState, item: Option<Handle<NameItem>>) {
		free_name(es, self.list.arena, item);
	}

	/// Its virtual base's slot 0: the scalar deleting destructor (the list's
	/// place is its control's).
	pub fn destroy(&mut self, es: &mut EngineState, flags: u32) {
		self.destruct(es);
		delete_owned_object(es, flags);
	}
}

impl PictureList {
	pub fn add(&mut self, es: &mut EngineState, id: u32) -> u32 {
		let (arena, picture, kind) = (self.list.arena, self.picture, self.kind);
		let text = self.text.clone();
		list_template::add(es, &mut self.list, id, |es, item| {
			fill_picture(es, item, arena, picture, text.as_deref(), kind)
		})
	}
}

/// The ArenaObject base's slot 0: the object's destructor, then
/// `delete_arena_object`.
pub fn arena_object_destroy<T: ArenaObjectKind>(
	es: &mut EngineState,
	object: Handle<T>,
	flags: u32,
) {
	arena_object_destruct(es, object);
	delete_object(es, Some(object), flags, false);
}

impl NameItem {
	/// Its slot 0: its destructor (its base's), then `delete_arena_object`.
	/// Its name is the list's slot 4's to free.
	pub fn destroy(es: &mut EngineState, item: Handle<NameItem>, flags: u32) {
		arena_object_destruct(es, item);
		delete_object(es, Some(item), flags, true);
	}
}

impl PictureItem {
	pub fn destroy(es: &mut EngineState, item: Handle<PictureItem>, flags: u32) {
		arena_object_destruct(es, item);
		delete_object(es, Some(item), flags, true);
	}
}

impl PaletteListItem {
	pub fn destroy(es: &mut EngineState, item: Handle<PaletteListItem>, flags: u32) {
		arena_object_destruct(es, item);
		delete_object(es, Some(item), flags, true);
	}
}

#[cfg(test)]
mod tests {
	use super::*;
	use crate::arena::Arena;
	use crate::testing::shown;
	use std::fmt::Write as _;

	fn print(es: &EngineState, list: &mut NameList, o: &mut String) {
		write!(
			o,
			"list count {} index {}:",
			list.item_count(),
			list.list.index
		)
		.unwrap();
		for k in 0..list.item_count() {
			list.seek(es, k);
			write!(o, " {}={}", list.cursor_id(es), shown(list.cursor_name(es))).unwrap();
		}
		writeln!(o).unwrap();
	}

	/// Verifies name list additions, seeks, sorts, and removals.
	#[test]
	fn lists_as_the_cpp() {
		let mut es = EngineState::new();
		let mut o = String::new();
		let mut list = NameList::default();
		let names: [&[u8]; 6] = [b"delta", b"Alpha", b"charlie", b"bravo", b"Echo", b"alpha"];
		for (k, name) in names.iter().enumerate() {
			let added = list.add_named(&mut es, name, 10 + k as i32, k as u32 * 3, 100 + k as u32);
			writeln!(o, "add {added}").unwrap();
		}
		print(&es, &mut list, &mut o);
		for at in [-1, -6] {
			let found = list.seek(&es, at);
			writeln!(
				o,
				"seek {at}: {found} {} {}",
				list.list.index,
				list.cursor_id(&es)
			)
			.unwrap();
		}
		for at in [-7, 6] {
			let found = list.seek(&es, at);
			writeln!(o, "seek {at}: {found} {}", list.list.index).unwrap();
		}
		list.seek(&es, 4);
		let item = list.next(&es).unwrap();
		let item = &es.name_items[item];
		writeln!(
			o,
			"next: {} {} {} {}",
			list.list.index,
			shown(item.name.as_deref()),
			item.unknown_8,
			item.tag
		)
		.unwrap();
		let item = list.next(&es).unwrap();
		writeln!(
			o,
			"next: {} {}",
			list.list.index,
			shown(es.name_items[item].name.as_deref())
		)
		.unwrap();
		list.sort(&mut es, 1);
		print(&es, &mut list, &mut o);
		list.sort(&mut es, 0);
		print(&es, &mut list, &mut o);
		list.seek(&es, 2);
		list.remove_cursor(&mut es);
		print(&es, &mut list, &mut o);
		list.seek(&es, -1);
		list.remove_cursor(&mut es);
		print(&es, &mut list, &mut o);
		writeln!(
			o,
			"add_first {}",
			list.add_first(&mut es, b"first", 99, 7, 8)
		)
		.unwrap();
		print(&es, &mut list, &mut o);
		writeln!(
			o,
			"add_first {}",
			list.add_first(&mut es, b"again", 98, 7, 8)
		)
		.unwrap();
		print(&es, &mut list, &mut o);
		list.seek(&es, 0);
		for _ in 0..6 {
			list.remove_cursor(&mut es);
		}
		print(&es, &mut list, &mut o);
		let none = list.next(&es).is_none();
		writeln!(o, "empty next: {none} id {}", list.cursor_id(&es)).unwrap();
		list.add_named(&mut es, b"solo", 1, 0, 0);
		print(&es, &mut list, &mut o);
		list.clear_names(&mut es);
		print(&es, &mut list, &mut o);
		assert_eq!(
			o,
			"add 0\nadd 0\nadd 0\nadd 0\nadd 0\nadd 0\n\
			list count 6 index 5: 10=delta 11=Alpha 12=charlie 13=bravo 14=Echo 15=alpha\n\
			seek -1: 1 5 15\nseek -6: 1 0 10\nseek -7: 0 0\nseek 6: 0 0\n\
			next: 5 alpha 15 105\nnext: 0 delta\n\
			list count 6 index 4: 11=Alpha 15=alpha 13=bravo 12=charlie 10=delta 14=Echo\n\
			list count 6 index 4: 11=Alpha 14=Echo 15=alpha 13=bravo 12=charlie 10=delta\n\
			list count 5 index 2: 11=Alpha 14=Echo 13=bravo 12=charlie 10=delta\n\
			list count 4 index 3: 11=Alpha 14=Echo 13=bravo 12=charlie\n\
			add_first 0\nlist count 5 index 2: 99=first 11=Alpha 14=Echo 13=bravo 12=charlie\n\
			add_first 0\nlist count 6 index 2: 98=again 99=first 11=Alpha 14=Echo 13=bravo 12=charlie\n\
			list count 0 index -1:\nempty next: true id 0\nlist count 1 index 0: 1=solo\n\
			list count 0 index 0:\n"
		);
		assert_eq!((es.name_items.len(), es.name_nodes.len()), (0, 0));

		// A list of an arena: its names in the arena, its nodes and items
		// made there, of their original sizes.
		let mut arena = Arena::new();
		arena.resize(0x1000);
		let arena = es.arenas.insert(arena);
		let mut in_arena = NameList::default();
		in_arena.list.arena = Some(arena);
		for (k, name) in names[..4].iter().enumerate() {
			in_arena.add_named(&mut es, name, k as i32, 0, 0);
		}
		let mut o = String::new();
		print(&es, &mut in_arena, &mut o);
		assert_eq!(
			o,
			"list count 4 index 3: 0=delta 1=Alpha 2=charlie 3=bravo\n"
		);
		assert_eq!(es.arenas[arena].free, 0x1000 - 4 * (0x1c + 0x18) - 26);
		in_arena.destroy(&mut es, 1);
		assert_eq!(es.name_items.len(), 0);
	}

	/// Items without a name, which a list's add makes where its staged name
	/// is none, sort as empty names.
	#[test]
	fn nameless_items_sort_first() {
		let mut es = EngineState::new();
		let mut list = NameList::default();
		list.add_named(&mut es, b"beta", 1, 0, 0);
		list.name = None;
		list.add(&mut es, 2);
		list.add_named(&mut es, b"alpha", 3, 0, 0);
		list.sort(&mut es, 1);
		let ids: Vec<i32> = (0..3)
			.map(|k| {
				list.seek(&es, k);
				list.cursor_id(&es)
			})
			.collect();
		assert_eq!(ids, [2, 3, 1]);
		list.destroy(&mut es, 1);
	}
}
