//! A list of unit ids (`crate::unit_id_list`), its adds, its emptying and
//! its node's deleting destructor. Its nodes are the list's own
//! (`UnitIdList::nodes`), made where the original's operator new makes them.

use crate::list_classes::{NodeStore, UNIT_ID_NODE_VTABLE};
use crate::unit_id_list::{UnitIdList, UnitIdNode, UnitIdNodeRef};

/// A node of `id`, linked to none, in the list's nodes.
fn node(list: &mut UnitIdList, id: i32) -> UnitIdNodeRef {
	list.nodes.insert(UnitIdNode {
		vtable: UNIT_ID_NODE_VTABLE,
		id,
		next: None,
		prev: None,
	})
}

impl UnitIdNode {
	/// Slot 0, its scalar deleting destructor: the node's destructor does
	/// nothing; where `free` it is freed from its list's nodes. The node.
	pub fn delete_with(
		nodes: &mut NodeStore<UnitIdNode>,
		node: UnitIdNodeRef,
		free: bool,
	) -> UnitIdNodeRef {
		if free {
			nodes.remove(node);
		}
		node
	}
}

impl UnitIdList {
	/// The node `at`, linked to none, put at the list's end.
	fn link_last(&mut self, at: UnitIdNodeRef) {
		if let Some(last) = self.last {
			self.nodes[last].next = Some(at);
			self.nodes[at].prev = Some(last);
		} else {
			self.first = Some(at);
		}
		self.last = Some(at);
	}

	/// A node of `id` at the list's end (0x0047a780); gives the count.
	pub fn insert_at_end(&mut self, id: i32) -> i32 {
		let at = node(self, id);
		self.link_last(at);
		self.count += 1;
		self.count
	}

	/// A node of `id` before the node `before`, or at the front where it is none
	/// or the first (0x004edd40); gives the count.
	pub fn insert_before(&mut self, id: i32, before: Option<UnitIdNodeRef>) -> i32 {
		let link = before.and_then(|b| self.nodes[b].prev.map(|prev| (b, prev)));
		let at = node(self, id);
		if let Some((after, prev)) = link {
			self.nodes[prev].next = Some(at);
			self.nodes[at].prev = Some(prev);
			self.nodes[after].prev = Some(at);
			self.nodes[at].next = Some(after);
		} else {
			if let Some(first) = self.first {
				self.nodes[first].prev = Some(at);
				self.nodes[at].next = Some(first);
			} else {
				self.last = Some(at);
			}
			self.first = Some(at);
		}
		self.count += 1;
		self.count
	}

	/// A node of `id` after `after`, where that has a next node, else at the
	/// end; gives the count.
	pub fn insert_after(&mut self, id: i32, after: Option<UnitIdNodeRef>) -> i32 {
		let link = after.and_then(|a| self.nodes[a].next.map(|next| (a, next)));
		let at = node(self, id);
		if let Some((before, next)) = link {
			self.nodes[next].prev = Some(at);
			self.nodes[at].next = Some(next);
			self.nodes[before].next = Some(at);
			self.nodes[at].prev = Some(before);
		} else {
			self.link_last(at);
		}
		self.count += 1;
		self.count
	}

	/// Its nodes deleted and it emptied.
	pub fn clear(&mut self) {
		let mut cur = self.first;
		while let Some(node) = cur {
			let next = self.nodes[node].next;
			UnitIdNode::delete_with(&mut self.nodes, node, true);
			cur = next;
		}
		self.first = None;
		self.last = None;
		self.count = 0;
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
		assert_eq!(list.insert_at_end(1), 1);
		assert_eq!(list.insert_at_end(2), 2);
		let first = list.first;
		let second = list.nodes[first.unwrap()].next;
		assert_eq!(list.insert_before(3, second), 3);
		assert_eq!(ids(&list), [1, 3, 2]);
		// Before the first, or none: at the front.
		list.insert_before(4, first);
		list.insert_before(5, None);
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
		list.clear();
		assert_eq!((list.first, list.last, list.count), (None, None, 0));
		assert!(list.nodes.is_empty());
	}
}
