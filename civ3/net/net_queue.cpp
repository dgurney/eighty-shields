// The network game's queue of held messages (civ3/include/civ3/net/net_queue.h).

#include "civ3/guest/bytes.h"
#include "civ3/engine/native/dataio.h"
#include "civ3/guest/override.h"

namespace {
namespace source_literals {

CIV3_STRING(str_net_queue_bad_count, "FNetQueue::readData  bad itotalnodes count...\n");

} // namespace source_literals
} // namespace

#include "civ3/net/net_queue.h"

#include "civ3/crt/runtime.h"
#include "civ3/net/mp_object.h"
#include "platform/process.h"


namespace civ3::net {

namespace {

// A node from operator new, cleared where it was had: a failed allocation
// leaves none, whose fields the callers then write, as the original's do.
QueueNode new_node(rc::Cpu& c) {
	const QueueNode node = QueueNode(c, direct<crt::operator_new>(c, NetQueue::node_size).as<QueueNode>());
	if (node) {
		node.message().set(0);
		node.next().set(0);
	}
	return node;
}

void free_node(rc::Cpu& c, QueueNode node) { direct<crt::operator_delete>(c, node.ptr()); }

// Whether a save keeps the message: one not due within the two steps that a
// new message's head is due after (0x0046f640, inlined, as in
// net::message_make), or a unit's move, a unit or a city, which the save's
// own units and cities do not replace [guess: the reason].
bool queue_saves(const rc::Cpu& c, MessageHead m) {
	const uint32_t soonest = static_cast<uint32_t>(the_mp_object(c).step().get()) + 2;
	if (m.due_step() > soonest) return true;
	const MessageKind kind = m.kind();
	return kind == MessageKind::unit_moved || kind == MessageKind::unit || kind == MessageKind::city;
}

// The node's message, which a walk tests before it reads the message's fields.
MessageHead message_of(const rc::Cpu& c, QueueNode node) { return {c, node.message().get()}; }

} // namespace

NetQueue queue_construct(rc::Cpu& c, NetQueue q) {
	civ3::direct<civ3::engine::dataio_construct>(c, q.as<civ3::DataIO>());
	q.io().vtable() = CIV3_VTABLE(net_queue_vtable);
	q.io().fourcc() = fourcc("NETQ");
	q.head().set(0);
	q.cursor().set(0);
	return q;
}

void queue_destruct(rc::Cpu& c, NetQueue q) {
	q.io().vtable() = CIV3_VTABLE(net_queue_vtable);
	civ3::direct<civ3::engine::dataio_destruct>(c, q.as<civ3::DataIO>());
}

NetQueue queue_delete(rc::Cpu& c, NetQueue q, uint32_t flags) {
	direct<queue_destruct>(c, q);
	if (flags & 1) direct<crt::operator_delete>(c, q.ptr());
	return q;
}

void queue_clear(rc::Cpu& c, NetQueue q) {
	while (q.head().get()) {
		const QueueNode node = *q.head();
		q.cursor().set(node.next().get());
		if (node) free_node(c, node);
		q.head().set(q.cursor().get());
	}
}

Word queue_add(rc::Cpu& c, NetQueue q, MessageHead m) {
	q.cursor().set(q.head().get());
	if (!q.head().get()) {
		const QueueNode node = new_node(c);
		q.head().set(node);
		q.cursor().set(node);
		node.message().set(m);
		return node;
	}
	const QueueNode node = new_node(c);
	node.message().set(m);
	// The nodes before and at the place, `before` none while the place is
	// the first.
	QueueNode before = QueueNode::none(c);
	const auto at = [&] { return QueueNode(c, q.cursor().get()); };
	const auto first = [&] { return message_of(c, *q.head()); };
	const auto step_on = [&] {
		before = at();
		q.cursor().set(before.next().get());
	};
	const auto append = [&] {
		before.next().set(node);
		q.cursor().set(node);
	};
	const auto push_front = [&] {
		node.next().set(q.head().get());
		q.head().set(node);
	};
	const auto insert = [&] {
		node.next().set(at());
		before.next().set(node);
	};

	// By the due step.
	while (at() && message_of(c, at()).due_step() < m.due_step()) step_on();
	if (!at()) return append(), m;
	if (!before && m.due_step() < first().due_step()) return push_front(), m;
	if (m.due_step() != message_of(c, at()).due_step()) return insert(), m;

	// Of the same step, by the time.
	while (message_of(c, at()).due_step() == m.due_step() && message_of(c, at()).time() < m.time()) {
		step_on();
		if (!at()) break;
	}
	if (!at()) return append(), m;
	if (!before && m.time() < first().time()) return push_front(), m;
	if (m.time() != message_of(c, at()).time()) return insert(), m;

	// Of the same time, by the kind.
	const auto kind_of = [](MessageHead h) { return static_cast<uint32_t>(h.kind().get()); };
	while (message_of(c, at()).time() == m.time() && kind_of(message_of(c, at())) < kind_of(m)) {
		step_on();
		if (!at()) break;
	}
	if (!at()) return append(), m;
	if (!before && kind_of(m) < kind_of(first())) return push_front(), m;
	if (kind_of(m) != kind_of(message_of(c, at()))) return insert(), m;

	// Of the same kind, by the sender, against the new message's kind.
	const auto from_of = [](MessageHead h) { return static_cast<uint32_t>(h.from().get()); };
	while (message_of(c, at()).time() == m.time() && kind_of(message_of(c, at())) == kind_of(m) &&
	       from_of(message_of(c, at())) < kind_of(m)) {
		step_on();
		if (!at()) break;
	}
	if (!at()) return append(), m;
	if (!before && from_of(m) < from_of(first())) {
		const gaddr<QueueNode> old_first = q.head().get();
		push_front();
		return old_first;
	}
	insert();
	return from_of(m);
}

MessageHead queue_take(rc::Cpu& c, NetQueue q, uint32_t step) {
	q.cursor().set(q.head().get());
	if (!q.head().get()) return MessageHead::none(c);
	for (QueueNode n = *q.head(); n; n = *q.head()) {
		const MessageHead m = message_of(c, n);
		if (!m || m.due_step() >= step) break;
		q.head().set(n.next().get());
		if (q.cursor().get()) free_node(c, *q.cursor());
		q.cursor().set(q.head().get());
	}
	const QueueNode n(c, q.head().get());
	if (!n) return MessageHead::none(c);
	const MessageHead m = message_of(c, n);
	if (!m || m.due_step() != step) return MessageHead::none(c);
	q.head().set(n.next().get());
	const QueueNode taken = *q.cursor();
	const gaddr<MessageHead> message = taken.message().get();
	if (taken) free_node(c, taken);
	return MessageHead(c, message);
}

uint32_t queue_read(rc::Cpu& c, NetQueue q, gaddr<const void> bytes) {
	const Bytes saved(c, bytes);
	const int32_t count = saved.at<int32_t>(0);
	uint32_t at = NetQueue::count_size;
	if (count != 0) {
		const uint32_t size = saved.at<MessageHead>(at).size().get();
		const QueueNode node = new_node(c);
		q.head().set(node);
		q.cursor().set(node);
		const gaddr<void> message = direct<crt::operator_new>(c, size);
		Bytes(c, message).copy_forward(c, saved + at, size);
		at += size;
		q.head()->message().set(message.as<MessageHead>());
		q.head()->next().set(0);
	}
	for (int32_t i = 1; i < count; ++i) {
		const uint32_t size = saved.at<MessageHead>(at).size().get();
		const QueueNode node = new_node(c);
		q.cursor()->next().set(node);
		q.cursor().set(q.cursor()->next().get());
		const gaddr<void> message = direct<crt::operator_new>(c, size);
		if (!message) {
			platform::process::debug_output(c, civ3::host_text(c, ::source_literals::str_net_queue_bad_count.ptr()));
			return at;
		}
		Bytes(c, message).copy_forward(c, saved + at, size);
		q.cursor()->message().set(message.as<MessageHead>());
		at += size;
		q.cursor()->next().set(0);
	}
	return at;
}

namespace {

// The walk of queue_write and queue_record_size: from the first node, the
// cursor on each in turn, up to the queue's end or a node without a
// message, where the cursor stays; `each` takes the messages before it.
template <class F> void walk(const rc::Cpu& c, NetQueue q, F each) {
	for (q.cursor().set(q.head().get()); q.cursor().get(); q.cursor().set(q.cursor()->next().get())) {
		const MessageHead m = message_of(c, *q.cursor());
		if (!m) return;
		each(m);
	}
}

} // namespace

uint32_t queue_write(rc::Cpu& c, NetQueue q, gaddr<void> bytes) {
	// The count first, then the messages after it, and the count again as
	// the copy counted them.
	uint32_t count = 0;
	walk(c, q, [&](MessageHead m) { count += queue_saves(c, m) ? 1 : 0; });
	Bytes(c, bytes).at<uint32_t>(0) = count;
	count = 0;
	uint32_t at = NetQueue::count_size;
	walk(c, q, [&](MessageHead m) {
		if (!queue_saves(c, m)) return;
		(Bytes(c, bytes) + at).copy_forward(c, civ3::bytes_of(m), m.size());
		at += m.size();
		++count;
	});
	Bytes(c, bytes).at<uint32_t>(0) = count;
	return at;
}

uint32_t queue_record_size(rc::Cpu& c, NetQueue q) {
	uint32_t size = NetQueue::count_size;
	walk(c, q, [&](MessageHead m) { size += queue_saves(c, m) ? m.size().get() : 0; });
	return size;
}

MessageHead queue_next_of_kind(rc::Cpu& c, NetQueue q, MessageKind kind) {
	if (!q.cursor().get()) return MessageHead::none(c);
	for (;;) {
		q.cursor().set(q.cursor()->next().get());
		if (!q.cursor().get()) return MessageHead::none(c);
		const MessageHead m = message_of(c, *q.cursor());
		if (m && m.kind() == kind) return m;
	}
}

gaddr<MessageHead> queue_current(rc::Cpu&, NetQueue q) {
	return q.cursor().get() ? q.cursor()->message().get() : 0;
}

} // namespace civ3::net

CIV3_ADAPTER(net_queue_construct, civ3::net::queue_construct);
CIV3_ADAPTER(net_queue_destruct, civ3::net::queue_destruct);
CIV3_ADAPTER(net_queue_delete, civ3::net::queue_delete);
CIV3_ADAPTER(net_queue_clear, civ3::net::queue_clear);
CIV3_ADAPTER(net_queue_add, civ3::net::queue_add);
CIV3_ADAPTER(net_queue_take, civ3::net::queue_take);
CIV3_ADAPTER(net_queue_read, civ3::net::queue_read);
CIV3_ADAPTER(net_queue_write, civ3::net::queue_write);
CIV3_ADAPTER(net_queue_record_size, civ3::net::queue_record_size);
CIV3_ADAPTER(net_queue_next_of_kind, civ3::net::queue_next_of_kind);
CIV3_ADAPTER(net_queue_current, civ3::net::queue_current);
