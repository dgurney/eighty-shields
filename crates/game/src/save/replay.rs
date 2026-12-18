//! The replay log (`replay`). Its lists are MSVC 6's std::list, whose nodes
//! (`new 0xc`) the saved game's reader and the replay's screen walk: a head
//! node without a value, which an empty list links to itself, and the
//! nodes before it, as the original's inlined push_back and its helpers
//! link them. The nodes are the game state's arenas' of each list's nodes,
//! the turns and entries the arenas' of turns and entries.

use civ3_base::layout::SavedRange;
use civ3_base::raw::{load, store};
use civ3_base::text::cstr;
use civ3_base::{Arena, Handle, original_offset, record_code, saved, vtable};

use crate::engine::dataio::{BlockBound, BlockOwner, DataIOBase, rest};
use crate::engine::saved_fields::{SavedFields, read_saved_record, write_saved_record};
use crate::replay::{
	ListNode, ListNodeRef, PtrList, PtrListIterator, ReplayEvent, ReplayEventRef, ReplaySystem,
	ReplayTurn, ReplayTurnRef,
};
use crate::state::GameState;

mod source_literals {
	pub const STR_RPLE: &[u8] = b"RPLE";
	pub const STR_RPLS: &[u8] = b"RPLS";
	pub const STR_RPLT: &[u8] = b"RPLT";
}

fn make_fourcc(text: &[u8]) -> u32 {
	record_code(text, true)
}

/// A list's head node, linked to itself.
fn new_head<T>(nodes: &mut Arena<ListNode<T>>) -> ListNodeRef<T> {
	let head = nodes.insert(ListNode::default());
	nodes[head].next = Some(head);
	nodes[head].prev = Some(head);
	head
}

/// A node with `value` before `head`, the list's end; the original takes a
/// null previous node as the new node itself.
fn push_back<T>(nodes: &mut Arena<ListNode<T>>, head: ListNodeRef<T>, value: Handle<T>) {
	let prev = nodes[head].prev;
	let node = nodes.insert(ListNode::default());
	nodes[node].next = Some(head);
	nodes[node].prev = Some(prev.unwrap_or(node));
	nodes[head].prev = Some(node);
	let before = nodes[node].prev.unwrap_or(node);
	nodes[before].next = Some(node);
	nodes[node].value = Some(value);
}

/// A list's nodes after its head unlinked and freed one by one, its count
/// taken down by each.
fn free_nodes<T>(nodes: &mut Arena<ListNode<T>>, head: ListNodeRef<T>, count: &mut i32) {
	let mut node = nodes[head].next;
	while let Some(n) = node.filter(|n| *n != head) {
		node = nodes[n].next;
		let (next, prev) = (nodes[n].next, nodes[n].prev);
		if let Some(prev) = prev {
			nodes[prev].next = next;
		}
		if let Some(next) = next {
			nodes[next].prev = prev;
		}
		nodes.remove(n);
		*count -= 1;
	}
}

/// A node's value, which the original reads through the node.
fn value_of<T>(nodes: &Arena<ListNode<T>>, node: Option<ListNodeRef<T>>) -> Option<Handle<T>> {
	nodes[node.expect("a list node read through a null link")].value
}

/// A turn as the original's constructors inline it, but for its turn: the
/// DataIO's, its list of entries and its record's FOURCC.
fn new_turn(gs: &mut GameState) -> ReplayTurnRef {
	let turn = ReplayTurn::new(&mut gs.replay_entry_nodes);
	gs.replay_turns.insert(turn)
}

fn new_entry(gs: &mut GameState) -> ReplayEventRef {
	gs.replay_entries.insert(ReplayEvent::new())
}

fn last_turn(gs: &GameState) -> ReplayTurnRef {
	let head = gs.replay.turns.expect("the replay's list without its head");
	value_of(&gs.replay_turn_nodes, gs.replay_turn_nodes[head].prev)
		.expect("the replay's last turn read at its head")
}

/// The replay stores the turn number and empty flag before the entry count.
const TURN_BLOCK: SavedRange = saved!(ReplayTurn, "turn", "is_empty");

/// RPLE at 0x0058aca0 writes ten bytes from kind, including one padding
/// byte and the low half of the text pointer. Only the trailing string
/// identifies the text across processes (0x0058ad10).
const ENTRY_PAYLOAD_SIZE: u32 = 10;

fn entry_fields(e: &mut ReplayEvent, fields: &mut SavedFields<'_>) {
	fields.scalar(0, &mut e.kind);
	fields.scalar(1, &mut e.player);
	fields.scalar(2, &mut e.x);
	fields.scalar(4, &mut e.y);
	fields.scalar(6, &mut e.other);
}

fn set_entry_block(entry: ReplayEventRef, e: &mut ReplayEvent) {
	let owner = BlockOwner::object(entry);
	e.io.block_begin = Some(BlockBound {
		owner,
		offset: original_offset!(ReplayEvent, "kind"),
	});
	e.io.block_end = Some(BlockBound {
		owner,
		offset: original_offset!(ReplayEvent, "other"),
	});
	e.io.size = ENTRY_PAYLOAD_SIZE as i32;
}

/// A text and its NUL, as the original's strlen and copy go.
fn text_size(text: &[u8]) -> u32 {
	cstr::len(text) as u32 + 1
}

/// The bytes of the turns' records through their vtables' slot, `bytes` on
/// after each: the sum, or 0 as soon as one is not above 0. The log's
/// cursor walks them.
fn each_turn(gs: &mut GameState, mut bytes: Option<&mut [u8]>, total: i32) -> i32 {
	let head = gs.replay.turns.expect("the replay's list without its head");
	let mut total = total;
	let mut at = 0usize;
	gs.replay.cursor = gs.replay_turn_nodes[head].next;
	while let Some(cursor) = gs.replay.cursor.filter(|c| *c != head) {
		let item = gs.replay_turn_nodes[cursor]
			.value
			.expect("a turn's node without its turn");
		let n = match bytes.as_deref_mut() {
			Some(bytes) => ReplayTurn::write_data(gs, item, &mut bytes[at..]),
			None => ReplayTurn::total_data_size(gs, item),
		} as i32;
		if n <= 0 {
			return 0;
		}
		total += n;
		at += n as usize;
		gs.replay.cursor = gs.replay_turn_nodes[cursor].next;
	}
	total
}

/// The same of a turn's entries, its cursor walking them.
fn each_entry(
	gs: &mut GameState,
	turn: ReplayTurnRef,
	mut bytes: Option<&mut [u8]>,
	total: i32,
) -> i32 {
	let head = gs.replay_turns[turn]
		.entries
		.expect("a turn's list without its head");
	let mut total = total;
	let mut at = 0usize;
	gs.replay_turns[turn].cursor = gs.replay_entry_nodes[head].next;
	while let Some(cursor) = gs.replay_turns[turn].cursor.filter(|c| *c != head) {
		let item = gs.replay_entry_nodes[cursor]
			.value
			.expect("an entry's node without its entry");
		let n = match bytes.as_deref_mut() {
			Some(bytes) => ReplayEvent::write_data(gs, item, &mut bytes[at..]),
			None => ReplayEvent::total_data_size(gs, item),
		} as i32;
		if n <= 0 {
			return 0;
		}
		total += n;
		at += n as usize;
		gs.replay_turns[turn].cursor = gs.replay_entry_nodes[cursor].next;
	}
	total
}

// The ptr_list helpers take the arena of their list's nodes: the game
// state's of the replay's turns or of its entries.
impl<T> PtrListIterator<T> {
	/// operator++(int): on to the next node, the iterator before it.
	/// Postfix increment writes the old node after moving the iterator. The
	/// callers at 0x00405ef8, 0x00405f45, 0x00406186 and 0x004063f3 read
	/// the returned iterator and overwrite EDX before reading it.
	pub fn next(&mut self, nodes: &Arena<ListNode<T>>) -> PtrListIterator<T> {
		let node = self.node;
		self.node = nodes[node.expect("an iterator past its list")].next;
		PtrListIterator { node }
	}
}

impl<T> PtrList<T> {
	/// The first node is the sentinel's successor.
	pub fn begin(&self, nodes: &Arena<ListNode<T>>) -> PtrListIterator<T> {
		PtrListIterator {
			node: nodes[self.head.expect("a list without its head")].next,
		}
	}

	/// The node unlinked and freed: the iterator past it.
	pub fn erase(
		&mut self,
		nodes: &mut Arena<ListNode<T>>,
		node: ListNodeRef<T>,
	) -> PtrListIterator<T> {
		let (next, prev) = (nodes[node].next, nodes[node].prev);
		if let Some(prev) = prev {
			nodes[prev].next = next;
		}
		if let Some(next) = next {
			nodes[next].prev = prev;
		}
		nodes.remove(node);
		self.size -= 1;
		PtrListIterator { node: next }
	}

	/// A node of `value` (an item's handle) before `where`.
	pub fn insert(
		&mut self,
		nodes: &mut Arena<ListNode<T>>,
		r#where: ListNodeRef<T>,
		value: Handle<T>,
	) -> PtrListIterator<T> {
		let prev = nodes[r#where].prev;
		let node = nodes.insert(ListNode::default());
		nodes[node].next = Some(r#where);
		nodes[node].prev = Some(prev.unwrap_or(node));
		nodes[r#where].prev = Some(node);
		let before = nodes[node].prev.unwrap_or(node);
		nodes[before].next = Some(node);
		// 0x0058c200 tests the placement-new destination, a field of a node
		// that exists, before copying the value.
		nodes[node].value = Some(value);
		self.size += 1;
		PtrListIterator { node: Some(node) }
	}
}

impl ReplayEvent {
	/// Its record ("RPLE"), no text.
	pub fn new() -> Self {
		let mut io = DataIOBase::new();
		io.vtable = vtable!(REPLAY_EVENT_VTABLE);
		io.fourcc = make_fourcc(source_literals::STR_RPLE);
		ReplayEvent {
			io,
			x: 0,
			y: 0,
			text: None,
			..ReplayEvent::default()
		}
	}

	/// Its text freed.
	pub fn destroy(&mut self) {
		self.text = None;
		self.x = -1;
		self.y = -1;
	}

	pub fn delete_this(gs: &mut GameState, entry: ReplayEventRef, free: bool) {
		gs.replay_entries[entry].destroy();
		if free {
			gs.replay_entries.remove(entry);
		}
	}

	pub fn write_data(gs: &mut GameState, entry: ReplayEventRef, bytes: &mut [u8]) -> u32 {
		let e = &mut gs.replay_entries[entry];
		set_entry_block(entry, e);
		store(bytes, 0, e.io.fourcc);
		store(bytes, 4, e.io.size);
		let header = DataIOBase::HEADER as usize;
		let payload = &mut bytes[header..header + ENTRY_PAYLOAD_SIZE as usize];
		entry_fields(e, &mut SavedFields::new(payload, ENTRY_PAYLOAD_SIZE, true));
		let n = DataIOBase::HEADER as u32 + ENTRY_PAYLOAD_SIZE;
		if let Some(text) = &e.text {
			let m = text_size(text);
			let at = n as usize;
			bytes[at..at + m as usize - 1].copy_from_slice(cstr::view(text));
			bytes[at + m as usize - 1] = 0;
			return n + m;
		}
		bytes[n as usize] = 0;
		n + 1
	}

	pub fn read_data(gs: &mut GameState, entry: ReplayEventRef, bytes: &[u8]) -> u32 {
		let e = &mut gs.replay_entries[entry];
		set_entry_block(entry, e);
		let Some(size) = e.io.payload_size(bytes) else {
			return 0;
		};
		let count = size.min(ENTRY_PAYLOAD_SIZE);
		let Some(payload) = e.io.payload(bytes, count) else {
			return 0;
		};
		let mut payload = payload.to_vec();
		entry_fields(e, &mut SavedFields::new(&mut payload, count, false));
		let n = (DataIOBase::HEADER as u32).wrapping_add(size);
		// A text that the bytes the reader has end before its NUL fails the
		// entry, where the original reads on past the file's view.
		let text = rest(bytes, n);
		if !text.contains(&0) {
			return 0;
		}
		if text[0] == 0 {
			e.text = None;
			return n + 1;
		}
		let m = text_size(text);
		e.text = Some(cstr::view(text).to_vec());
		n + m
	}

	pub fn total_data_size(gs: &mut GameState, entry: ReplayEventRef) -> u32 {
		let e = &mut gs.replay_entries[entry];
		set_entry_block(entry, e);
		let record_size = e.io.block_record_size();
		if record_size == 0 {
			return 0;
		}
		record_size + e.text.as_deref().map_or(1, text_size)
	}
}

impl ReplayTurn {
	/// Its record ("RPLT"), an empty list in `entry_nodes`, the arena of the
	/// entries' lists' nodes. The list's allocator is 0 (the original
	/// copies a byte of its frame that nothing set).
	pub fn new(entry_nodes: &mut Arena<ListNode<ReplayEvent>>) -> Self {
		let mut io = DataIOBase::new();
		io.vtable = vtable!(REPLAY_TURN_VTABLE);
		io.fourcc = make_fourcc(source_literals::STR_RPLT);
		let entries = new_head(entry_nodes);
		ReplayTurn {
			io,
			entries_allocator: 0,
			entries: Some(entries),
			entry_count: 0,
			is_empty: 1,
			cursor: entry_nodes[entries].next,
			..ReplayTurn::default()
		}
	}

	/// Its entries' nodes freed and its list's head; the clear deletes the
	/// entries themselves.
	pub fn destroy(gs: &mut GameState, turn: ReplayTurnRef) {
		let t = &mut gs.replay_turns[turn];
		if let Some(head) = t.entries {
			free_nodes(&mut gs.replay_entry_nodes, head, &mut t.entry_count);
			gs.replay_entry_nodes.remove(head);
		}
		t.entries = None;
		t.entry_count = 0;
	}

	pub fn delete_this(gs: &mut GameState, turn: ReplayTurnRef, free: bool) {
		ReplayTurn::destroy(gs, turn);
		if free {
			gs.replay_turns.remove(turn);
		}
	}

	/// The turn header precedes the count and the entries themselves.
	pub fn write_data(gs: &mut GameState, turn: ReplayTurnRef, bytes: &mut [u8]) -> u32 {
		let t = &mut gs.replay_turns[turn];
		let mut io = t.io;
		let n =
			write_saved_record(&mut io, BlockOwner::object(turn), &*t, &TURN_BLOCK, bytes) as i32;
		t.io = io;
		store(bytes, n as usize, t.entry_count);
		each_entry(gs, turn, Some(&mut bytes[n as usize + 4..]), n + 4) as u32
	}

	/// As the log's read, each entry added (the count up) before its read's
	/// result is tested; the entries are appended to those the turn has.
	pub fn read_data(gs: &mut GameState, turn: ReplayTurnRef, bytes: &[u8]) -> u32 {
		let t = &mut gs.replay_turns[turn];
		let mut io = t.io;
		let n = read_saved_record(&mut io, BlockOwner::object(turn), t, &TURN_BLOCK, bytes) as i32;
		t.io = io;
		// A count past the bytes the reader has fails the turn, where the
		// original reads it past the file's view.
		let Some(count) = rest(bytes, n as u32).get(..4) else {
			return 0;
		};
		let count: i32 = load(count, 0);
		let mut at = (n + 4) as u32;
		let mut total = n + 4;
		for _ in 0..count {
			let e = new_entry(gs);
			let m = ReplayEvent::read_data(gs, e, rest(bytes, at)) as i32;
			let head = gs.replay_turns[turn]
				.entries
				.expect("a turn's list without its head");
			push_back(&mut gs.replay_entry_nodes, head, e);
			gs.replay_turns[turn].entry_count += 1;
			if m <= 0 {
				return 0;
			}
			total += m;
			at = at.wrapping_add(m as u32);
		}
		let head = gs.replay_turns[turn]
			.entries
			.expect("a turn's list without its head");
		gs.replay_turns[turn].cursor = gs.replay_entry_nodes[head].next;
		total as u32
	}

	pub fn total_data_size(gs: &mut GameState, turn: ReplayTurnRef) -> u32 {
		let t = &mut gs.replay_turns[turn];
		t.io.set_block_of(BlockOwner::object(turn), &TURN_BLOCK);
		let record_size = t.io.block_record_size() as i32;
		if record_size <= 0 {
			return 0;
		}
		each_entry(gs, turn, None, record_size + 4) as u32
	}
}

impl ReplaySystem {
	/// The game's log with its first turn, 0. Its byte at 0x1c and its first
	/// turn's at 0x24 are a byte of the original's frame that nothing set,
	/// which nothing reads either: 0 here.
	pub fn construct(gs: &mut GameState) {
		let mut io = DataIOBase::new();
		io.vtable = vtable!(REPLAY_SYSTEM_VTABLE);
		gs.replay.io = io;
		gs.replay.turns = Some(new_head(&mut gs.replay_turn_nodes));
		gs.replay.turn_count = 0;
		gs.replay.turns_allocator = 0;
		let first = new_turn(gs);
		gs.replay_turns[first].is_empty = 1;
		gs.replay_turns[first].turn = 0;
		let head = gs.replay.turns.expect("the head just made");
		push_back(&mut gs.replay_turn_nodes, head, first);
		gs.replay.turn_count += 1;
		gs.replay.io.fourcc = make_fourcc(source_literals::STR_RPLS);
	}

	/// The log emptied by the clear first, which adds a first turn again,
	/// which the nodes' deletion here leaves allocated.
	pub fn destroy(gs: &mut GameState) {
		ReplaySystem::clear_list(gs);
		if let Some(head) = gs.replay.turns {
			free_nodes(&mut gs.replay_turn_nodes, head, &mut gs.replay.turn_count);
			gs.replay_turn_nodes.remove(head);
		}
		gs.replay.turns = None;
		gs.replay.turn_count = 0;
	}

	/// The log is the game's, at a fixed place: never freed.
	pub fn delete_this(gs: &mut GameState) {
		ReplaySystem::destroy(gs);
	}

	/// The records' write (the DataIO vtable's slot 8): the FOURCC and the
	/// count of turns, then the turns; 0 where a nested record's is not
	/// above 0.
	pub fn write_data(gs: &mut GameState, bytes: &mut [u8]) -> u32 {
		store(bytes, 0, gs.replay.io.fourcc);
		store(bytes, 4, gs.replay.turn_count);
		each_turn(gs, Some(&mut bytes[8..]), 8) as u32
	}

	/// The records' read (slot 0xc). Another FOURCC reads nothing. The log is
	/// cleared (which adds its first turn), then each turn is added and read;
	/// the count goes up before its read's result is tested.
	pub fn read_data(gs: &mut GameState, bytes: &[u8]) -> u32 {
		// A header past the bytes the reader has reads nothing, as another
		// FOURCC, where the original reads it past the file's view.
		if bytes.len() < 8 {
			return 0;
		}
		let fourcc: u32 = load(bytes, 0);
		if gs.replay.io.fourcc != fourcc {
			return 0;
		}
		let count: i32 = load(bytes, 4);
		let mut at = 8u32;
		let mut total: i32 = 8;
		ReplaySystem::clear_list(gs);
		for _ in 0..count {
			let t = new_turn(gs);
			let n = ReplayTurn::read_data(gs, t, rest(bytes, at)) as i32;
			let head = gs.replay.turns.expect("the replay's list without its head");
			push_back(&mut gs.replay_turn_nodes, head, t);
			gs.replay.turn_count += 1;
			if n <= 0 {
				return 0;
			}
			total += n;
			at = at.wrapping_add(n as u32);
		}
		let head = gs.replay.turns.expect("the replay's list without its head");
		gs.replay.cursor = gs.replay_turn_nodes[head].next;
		total as u32
	}

	/// The records' size (slot 0x10).
	pub fn total_data_size(gs: &mut GameState) -> u32 {
		each_turn(gs, None, 8) as u32
	}

	/// An entry for now: first a turn for each turn since the last one's,
	/// then the entry, with a copy of `text` where there is one. The entry
	/// takes the byte and words of the arguments at 0x0058b70c, 0x0058b71e
	/// and 0x0058b726.
	pub fn log_replay_event(
		gs: &mut GameState,
		kind: u8,
		player: i32,
		x: i32,
		y: i32,
		text: Option<&[u8]>,
		other: u8,
	) {
		ReplaySystem::update_turn_list(gs);
		let now = last_turn(gs);
		let e = new_entry(gs);
		let entry = &mut gs.replay_entries[e];
		entry.kind = kind;
		entry.player = player as u8;
		entry.other = other;
		entry.x = x as i16;
		entry.y = y as i16;
		if let Some(text) = text {
			entry.text = Some(cstr::view(text).to_vec());
		}
		let head = gs.replay_turns[now]
			.entries
			.expect("a turn's list without its head");
		push_back(&mut gs.replay_entry_nodes, head, e);
		gs.replay_turns[now].entry_count += 1;
		gs.replay_turns[now].is_empty = 0;
	}

	/// The log emptied: each turn's entries deleted (slot 0 with 1), the
	/// nodes of its list freed, the turn deleted; then the turns' nodes
	/// freed; and a first turn added.
	pub fn clear_list(gs: &mut GameState) {
		let head = gs.replay.turns.expect("the replay's list without its head");
		let mut node = gs.replay_turn_nodes[head].next;
		while let Some(n) = node.filter(|n| *n != head) {
			let t = gs.replay_turn_nodes[n]
				.value
				.expect("a turn's node without its turn");
			let entries = gs.replay_turns[t]
				.entries
				.expect("a turn's list without its head");
			let mut e = gs.replay_entry_nodes[entries].next;
			while let Some(en) = e.filter(|en| *en != entries) {
				if let Some(entry) = gs.replay_entry_nodes[en].value {
					ReplayEvent::delete_this(gs, entry, true);
				}
				e = gs.replay_entry_nodes[en].next;
			}
			let turn = &mut gs.replay_turns[t];
			free_nodes(&mut gs.replay_entry_nodes, entries, &mut turn.entry_count);
			ReplayTurn::delete_this(gs, t, true);
			node = gs.replay_turn_nodes[n].next;
		}
		free_nodes(&mut gs.replay_turn_nodes, head, &mut gs.replay.turn_count);
		ReplaySystem::add_first_turn(gs);
	}

	/// A first turn, turn 0, at the end of the log's list (0x0058b000,
	/// which the clear jumps to). The turn's empty allocator is copied from
	/// an unset byte of the original's frame (0x0058b041); the replay's
	/// writer does not save it (0x0058ade0), so it is 0.
	pub fn add_first_turn(gs: &mut GameState) {
		let t = new_turn(gs);
		gs.replay_turns[t].is_empty = 1;
		gs.replay_turns[t].turn = 0;
		let head = gs.replay.turns.expect("the replay's list without its head");
		push_back(&mut gs.replay_turn_nodes, head, t);
		gs.replay.turn_count += 1;
	}

	/// The turns up to the game's added (0x0058b7b0, which add inlines):
	/// their turn is the last's plus one, and so on.
	pub fn update_turn_list(gs: &mut GameState) {
		let last = last_turn(gs);
		let last_number = gs.replay_turns[last].turn;
		let behind = (gs.game.turn as u32).wrapping_sub(last_number as u32) as i32;
		for k in 1..=behind {
			let t = new_turn(gs);
			gs.replay_turns[t].is_empty = 1;
			gs.replay_turns[t].turn = (k as u32).wrapping_add(last_number as u32) as i32;
			let head = gs.replay.turns.expect("the replay's list without its head");
			push_back(&mut gs.replay_turn_nodes, head, t);
			gs.replay.turn_count += 1;
		}
	}

	/// The turns caught up, then the cursor at the first turn's node: that
	/// turn (0x0058b8e0). Its argument is not read.
	pub fn first_turn_caught_up(gs: &mut GameState) -> Option<ReplayTurnRef> {
		ReplaySystem::update_turn_list(gs);
		let head = gs.replay.turns.expect("the replay's list without its head");
		let node = gs.replay_turn_nodes[head].next;
		gs.replay.cursor = node;
		value_of(&gs.replay_turn_nodes, node)
	}

	/// The cursor on to the next turn (0x0058be30): that turn, or none past
	/// the last, where the cursor is then the list's head.
	pub fn advance_turn(gs: &mut GameState) -> Option<ReplayTurnRef> {
		let cursor = gs.replay.cursor.expect("the replay's cursor unset");
		let node = gs.replay_turn_nodes[cursor].next;
		gs.replay.cursor = node;
		if node == gs.replay.turns {
			return None;
		}
		value_of(&gs.replay_turn_nodes, node)
	}

	/// The cursor back to the previous turn (0x0058be50): that turn, or none
	/// at the first, where the cursor stays.
	pub fn retreat_turn(gs: &mut GameState) -> Option<ReplayTurnRef> {
		let head = gs.replay.turns.expect("the replay's list without its head");
		if gs.replay.cursor == gs.replay_turn_nodes[head].next {
			return None;
		}
		let cursor = gs.replay.cursor.expect("the replay's cursor unset");
		let node = gs.replay_turn_nodes[cursor].prev;
		gs.replay.cursor = node;
		value_of(&gs.replay_turn_nodes, node)
	}

	/// The number of the cursor's turn (0x0058be70).
	pub fn current_turn_number(gs: &GameState) -> i32 {
		let turn = value_of(&gs.replay_turn_nodes, gs.replay.cursor)
			.expect("the replay's cursor at its head");
		gs.replay_turns[turn].turn
	}

	/// The turns caught up to the game's, then the last turn's number
	/// (0x0058be80).
	pub fn final_turn_number(gs: &mut GameState) -> i32 {
		ReplaySystem::update_turn_list(gs);
		gs.replay_turns[last_turn(gs)].turn
	}
}
