//! The network game's queue of held messages (FNetQueue, by its read's
//! error text at 0x00685250), the network object's `queue` at
//! mp_peer+0x216c: the messages that the poll (0x00468b70) takes from the
//! layer and does not act on at once, kept in the order they are to be
//! handled until the step that their heads name, when the poll takes them
//! back one by one (net_queue_get) and hands them to their handlers
//! (0x0046f8b0). A saved game holds it: it is a DataIO ("NETQ",
//! 0x00483fb0), whose vtable (0x006672fc) writes and reads the messages
//! themselves rather than a block of its fields.
//!
//! A node holds a message, a block of the heap that the layer received it
//! in, and the next node. The queue frees its nodes, never their messages:
//! the poll releases a message it took once its handler has run
//! (0x00468cf2), to DirectPlay where it holds DirectPlay's buffer
//! (0x00468d26) or to the heap (0x0046911c); those that the queue drops or
//! clears are neither handled nor freed, and leak. Here a message is its
//! bytes, head first, which the node owns until the poll takes it.

use civ3_base::raw::store;
use civ3_base::{Fields, Handle, fourcc, vtable};

use crate::engine::dataio::DataIOBase;
use crate::list_classes::NodeStore;
use crate::net::message::MessageKind;
use crate::object_lifetimes::save_load;
use crate::state::GameState;

pub type QueueNodeRef = Handle<QueueNode>;

#[derive(Clone, Default, Fields)]
#[save(none)]
pub struct QueueNode {
	/// 0x00
	#[hash(skip)]
	pub message: Option<Vec<u8>>,
	/// 0x04, none at the queue's end
	#[hash(skip)]
	pub next: Option<QueueNodeRef>,
}

/// The multiplayer object's queue (its NETQ record), as the key of its
/// `DataIO` slots.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct TheNetQueue;

#[derive(Default, Fields)]
pub struct NetQueue {
	/// 0x00, "NETQ"
	pub io: DataIOBase,
	/// 0x1c
	#[hash(skip)]
	pub head: Option<QueueNodeRef>,
	/// 0x20, where the methods last left their walk of the queue: the node
	/// that net_queue_search finds and net_queue_peek reads.
	#[hash(skip)]
	pub cursor: Option<QueueNodeRef>,
	/// The queue's nodes, which only it points to.
	#[hash(skip)]
	pub nodes: NodeStore<QueueNode>,
}

impl NetQueue {
	/// A node's bytes, which operator new allocates.
	pub const NODE_SIZE: u32 = 8;
	/// The bytes of a saved queue's count, before its messages.
	pub const COUNT_SIZE: u32 = 4;
}

const STR_NET_QUEUE_BAD_COUNT: &[u8] = b"FNetQueue::readData  bad itotalnodes count...\n";

/// What net_queue_add leaves in eax on each of its paths: the new message
/// (`message`), the new node where the queue was empty, the old first node
/// where the message goes before it by its sender, or the new message's
/// sender.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Added {
	Message,
	Node(QueueNodeRef),
	OldFirst(QueueNodeRef),
	Sender(u32),
}

// A message's head's fields, as the queue reads them. A message shorter
// than its head (another machine's, which the poll queues as it came) has
// zeros past its bytes, where the original reads on past its block.
fn size_of(m: &[u8]) -> u32 {
	save_load(m, 0x00)
}
fn kind_of(m: &[u8]) -> u32 {
	save_load(m, 0x04)
}
fn from_of(m: &[u8]) -> u32 {
	save_load::<i32>(m, 0x10) as u32
}
fn due_turn_slice_of(m: &[u8]) -> u32 {
	save_load(m, 0x28)
}
fn turn_slice_elapsed_ms(m: &[u8]) -> u32 {
	save_load(m, 0x2c)
}

/// The bytes of a message's head, which mp_message_make makes whole.
const HEAD_SIZE: u32 = 0x30;

/// A block of `size` bytes for a message from operator new; none where the
/// heap's request is too large for it.
fn new_message(size: u32) -> Option<Vec<u8>> {
	if size > 0xffff_ffe0 {
		return None;
	}
	Some(vec![0; size as usize])
}

/// Whether a save keeps the message: one not due within the two steps that
/// a new message's head is due after (0x0046f640, inlined, as in
/// MessageHead::make), or a unit's move, a unit or a city, which the save's
/// own units and cities do not replace [guess: the reason].
fn queue_saves(step: i32, m: &[u8]) -> bool {
	let soonest = (step as u32).wrapping_add(2);
	if due_turn_slice_of(m) > soonest {
		return true;
	}
	let kind = kind_of(m);
	kind == MessageKind::UnitUpkeep as u32
		|| kind == MessageKind::AiAction as u32
		|| kind == MessageKind::CityUpkeep as u32
}

impl NetQueue {
	/// (0x00483fb0, net_queue_construct) The DataIO "NETQ" (0x00685248), its
	/// vtable the queue's (0x006672fc), with no nodes and no cursor.
	pub fn new() -> Self {
		let mut q = NetQueue {
			io: DataIOBase::new(),
			..NetQueue::default()
		};
		q.io.vtable = vtable!(NET_QUEUE_VTABLE);
		q.io.fourcc = fourcc(b"NETQ");
		q.head = None;
		q.cursor = None;
		q
	}

	/// The walk of write and record_size: from the first node, the cursor on
	/// each in turn, up to the queue's end or a node without a message, where
	/// the cursor stays; `each` takes the messages before it.
	fn walk(&mut self, mut each: impl FnMut(&[u8])) {
		self.cursor = self.head;
		while let Some(at) = self.cursor {
			let Some(m) = self.nodes[at].message.as_deref() else {
				return;
			};
			each(m);
			self.cursor = self.nodes[at].next;
		}
	}

	/// (0x00484420, net_queue_write_data) The count, then each message that a save
	/// keeps (queue_saves), whole, to `bytes`; it returns the bytes written.
	pub fn write_data(gs: &mut GameState, bytes: &mut [u8]) -> u32 {
		let step = gs.mp_peer.turn_slice;
		let q = &mut gs.mp_peer.queue;
		// The count first, then the messages after it, and the count again as
		// the copy counted them.
		let mut count = 0u32;
		q.walk(|m| count += u32::from(queue_saves(step, m)));
		store(bytes, 0, count);
		count = 0;
		let mut at = NetQueue::COUNT_SIZE;
		q.walk(|m| {
			if !queue_saves(step, m) {
				return;
			}
			// Its head's size of bytes, those past the message's own zero,
			// where the original copies on past its block.
			let size = size_of(m);
			let to = &mut bytes[at as usize..(at + size) as usize];
			let held = m.len().min(to.len());
			to[..held].copy_from_slice(&m[..held]);
			to[held..].fill(0);
			at += size;
			count += 1;
		});
		store(bytes, 0, count);
		at
	}

	/// (0x00484520, net_queue_total_data_size) The bytes NetQueue::write_data writes.
	pub fn total_data_size(gs: &mut GameState) -> u32 {
		let step = gs.mp_peer.turn_slice;
		let mut size = NetQueue::COUNT_SIZE;
		gs.mp_peer.queue.walk(|m| {
			if queue_saves(step, m) {
				size = size.wrapping_add(size_of(m));
			}
		});
		size
	}

	/// (0x00483fe0, net_queue_delete) The vtable's slot 0, the scalar deleting
	/// destructor: the destructor, then the queue freed where `free`
	/// is set; the queue is the network object's, freed with it.
	pub fn delete_queue(&mut self) {
		self.io.vtable = vtable!(DATAIO_VTABLE);
	}

	/// (0x00484010, net_queue_clear_all) Every node freed, the queue left empty;
	/// their messages are not freed, and leak.
	pub fn clear_all(&mut self) {
		while let Some(node) = self.head {
			self.cursor = self.nodes[node].next;
			self.nodes.remove(node);
			self.head = self.cursor;
		}
	}

	/// (0x00484040, net_queue_add) `message` kept in its place: after those due
	/// at an earlier step (the head's due_turn_slice), of those due at the same step
	/// after those sent earlier in theirs (`time`), then by kind, then by sender.
	/// Each comparison is the original's own, unsigned, and each pass compares
	/// only the field before it again, not all of them: of the same time, by
	/// kind whatever the step; and the last pass compares the others' senders
	/// with the new message's kind (0x004841fb), not its sender: where a message
	/// ties the first's step, time and kind, and the first's sender is at least
	/// the new kind and at most the new sender, the original links it after no
	/// node, a write to 4 (0x0048424c), which needs senders numbered 11 or
	/// more, as the kinds the poll queues are 0x0b and up (0x004690ee): only
	/// another machine's forged messages reach it, and here the message goes
	/// first. What it gives back is what the original's paths leave in eax.
	pub fn add(&mut self, message: Vec<u8>) -> Added {
		let (m_due, m_time, m_kind, m_from) = (
			due_turn_slice_of(&message),
			turn_slice_elapsed_ms(&message),
			kind_of(&message),
			from_of(&message),
		);
		self.cursor = self.head;
		if self.head.is_none() {
			let node = self.nodes.insert(QueueNode {
				message: Some(message),
				next: None,
			});
			self.head = Some(node);
			self.cursor = Some(node);
			return Added::Node(node);
		}
		let node = self.nodes.insert(QueueNode {
			message: Some(message),
			next: None,
		});
		// The nodes before and at the place, `before` none while the place is
		// the first.
		let mut before: Option<QueueNodeRef> = None;
		// A node without a message (one a cut-short save's read left) has a
		// head of zeros, where the original reads through its null.
		let msg = |queue: &NetQueue, n: QueueNodeRef| -> (u32, u32, u32, u32) {
			let m = queue.nodes[n].message.as_deref().unwrap_or(&[]);
			(
				due_turn_slice_of(m),
				turn_slice_elapsed_ms(m),
				kind_of(m),
				from_of(m),
			)
		};
		let first = |queue: &NetQueue| msg(queue, queue.head.expect("the queue's first node"));
		let step_on = |queue: &mut NetQueue, before: &mut Option<QueueNodeRef>| {
			let at = queue.cursor.expect("the cursor's node");
			*before = Some(at);
			queue.cursor = queue.nodes[at].next;
		};
		let append = |queue: &mut NetQueue, before: Option<QueueNodeRef>| {
			queue.nodes[before.expect("the node before the end")].next = Some(node);
			queue.cursor = Some(node);
		};
		let push_front = |queue: &mut NetQueue| {
			queue.nodes[node].next = queue.head;
			queue.head = Some(node);
		};
		// Linked before the cursor's node: after `before`, or where there
		// is none (the cursor still at the first), as the first.
		let insert = |queue: &mut NetQueue, before: Option<QueueNodeRef>| {
			queue.nodes[node].next = queue.cursor;
			match before {
				Some(before) => queue.nodes[before].next = Some(node),
				None => queue.head = Some(node),
			}
		};

		// By the due step.
		while let Some(at) = self.cursor
			&& msg(self, at).0 < m_due
		{
			step_on(self, &mut before);
		}
		let Some(at) = self.cursor else {
			append(self, before);
			return Added::Message;
		};
		if before.is_none() && m_due < first(self).0 {
			push_front(self);
			return Added::Message;
		}
		if m_due != msg(self, at).0 {
			insert(self, before);
			return Added::Message;
		}

		// Of the same step, by the time.
		while let Some(at) = self.cursor {
			let (due, time, _, _) = msg(self, at);
			if !(due == m_due && time < m_time) {
				break;
			}
			step_on(self, &mut before);
		}
		let Some(at) = self.cursor else {
			append(self, before);
			return Added::Message;
		};
		if before.is_none() && m_time < first(self).1 {
			push_front(self);
			return Added::Message;
		}
		if m_time != msg(self, at).1 {
			insert(self, before);
			return Added::Message;
		}

		// Of the same time, by the kind.
		while let Some(at) = self.cursor {
			let (_, time, kind, _) = msg(self, at);
			if !(time == m_time && kind < m_kind) {
				break;
			}
			step_on(self, &mut before);
		}
		let Some(at) = self.cursor else {
			append(self, before);
			return Added::Message;
		};
		if before.is_none() && m_kind < first(self).2 {
			push_front(self);
			return Added::Message;
		}
		if m_kind != msg(self, at).2 {
			insert(self, before);
			return Added::Message;
		}

		// Of the same kind, by the sender, against the new message's kind.
		while let Some(at) = self.cursor {
			let (_, time, kind, from) = msg(self, at);
			if !(time == m_time && kind == m_kind && from < m_kind) {
				break;
			}
			step_on(self, &mut before);
		}
		if self.cursor.is_none() {
			append(self, before);
			return Added::Message;
		}
		if before.is_none() && m_from < first(self).3 {
			let old_first = self.head.expect("the queue's first node");
			push_front(self);
			return Added::OldFirst(old_first);
		}
		insert(self, before);
		Added::Sender(m_from)
	}

	/// (0x00484260, net_queue_get) The first message if it is due at `step`,
	/// its node freed, else none (0); the caller releases the message
	/// (0x0046911c). Those before it that were due at an earlier step are dropped
	/// on the way, their nodes freed and their messages neither handled nor
	/// freed; a node without a message stops the walk. The cursor is left at
	/// the node freed last.
	pub fn get(&mut self, step: u32) -> Option<Vec<u8>> {
		self.cursor = self.head;
		self.head?;
		while let Some(n) = self.head {
			match self.nodes[n].message.as_deref() {
				Some(m) if due_turn_slice_of(m) < step => {}
				_ => break,
			}
			self.head = self.nodes[n].next;
			if let Some(cursor) = self.cursor {
				self.nodes.remove(cursor);
			}
			self.cursor = self.head;
		}
		let n = self.head?;
		match self.nodes[n].message.as_deref() {
			Some(m) if due_turn_slice_of(m) == step => {}
			_ => return None,
		}
		self.head = self.nodes[n].next;
		let taken = self.cursor;
		let mut message = None;
		if let Some(taken) = taken {
			message = self.nodes[taken].message.take();
			self.nodes.remove(taken);
		}
		message
	}

	/// (0x004842e0, net_queue_read) The queue read from `bytes`, as
	/// NetQueue::write_data wrote it: the count, then the messages one after
	/// another, each copied into a block of its own, the old nodes left as
	/// they are. It returns the bytes read: 4 for a count of none, which
	/// leaves the queue as it was. A message whose block cannot be had ends
	/// the read (OutputDebugStringA of 0x00685250's text) with the bytes
	/// before it, its node linked without a message. So does a message that
	/// does not hold its head or runs past the save's end, and the first
	/// message as the others, where the original copies from past the
	/// save's buffer, or into the null of a first block refused.
	pub fn read_data(&mut self, bytes: &[u8]) -> u32 {
		// Each message's size, the first dword of its head.
		let size_at = |at: u32| save_load::<u32>(bytes, at);
		// The message at `at` of `size` bytes, where the save holds it whole
		// and it holds its head.
		let message_at = |at: u32, size: u32| {
			let held = size >= HEAD_SIZE && u64::from(at) + u64::from(size) <= bytes.len() as u64;
			let mut message = new_message(size).filter(|_| held)?;
			message.copy_from_slice(&bytes[at as usize..(at + size) as usize]);
			Some(message)
		};
		let count: i32 = save_load(bytes, 0);
		let mut at = NetQueue::COUNT_SIZE;
		if count != 0 {
			let size = size_at(at);
			let node = self.nodes.insert(QueueNode::default());
			self.head = Some(node);
			self.cursor = Some(node);
			let Some(message) = message_at(at, size) else {
				civ3_core::process::debug_output(STR_NET_QUEUE_BAD_COUNT);
				return at;
			};
			at += size;
			self.nodes[node].message = Some(message);
			self.nodes[node].next = None;
		}
		for _ in 1..count {
			let size = size_at(at);
			let node = self.nodes.insert(QueueNode::default());
			let cursor = self.cursor.expect("the cursor's node");
			self.nodes[cursor].next = Some(node);
			self.cursor = Some(node);
			let Some(message) = message_at(at, size) else {
				civ3_core::process::debug_output(STR_NET_QUEUE_BAD_COUNT);
				return at;
			};
			self.nodes[node].message = Some(message);
			at += size;
			self.nodes[node].next = None;
		}
		at
	}

	/// (0x00484580, net_queue_search) The cursor moved on to the next node
	/// whose message is of `kind`, or to the queue's end; its eax that message,
	/// or none. Its callers' walks (mp_forget_city, the senders' search for a
	/// step) set the cursor to the first node before them, so it is a node of
	/// the queue, though get leaves it at the node it freed.
	pub fn search(&mut self, kind: MessageKind) -> Option<&[u8]> {
		self.cursor?;
		loop {
			let at = self.cursor.expect("the cursor's node");
			self.cursor = self.nodes[at].next;
			let next = self.cursor?;
			if let Some(m) = self.nodes[next].message.as_deref()
				&& kind_of(m) == kind as u32
			{
				return self.nodes[next].message.as_deref();
			}
		}
	}

	/// (0x004845b0, net_queue_peek) The cursor's message, or none; the
	/// cursor is a node of the queue, as search's.
	pub fn peek(&mut self) -> Option<&[u8]> {
		let at = self.cursor?;
		self.nodes[at].message.as_deref()
	}
}
