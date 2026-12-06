//! The replay log, which the end-of-game replay shows (`save::replay`): an
//! object at a fixed place of the game's state (0x00c88588), the saved
//! game's RPLS record, holding a std::list of turns (RPLT), each a std::list
//! of entries (RPLE) that the game adds as things happen. The lists' nodes
//! are the engine's (`ListNode`), in the game state's arenas of each list's
//! nodes; their values are the turns' and the entries' handles.

use civ3_base::hash::{Hasher, Visit};
use civ3_base::{Arena, Fields, Handle};
pub use civ3_engine::list_template::{ListNode, ListNodeRef};

use crate::engine::dataio::DataIOBase;

/// The iterator stores the current node, including the list's sentinel.
#[derive(Fields, PartialEq, Debug)]
pub struct PtrListIterator<T: 'static> {
	#[hash(reference)]
	pub node: Option<ListNodeRef<T>>,
}

impl<T> Clone for PtrListIterator<T> {
	fn clone(&self) -> Self {
		*self
	}
}
impl<T> Copy for PtrListIterator<T> {}
impl<T> Default for PtrListIterator<T> {
	fn default() -> Self {
		Self { node: None }
	}
}

/// An MSVC 6 std::list as the ptr_list helpers take it: its allocator,
/// which is empty and takes a byte, its head node and its size.
#[derive(Fields, PartialEq, Debug)]
pub struct PtrList<T: 'static> {
	/// 0x0
	pub allocator: u8,
	/// 0x4
	#[hash(reference)]
	pub head: Option<ListNodeRef<T>>,
	/// 0x8
	pub size: i32,
}

impl<T> Clone for PtrList<T> {
	fn clone(&self) -> Self {
		*self
	}
}
impl<T> Copy for PtrList<T> {}
impl<T> Default for PtrList<T> {
	fn default() -> Self {
		Self {
			allocator: 0,
			head: None,
			size: 0,
		}
	}
}

/// An entry, `new 0x28`: its record is 0x1c to 0x25, which takes in the
/// padding and the text's address's low half, then the text.
#[derive(Fields, Clone, Default)]
#[hash(custom)]
pub struct ReplayEntry {
	/// 0x00, the DataIO base, "RPLE"
	pub io: DataIOBase,
	/// 0x1c, Replay::Kind
	pub kind: u8,
	/// 0x1d, whom it happened to (a city's owner, a location's holder)
	pub player: u8,
	/// 0x1e
	pub x: i16,
	/// 0x20
	pub y: i16,
	/// 0x22, a second player (territory's: the old owner), 0 for most
	pub other: u8,
	/// 0x24, the text's copy, or none
	#[hash(custom)]
	pub text: Option<Vec<u8>>,
}

pub type ReplayEntryRef = Handle<ReplayEntry>;

/// ReplayEntry::read and Replay::add copy the text; the entry's destructor
/// frees it.
impl Visit for ReplayEntry {
	fn visit(&self, h: &mut Hasher<'_>) {
		h.fields(self);
		h.string("text", self.text.as_deref());
	}
}

/// A turn, `new 0x34`: its record is 0x1c to 0x20, then the count and the
/// entries.
#[derive(Fields, Clone, Default)]
#[hash(custom)]
pub struct ReplayTurn {
	/// 0x00, the DataIO base, "RPLT"
	pub io: DataIOBase,
	/// 0x1c
	#[save(at = 0x1c)]
	pub turn: i32,
	/// 0x20, 1 when made
	#[save(at = 0x20)]
	pub unknown_20: u8,
	/// 0x24, the list's empty allocator: a byte the constructor copies from
	/// its frame or its argument
	#[hash(skip)]
	#[layout(offset = 0x24)]
	pub entries_allocator: u8,
	/// 0x28, the list's head node
	#[hash(custom)]
	pub entries: Option<ListNodeRef<ReplayEntry>>,
	/// 0x2c
	pub entry_count: i32,
	/// 0x30, the node the write or read is at, which only they use
	#[hash(skip)]
	pub cursor: Option<ListNodeRef<ReplayEntry>>,
}

pub type ReplayTurnRef = Handle<ReplayTurn>;

/// The game's replay log as a record (its RPLS record's DataIO), at its
/// place in the game's state.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct TheReplay;

/// The log, at a fixed place of the game's state.
#[derive(Fields, Clone, Default)]
#[hash(custom)]
pub struct Replay {
	/// 0x00, the DataIO base, "RPLS"
	pub io: DataIOBase,
	/// 0x1c, as a turn's entries_allocator
	#[hash(skip)]
	pub turns_allocator: u8,
	/// 0x20, the list's head node
	#[hash(custom)]
	pub turns: Option<ListNodeRef<ReplayTurn>>,
	/// 0x24
	pub turn_count: i32,
	/// 0x28
	#[hash(skip)]
	pub cursor: Option<ListNodeRef<ReplayTurn>>,
}

/// The replay's records and the list nodes that hold them, as the walk
/// reads them.
#[derive(Clone, Copy)]
pub struct ReplayArenas<'a> {
	pub turn_nodes: &'a Arena<ListNode<ReplayTurn>>,
	pub entry_nodes: &'a Arena<ListNode<ReplayEntry>>,
	pub turns: &'a Arena<ReplayTurn>,
	pub entries: &'a Arena<ReplayEntry>,
}

/// A list's items in order, by its head node and its count: Replay::clear
/// owns the values and the nodes; prev is the reverse link and the sentinel
/// has no value.
fn std_list<V>(
	h: &mut Hasher<'_>,
	name: &str,
	head: Option<ListNodeRef<V>>,
	count: i32,
	nodes: &Arena<ListNode<V>>,
	item: impl Fn(&mut Hasher<'_>, i64, Option<&V>),
	items: &Arena<V>,
) {
	h.group(name, |h| {
		let Some(sentinel) = head.and_then(|n| nodes.get(n)) else {
			return h.note("unreadable list head");
		};
		let mut node = sentinel.next;
		if count == 0 {
			return h.note(if node == head {
				"empty list"
			} else {
				"list head with zero count"
			});
		}
		for i in 0..count {
			if node == head {
				return h.note("short list");
			}
			let Some(n) = node.and_then(|n| nodes.get(n)) else {
				return h.note("unreadable list node");
			};
			item(h, i64::from(i), n.value.and_then(|v| items.get(v)));
			node = n.next;
		}
	});
}

impl ReplayTurn {
	/// The walk of a turn: its fields, without the bytes
	/// its constructor copies from its frame or argument and without its
	/// write's or read's cursor, then its entries.
	pub fn visit_in(&self, h: &mut Hasher<'_>, arenas: ReplayArenas<'_>) {
		h.fields(self);
		std_list(
			h,
			"entries",
			self.entries,
			self.entry_count,
			arenas.entry_nodes,
			|h, i, e| h.item(i, e),
			arenas.entries,
		);
	}
}

struct TurnIn<'a> {
	turn: &'a ReplayTurn,
	arenas: ReplayArenas<'a>,
}

impl Visit for TurnIn<'_> {
	fn visit(&self, h: &mut Hasher<'_>) {
		self.turn.visit_in(h, self.arenas);
	}
}

impl Replay {
	// The kinds of entry, as the adders' callers give them (Replay::Kind).
	pub const city_founded_0: u8 = 0;
	pub const city_founded: u8 = 1;
	pub const city_razed: u8 = 2;
	pub const city_razed_own: u8 = 3;
	pub const city_taken: u8 = 4;
	pub const wonder: u8 = 5;
	pub const territory: u8 = 6;
	pub const king: u8 = 7;
	pub const princess_captured: u8 = 8;
	pub const princess_picked_up: u8 = 9;
	pub const princess_rescued: u8 = 10;
	pub const location_taken: u8 = 0xb;
	pub const location_lost: u8 = 0xc;
	pub const leader: u8 = 0xd;
	pub const golden_age: u8 = 0xe;
	pub const scenario_placed: u8 = 0xf;

	/// The walk of the log: its fields, without the byte
	/// its constructor copies from its frame and without the cursor, then
	/// its turns.
	pub fn visit_in(&self, h: &mut Hasher<'_>, arenas: ReplayArenas<'_>) {
		h.fields(self);
		std_list(
			h,
			"turns",
			self.turns,
			self.turn_count,
			arenas.turn_nodes,
			|h, i, turn| h.item(i, turn.map(|turn| TurnIn { turn, arenas }).as_ref()),
			arenas.turns,
		);
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn layout() {
		crate::engine::check_layout::<PtrList<ReplayTurn>>(
			0xc,
			&[("allocator", 0x0), ("head", 0x4), ("size", 0x8)],
		);
		crate::engine::check_layout::<PtrListIterator<ReplayTurn>>(0x4, &[("node", 0x0)]);
		crate::engine::check_layout::<ReplayEntry>(
			0x28,
			&[
				("io", 0x00),
				("kind", 0x1c),
				("player", 0x1d),
				("x", 0x1e),
				("y", 0x20),
				("other", 0x22),
				("text", 0x24),
			],
		);
		crate::engine::check_layout::<ReplayTurn>(
			0x34,
			&[
				("io", 0x00),
				("turn", 0x1c),
				("unknown_20", 0x20),
				("entries_allocator", 0x24),
				("entries", 0x28),
				("entry_count", 0x2c),
				("cursor", 0x30),
			],
		);
		crate::engine::check_saves::<ReplayTurn>(&[("turn", 0x1c, 0x4), ("unknown_20", 0x20, 0x1)]);
		crate::engine::check_layout::<Replay>(
			0x2c,
			&[
				("io", 0x00),
				("turns_allocator", 0x1c),
				("turns", 0x20),
				("turn_count", 0x24),
				("cursor", 0x28),
			],
		);
	}

	#[test]
	fn walks_the_lists() {
		let mut nodes = Arena::new();
		let mut turns = Arena::new();
		let entries = Arena::new();
		let head = nodes.insert(ListNode::default());
		let turn = turns.insert(ReplayTurn {
			turn: 7,
			..ReplayTurn::default()
		});
		let node = nodes.insert(ListNode {
			next: Some(head),
			prev: Some(head),
			value: Some(turn),
		});
		nodes[head].next = Some(node);
		nodes[head].prev = Some(node);
		let replay = Replay {
			turns: Some(head),
			turn_count: 1,
			..Replay::default()
		};
		let mut dump = Vec::new();
		let mut h = Hasher::with_dump(&mut dump);
		replay.visit_in(
			&mut h,
			ReplayArenas {
				turn_nodes: &nodes,
				entry_nodes: &Arena::new(),
				turns: &turns,
				entries: &entries,
			},
		);
		drop(h);
		let dump = String::from_utf8(dump).unwrap();
		assert!(dump.contains("turns[0].turn = 7\n"), "{dump}");
		assert!(
			dump.contains("turns[0].entries = unreadable list head\n"),
			"{dump}"
		);
	}
}
