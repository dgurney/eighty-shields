//! The name list's methods and the picture list's add. The compiler inlines some of them (the
//! count, the staged add, the cursor's id and name), whose callers call
//! them as functions. A name list lives in its control; its nodes and
//! items in the engine state.

use civ3_base::Handle;
use civ3_base::crt::strings::compare_ignoring_case;
use civ3_base::x86::wrapping_abs;

use crate::arena::ArenaRef;
use crate::arena_list::ArenaObjectKind;
use crate::list_template;
use crate::state::EngineState;
use crate::text::text_list::fill_picture;
use crate::timer::Word;
use crate::ui::name_list::{NameItem, NameList, NameNode, PictureList};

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

/// The ids and items of the nodes at `a` and `b` swapped (name_list_swap),
/// where the list has both.
fn swap(list: &mut NameList, es: &mut EngineState, a: i32, b: i32) {
	if list.seek(es, a) == 0 {
		return;
	}
	let x = cursor(list);
	if list.seek(es, b) == 0 {
		return;
	}
	let y = cursor(list);
	swap_nodes(&mut es.name_nodes, x, y);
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

/// The name list's slot 4: an item's name freed where the list, of the
/// arena `arena`, has none.
fn free_name(es: &mut EngineState, arena: Option<ArenaRef>, item: Option<Handle<NameItem>>) {
	let item = item.expect("a name list's node has an item");
	if arena.is_none() {
		es.name_items[item].name = None;
	}
}

/// The name list's slot 0: the item's fill from the staged fields (its
/// name a copy, in the list's arena if it has one; none, and nothing else
/// filled, where the arena has no room).
fn fill_name(
	es: &mut EngineState,
	item: Handle<NameItem>,
	arena: Option<ArenaRef>,
	name: Option<&[u8]>,
	pending_metadata: Word,
	tag: u32,
) {
	if let Some(name) = name {
		if let Some(arena) = arena
			&& es.arenas[arena].alloc(name.len() as i32 + 1).is_none()
		{
			es.name_items[item].name = None;
			return;
		}
		es.name_items[item].name = Some(name.to_vec());
	}
	let Word::Integer(metadata) = pending_metadata else {
		unreachable!("a name list's pending metadata is a number")
	};
	let item = &mut es.name_items[item];
	item.metadata = metadata;
	item.tag = tag;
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
		let node = cursor(self);
		let (next, prev) = {
			let node = &es.name_nodes[node];
			(node.next.expect("a circle"), node.prev.expect("a circle"))
		};
		es.name_nodes[next].prev = Some(prev);
		es.name_nodes[prev].next = Some(next);
		if Some(node) == self.list.first {
			self.list.first = Some(next);
		}
		self.list.cursor = Some(next);
		let item = es.name_nodes[node].item;
		self.free_item(es, item);
		if let Some(item) = item {
			NameItem::destroy(es, item);
		}
		es.name_nodes[node].item = None;
		NameNode::destroy(es, node);
		let count = self.list.count - 1;
		self.list.count = count;
		if count == 0 {
			self.list.first = None;
		}
		self.list.index = self.list.index.min(count - 1);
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

	/// An item of `name`, `id`, `metadata`, and `tag` added, as the staged
	/// fields take it: add's result. Inlined in the original.
	pub fn add_named(
		&mut self,
		es: &mut EngineState,
		name: &[u8],
		id: i32,
		metadata: u32,
		tag: u32,
	) {
		self.name = Some(name.to_vec());
		self.pending_metadata = Word::Integer(metadata);
		self.tag = tag;
		self.add(es, id);
	}

	/// The list sorted by name, a selection sort that swaps nodes' places
	/// (name_list_swap): without case for `mode` 1 (the host's strcasecmp,
	/// which folds ASCII only), else by strcmp.
	pub fn sort(&mut self, es: &mut EngineState, mode: i32) {
		for i in 0..self.list.count - 1 {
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
				let before = if mode == 1 {
					compare_ignoring_case(left, right) < 0
				} else {
					left < right
				};
				if before {
					best = self.cursor_name(es).map(<[u8]>::to_vec);
					best_at = self.list.index;
				}
			}
			if best_at != i {
				swap(self, es, best_at, i);
			}
		}
	}

	pub fn add(&mut self, es: &mut EngineState, id: i32) {
		let (arena, pending_metadata, tag) = (self.list.arena, self.pending_metadata, self.tag);
		let name = self.name.clone();
		list_template::add(es, &mut self.list, id as u32, |es, item| {
			fill_name(es, item, arena, name.as_deref(), pending_metadata, tag)
		});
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
	) {
		self.name = Some(text.to_vec());
		self.pending_metadata = Word::Integer(metadata);
		self.tag = tag;
		self.add(es, id);
		let count = self.list.count;
		for i in (1..count).rev() {
			if seek_index(self, &es.name_nodes, i) {
				let a = cursor(self);
				if seek_index(self, &es.name_nodes, (i + 1) % count) {
					let b = cursor(self);
					swap_nodes(&mut es.name_nodes, a, b);
				}
			}
		}
	}

	/// The free of an item's name where the list has no arena.
	pub fn free_item(&mut self, es: &mut EngineState, item: Option<Handle<NameItem>>) {
		free_name(es, self.list.arena, item);
	}
}

impl PictureList {
	pub fn add(&mut self, es: &mut EngineState, id: u32) {
		let (arena, picture, kind) = (self.list.arena, self.picture, self.kind);
		let text = self.text.clone();
		list_template::add(es, &mut self.list, id, |es, item| {
			fill_picture(es, item, arena, picture, text.as_deref(), kind)
		});
	}
}

#[cfg(test)]
mod tests {
	use super::*;
	use crate::arena::Arena;
	use crate::testing::shown;
	use std::fmt::Write as _;

	fn print(es: &EngineState, list: &mut NameList, output: &mut String) {
		write!(
			output,
			"list count {} index {}:",
			list.item_count(),
			list.list.index
		)
		.unwrap();
		for k in 0..list.item_count() {
			list.seek(es, k);
			write!(
				output,
				" {}={}",
				list.cursor_id(es),
				shown(list.cursor_name(es))
			)
			.unwrap();
		}
		writeln!(output).unwrap();
	}

	/// Verifies name list additions, seeks, sorts, and removals.
	#[test]
	fn name_list_operations() {
		let mut es = EngineState::new();
		let mut output = String::new();
		let mut list = NameList::default();
		let names: [&[u8]; 6] = [b"delta", b"Alpha", b"charlie", b"bravo", b"Echo", b"alpha"];
		for (k, name) in names.iter().enumerate() {
			list.add_named(&mut es, name, 10 + k as i32, k as u32 * 3, 100 + k as u32);
		}
		print(&es, &mut list, &mut output);
		for at in [-1, -6] {
			let found = list.seek(&es, at);
			writeln!(
				output,
				"seek {at}: {found} {} {}",
				list.list.index,
				list.cursor_id(&es)
			)
			.unwrap();
		}
		for at in [-7, 6] {
			let found = list.seek(&es, at);
			writeln!(output, "seek {at}: {found} {}", list.list.index).unwrap();
		}
		list.seek(&es, 4);
		let item = list.next(&es).unwrap();
		let item = &es.name_items[item];
		writeln!(
			output,
			"next: {} {} {} {}",
			list.list.index,
			shown(item.name.as_deref()),
			item.metadata,
			item.tag
		)
		.unwrap();
		let item = list.next(&es).unwrap();
		writeln!(
			output,
			"next: {} {}",
			list.list.index,
			shown(es.name_items[item].name.as_deref())
		)
		.unwrap();
		list.sort(&mut es, 1);
		print(&es, &mut list, &mut output);
		list.sort(&mut es, 0);
		print(&es, &mut list, &mut output);
		list.seek(&es, 2);
		list.remove_cursor(&mut es);
		print(&es, &mut list, &mut output);
		list.seek(&es, -1);
		list.remove_cursor(&mut es);
		print(&es, &mut list, &mut output);
		list.add_first(&mut es, b"first", 99, 7, 8);
		print(&es, &mut list, &mut output);
		list.add_first(&mut es, b"again", 98, 7, 8);
		print(&es, &mut list, &mut output);
		list.seek(&es, 0);
		for _ in 0..6 {
			list.remove_cursor(&mut es);
		}
		print(&es, &mut list, &mut output);
		let none = list.next(&es).is_none();
		writeln!(output, "empty next: {none} id {}", list.cursor_id(&es)).unwrap();
		list.add_named(&mut es, b"solo", 1, 0, 0);
		print(&es, &mut list, &mut output);
		list.clear_names(&mut es);
		print(&es, &mut list, &mut output);
		assert_eq!(
			output,
			"list count 6 index 5: 10=delta 11=Alpha 12=charlie 13=bravo 14=Echo 15=alpha\n\
			seek -1: 1 5 15\nseek -6: 1 0 10\nseek -7: 0 0\nseek 6: 0 0\n\
			next: 5 alpha 15 105\nnext: 0 delta\n\
			list count 6 index 4: 11=Alpha 15=alpha 13=bravo 12=charlie 10=delta 14=Echo\n\
			list count 6 index 4: 11=Alpha 14=Echo 15=alpha 13=bravo 12=charlie 10=delta\n\
			list count 5 index 2: 11=Alpha 14=Echo 13=bravo 12=charlie 10=delta\n\
			list count 4 index 3: 11=Alpha 14=Echo 13=bravo 12=charlie\n\
			list count 5 index 2: 99=first 11=Alpha 14=Echo 13=bravo 12=charlie\n\
			list count 6 index 2: 98=again 99=first 11=Alpha 14=Echo 13=bravo 12=charlie\n\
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
		let mut output = String::new();
		print(&es, &mut in_arena, &mut output);
		assert_eq!(
			output,
			"list count 4 index 3: 0=delta 1=Alpha 2=charlie 3=bravo\n"
		);
		assert_eq!(es.arenas[arena].free, 0x1000 - 4 * (0x1c + 0x18) - 26);
		in_arena.destruct(&mut es);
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
		list.destruct(&mut es);
	}
}
