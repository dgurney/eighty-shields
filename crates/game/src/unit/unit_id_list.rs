//! A list of unit ids (`crate::unit_id_list`), its adds and its deleting
//! destructors. Its nodes are the list's own (`UnitIdList::nodes`), made
//! where the original's operator new makes them.

use crate::list_classes::{NodeStore, unit_id_node_vtable};
use crate::unit_id_list::{UnitIdList, UnitIdNode, UnitIdNodeRef};

/// A node of `id`, linked to none, in the list's nodes.
fn node(list: &mut UnitIdList, id: i32) -> UnitIdNodeRef {
	list.nodes.insert(UnitIdNode {
		vtable: unit_id_node_vtable,
		id,
		next: None,
		prev: None,
	})
}

impl UnitIdNode {
	/// Slot 0, its scalar deleting destructor: the node's destructor does
	/// nothing; with bit 0 it is freed from its list's nodes. The node.
	pub fn delete_with(
		nodes: &mut NodeStore<UnitIdNode>,
		node: UnitIdNodeRef,
		flags: u32,
	) -> UnitIdNodeRef {
		if flags & 1 != 0 {
			nodes.remove(node);
		}
		node
	}
}

impl UnitIdList {
	/// A node of `id` at the list's end (0x0047a780); gives the count.
	pub fn append(&mut self, id: i32) -> i32 {
		let list = self;
		let at = node(list, id);
		if let Some(last) = list.last {
			list.nodes[last].next = Some(at);
			list.nodes[at].prev = list.last;
			list.last = Some(at);
		} else {
			list.first = Some(at);
			list.last = Some(at);
		}
		list.count += 1;
		list.count
	}

	/// A node of `id` before the node `before`, or at the front where it is none
	/// or the first (0x004edd40); gives the count.
	pub fn insert(&mut self, id: i32, before: Option<UnitIdNodeRef>) -> i32 {
		let list = self;
		match before.and_then(|b| list.nodes[b].prev.map(|prev| (b, prev))) {
			Some((after, prev)) => {
				let at = node(list, id);
				list.nodes[prev].next = Some(at);
				list.nodes[at].prev = Some(prev);
				list.nodes[after].prev = Some(at);
				list.nodes[at].next = Some(after);
			}
			None => {
				let at = node(list, id);
				if let Some(first) = list.first {
					list.nodes[first].prev = Some(at);
					list.nodes[at].next = list.first;
					list.first = Some(at);
				} else {
					list.last = Some(at);
					list.first = Some(at);
				}
			}
		}
		list.count += 1;
		list.count
	}

	/// A node of `id` after `after`, where that has a next node, else at the
	/// end; gives the count.
	pub fn insert_after(&mut self, id: i32, after: Option<UnitIdNodeRef>) -> i32 {
		let list = self;
		match after.and_then(|a| list.nodes[a].next.map(|next| (a, next))) {
			Some((before, next)) => {
				let at = node(list, id);
				list.nodes[next].prev = Some(at);
				list.nodes[at].next = Some(next);
				list.nodes[before].next = Some(at);
				list.nodes[at].prev = Some(before);
			}
			None => {
				let at = node(list, id);
				if let Some(last) = list.last {
					list.nodes[last].next = Some(at);
					list.nodes[at].prev = list.last;
					list.last = Some(at);
				} else {
					list.first = Some(at);
					list.last = Some(at);
				}
			}
		}
		list.count += 1;
		list.count
	}

	/// Its nodes deleted and it emptied; the list, for bit 0, is its owner's
	/// to free.
	pub fn delete_with(&mut self, flags: u32) {
		let list = self;
		let mut cur = list.first;
		while let Some(node) = cur {
			let next = list.nodes[node].next;
			UnitIdNode::delete_with(&mut list.nodes, node, 1);
			cur = next;
		}
		list.first = None;
		list.last = None;
		list.count = 0;
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	fn ids(list: &UnitIdList) -> Vec<i32> {
		let mut out = Vec::new();
		let mut cur = list.first;
		while let Some(n) = cur {
			out.push(list.nodes[n].id);
			cur = list.nodes[n].next;
		}
		out
	}

	#[test]
	fn adds_link_as_the_original() {
		let mut list = UnitIdList::default();
		assert_eq!(list.append(1), 1);
		assert_eq!(list.append(2), 2);
		let first = list.first;
		let second = list.nodes[first.unwrap()].next;
		assert_eq!(list.insert(3, second), 3);
		assert_eq!(ids(&list), [1, 3, 2]);
		// Before the first, or none: at the front.
		list.insert(4, first);
		list.insert(5, None);
		assert_eq!(ids(&list), [5, 4, 1, 3, 2]);
		// After the last, or none: at the end; else after the node.
		let last = list.last;
		list.insert_after(6, last);
		list.insert_after(7, None);
		let second = list.nodes[list.first.unwrap()].next;
		list.insert_after(8, second);
		// Verify final list order in both directions.
		assert_eq!(ids(&list), [5, 4, 8, 1, 3, 2, 6, 7]);
		assert_eq!(list.count, 8);
		let mut back = Vec::new();
		let mut cur = list.last;
		while let Some(n) = cur {
			back.push(list.nodes[n].id);
			cur = list.nodes[n].prev;
		}
		assert_eq!(back, [7, 6, 2, 3, 1, 8, 4, 5]);
		list.delete_with(0);
		assert_eq!((list.first, list.last, list.count), (None, None, 0));
		assert!(list.nodes.is_empty());
	}
}
