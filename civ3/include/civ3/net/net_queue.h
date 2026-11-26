// The network game's queue of held messages (FNetQueue, by its read's error
// text at 0x00685250), the network object's `queue` at mp_object+0x216c:
// the messages that the poll (0x00468b70) takes from the layer and does not
// act on at once, kept in the order they are to be handled until the step
// that their heads name, when the poll takes them back one by one
// (net_queue_take) and hands them to their handlers (0x0046f8b0). A saved
// game holds it: it is a DataIO ("NETQ", 0x00483fb0), whose vtable
// (0x006672fc) writes and reads the messages themselves rather than a block
// of its fields.
//
// A node holds a message, a block of the heap that the layer received it
// in, and the next node. The queue frees its nodes, never their messages:
// the poll releases a message it took once its handler has run (0x00468cf2),
// to DirectPlay where it holds DirectPlay's buffer (0x00468d26) or to the
// heap (0x0046911c); those that the queue drops or clears are neither
// handled nor freed, and leak.
#pragma once

#include "civ3/engine/dataio.h"
#include "civ3/guest/native.h"
#include "civ3/net/message.h"
#include "civ3/guest/view.h"
#include "civ3/guest/word.h"

#include <cstdint>

namespace civ3::net {

struct QueueNode;

struct QueueNodeLayout {
	gaddr<MessageHead> message;        // 0x00
	gaddr<QueueNode> next;             // 0x04, none at the queue's end
};
static_assert(offsetof(QueueNodeLayout, next) == 0x04);
static_assert(sizeof(QueueNodeLayout) == 0x08);

struct QueueNode : View<QueueNode, QueueNodeLayout> {
	using View::View;
	CIV3_FIELDS(message, next)
};

struct NetQueueLayout {
	embed<DataIO> io;                  // 0x00, "NETQ"
	gaddr<QueueNode> head;             // 0x1c
	// Where the methods last left their walk of the queue: the node that
	// net_queue_next_of_kind finds and net_queue_current reads.
	gaddr<QueueNode> cursor;           // 0x20
};
static_assert(offsetof(NetQueueLayout, head) == 0x1c);
static_assert(offsetof(NetQueueLayout, cursor) == 0x20);
static_assert(sizeof(NetQueueLayout) == 0x24);

struct NetQueue : View<NetQueue, NetQueueLayout> {
	using View::View;
	CIV3_FIELDS(io, head, cursor)

	// A node's bytes, which operator new allocates.
	static constexpr uint32_t node_size = sizeof(QueueNodeLayout);
	// The bytes of a saved queue's count, before its messages.
	static constexpr uint32_t count_size = 4;
};

// (0x00483fb0, net_queue_construct) The DataIO "NETQ" (0x00685248), its
// vtable the queue's (0x006672fc), with no nodes and no cursor. Its eax is
// the queue.
NetQueue queue_construct(rc::Cpu& c, NetQueue q);
// (0x00484000, net_queue_destruct) The queue's vtable put back, then the
// DataIO's end, which puts the base's back. The nodes stay allocated: no
// caller clears the queue first (the network object's destructor,
// 0x00468210, and the end of its static object, 0x004680f0). Its eax is
// the caller's, as the DataIO's end leaves it.
void queue_destruct(rc::Cpu& c, NetQueue q);
// (0x00483fe0, net_queue_delete) The vtable's slot 0, the scalar deleting
// destructor: the destructor, then the queue freed where bit 0 of `flags`
// is set. Its eax is the queue.
NetQueue queue_delete(rc::Cpu& c, NetQueue q, uint32_t flags);
// (0x00484010, net_queue_clear) Every node freed, the queue left empty;
// their messages are not freed, and leak.
void queue_clear(rc::Cpu& c, NetQueue q);
// (0x00484040, net_queue_add) `message` kept in its place: after those due
// at an earlier step (the head's due_step), of those due at the same step
// after those sent earlier in theirs (`time`), then by kind, then by sender.
// Each comparison is the original's own, unsigned, and each pass compares
// only the field before it again, not all of them: of the same time, by
// kind whatever the step; and the last pass compares the others' senders
// with the new message's kind (0x004841fb), not its sender: where a message
// ties the first's step, time and kind, and the first's sender is at least
// the new kind and at most the new sender, it is linked after no node, a
// write to 4 (0x0048424c), which needs senders numbered 11 or more, as the
// kinds the poll queues are 0x0b and up (0x004690ee). Its eax is what
// the original's paths leave there: the new message, the new node where the
// queue was empty, the old first node where a message goes before it by its
// sender, or the new message's sender.
Word queue_add(rc::Cpu& c, NetQueue q, MessageHead message);
// (0x00484260, net_queue_take) The first message if it is due at `step`,
// its node freed, else none (0); the caller releases the message
// (0x0046911c). Those before it that were due at an earlier step are dropped
// on the way, their nodes freed and their messages neither handled nor
// freed; a node without a message stops the walk.
MessageHead queue_take(rc::Cpu& c, NetQueue q, uint32_t step);
// (0x004842e0, net_queue_read) The queue read from `bytes`, as queue_write
// wrote it: the count, then the messages one after another, each copied
// into a block of its own, the old nodes left as they are. It returns the
// bytes read: 4 for a count of none, which leaves the queue as it was. A
// message whose block cannot be had ends the read (OutputDebugStringA of
// 0x00685250's text) with the bytes before it.
uint32_t queue_read(rc::Cpu& c, NetQueue q, gaddr<const void> bytes);
// (0x00484420, net_queue_write) The count, then each message that a save
// keeps (queue_saves), whole, to `bytes`; it returns the bytes written.
uint32_t queue_write(rc::Cpu& c, NetQueue q, gaddr<void> bytes);
// (0x00484520, net_queue_record_size) The bytes queue_write writes.
uint32_t queue_record_size(rc::Cpu& c, NetQueue q);
// (0x00484580, net_queue_next_of_kind) The cursor moved on to the next node
// whose message is of `kind`, or to the queue's end; its eax that message,
// or none.
MessageHead queue_next_of_kind(rc::Cpu& c, NetQueue q, MessageKind kind);
// (0x004845b0, net_queue_current) The cursor's message, or none.
gaddr<MessageHead> queue_current(rc::Cpu& c, NetQueue q);

} // namespace civ3::net

CIV3_NATIVE(thiscall, civ3::net::queue_construct, net_queue_construct);
CIV3_NATIVE(thiscall, civ3::net::queue_destruct, net_queue_destruct);
CIV3_NATIVE(thiscall, civ3::net::queue_delete, net_queue_delete);
CIV3_NATIVE(thiscall, civ3::net::queue_clear, net_queue_clear);
CIV3_NATIVE(thiscall, civ3::net::queue_add, net_queue_add);
CIV3_NATIVE(thiscall, civ3::net::queue_take, net_queue_take);
CIV3_NATIVE(thiscall, civ3::net::queue_read, net_queue_read);
CIV3_NATIVE(thiscall, civ3::net::queue_write, net_queue_write);
CIV3_NATIVE(thiscall, civ3::net::queue_record_size, net_queue_record_size);
CIV3_NATIVE(thiscall, civ3::net::queue_next_of_kind, net_queue_next_of_kind);
CIV3_NATIVE(thiscall, civ3::net::queue_current, net_queue_current);
