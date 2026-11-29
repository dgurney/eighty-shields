// The network game's queue of held messages (civ3/include/civ3/net/net_queue.h).

#include "civ3/net/state.h"
#include "civ3/raw.h"
#include "civ3/engine/dataio.h"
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
QueueNode new_node() {
	const QueueNode node = QueueNode(crt::operator_new(NetQueue::node_size).as<QueueNode>());
	if (node) {
		node.message().set(0);
		node.next().set(0);
	}
	return node;
}

void free_node(QueueNode node) { crt::operator_delete(node.ptr()); }

// Whether a save keeps the message: one not due within the two steps that a
// new message's head is due after (0x0046f640, inlined, as in
// net::message_make), or a unit's move, a unit or a city, which the save's
// own units and cities do not replace [guess: the reason].
bool queue_saves(MessageHead m) {
	const uint32_t soonest = static_cast<uint32_t>(the_mp_object().step().get()) + 2;
	if (m.due_step() > soonest) return true;
	const MessageKind kind = m.kind();
	return kind == MessageKind::unit_moved || kind == MessageKind::unit || kind == MessageKind::city;
}

// The node's message, which a walk tests before it reads the message's fields.
MessageHead message_of(QueueNode node) { return {node.message().get()}; }

} // namespace

NetQueue queue_construct(NetQueue q) {
	civ3::engine::dataio_construct(q.as<civ3::DataIO>());
	q.io().vtable() = CIV3_VTABLE(net_queue_vtable);
	q.io().fourcc() = fourcc("NETQ");
	q.head().set(0);
	q.cursor().set(0);
	return q;
}

void queue_destruct(NetQueue q) {
	q.io().vtable() = CIV3_VTABLE(net_queue_vtable);
	civ3::engine::dataio_destruct(q.as<civ3::DataIO>());
}

NetQueue queue_delete(NetQueue q, uint32_t flags) {
	queue_destruct(q);
	if (flags & 1) crt::operator_delete(q.ptr());
	return q;
}

void queue_clear(NetQueue q) {
	while (q.head().get()) {
		const QueueNode node = *q.head();
		q.cursor().set(node.next().get());
		if (node) free_node(node);
		q.head().set(q.cursor().get());
	}
}

Word queue_add(NetQueue q, MessageHead m) {
	q.cursor().set(q.head().get());
	if (!q.head().get()) {
		const QueueNode node = new_node();
		q.head().set(node);
		q.cursor().set(node);
		node.message().set(m);
		return node;
	}
	const QueueNode node = new_node();
	node.message().set(m);
	// The nodes before and at the place, `before` none while the place is
	// the first.
	QueueNode before = QueueNode::none();
	const auto at = [&] { return QueueNode(q.cursor().get()); };
	const auto first = [&] { return message_of(*q.head()); };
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
	while (at() && message_of(at()).due_step() < m.due_step()) step_on();
	if (!at()) return append(), m;
	if (!before && m.due_step() < first().due_step()) return push_front(), m;
	if (m.due_step() != message_of(at()).due_step()) return insert(), m;

	// Of the same step, by the time.
	while (message_of(at()).due_step() == m.due_step() && message_of(at()).time() < m.time()) {
		step_on();
		if (!at()) break;
	}
	if (!at()) return append(), m;
	if (!before && m.time() < first().time()) return push_front(), m;
	if (m.time() != message_of(at()).time()) return insert(), m;

	// Of the same time, by the kind.
	const auto kind_of = [](MessageHead h) { return static_cast<uint32_t>(h.kind().get()); };
	while (message_of(at()).time() == m.time() && kind_of(message_of(at())) < kind_of(m)) {
		step_on();
		if (!at()) break;
	}
	if (!at()) return append(), m;
	if (!before && kind_of(m) < kind_of(first())) return push_front(), m;
	if (kind_of(m) != kind_of(message_of(at()))) return insert(), m;

	// Of the same kind, by the sender, against the new message's kind.
	const auto from_of = [](MessageHead h) { return static_cast<uint32_t>(h.from().get()); };
	while (message_of(at()).time() == m.time() && kind_of(message_of(at())) == kind_of(m) &&
	       from_of(message_of(at())) < kind_of(m)) {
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

MessageHead queue_take(NetQueue q, uint32_t step) {
	q.cursor().set(q.head().get());
	if (!q.head().get()) return MessageHead::none();
	for (QueueNode n = *q.head(); n; n = *q.head()) {
		const MessageHead m = message_of(n);
		if (!m || m.due_step() >= step) break;
		q.head().set(n.next().get());
		if (q.cursor().get()) free_node(*q.cursor());
		q.cursor().set(q.head().get());
	}
	const QueueNode n(q.head().get());
	if (!n) return MessageHead::none();
	const MessageHead m = message_of(n);
	if (!m || m.due_step() != step) return MessageHead::none();
	q.head().set(n.next().get());
	const QueueNode taken = *q.cursor();
	const gaddr<MessageHead> message = taken.message().get();
	if (taken) free_node(taken);
	return MessageHead(message);
}

uint32_t queue_read(NetQueue q, gaddr<const void> bytes) {
	const uint8_t* const saved = civ3::raw_bytes(bytes);
	// Each message's size, the first dword of its head.
	const auto size_at = [&](uint32_t at) { return civ3::load<uint32_t>(saved + at + offsetof(MessageHeadLayout, size)); };
	const int32_t count = civ3::load<int32_t>(saved);
	uint32_t at = NetQueue::count_size;
	if (count != 0) {
		const uint32_t size = size_at(at);
		const QueueNode node = new_node();
		q.head().set(node);
		q.cursor().set(node);
		const gaddr<void> message = crt::operator_new(size);
		civ3::copy_forward(civ3::raw_bytes(message), saved + at, size);
		at += size;
		q.head()->message().set(message.as<MessageHead>());
		q.head()->next().set(0);
	}
	for (int32_t i = 1; i < count; ++i) {
		const uint32_t size = size_at(at);
		const QueueNode node = new_node();
		q.cursor()->next().set(node);
		q.cursor().set(q.cursor()->next().get());
		const gaddr<void> message = crt::operator_new(size);
		if (!message) {
			platform::process::debug_output(civ3::host_text(::source_literals::str_net_queue_bad_count.ptr()));
			return at;
		}
		civ3::copy_forward(civ3::raw_bytes(message), saved + at, size);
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
template <class F> void walk(NetQueue q, F each) {
	for (q.cursor().set(q.head().get()); q.cursor().get(); q.cursor().set(q.cursor()->next().get())) {
		const MessageHead m = message_of(*q.cursor());
		if (!m) return;
		each(m);
	}
}

} // namespace

uint32_t queue_write(NetQueue q, gaddr<void> bytes) {
	// The count first, then the messages after it, and the count again as
	// the copy counted them.
	uint32_t count = 0;
	walk(q, [&](MessageHead m) { count += queue_saves(m) ? 1 : 0; });
	uint8_t* const out = civ3::raw_bytes(bytes);
	civ3::store<uint32_t>(out, count);
	count = 0;
	uint32_t at = NetQueue::count_size;
	walk(q, [&](MessageHead m) {
		if (!queue_saves(m)) return;
		civ3::copy_forward(out + at, civ3::raw_bytes(m.ptr()), m.size());
		at += m.size();
		++count;
	});
	civ3::store<uint32_t>(out, count);
	return at;
}

uint32_t queue_record_size(NetQueue q) {
	uint32_t size = NetQueue::count_size;
	walk(q, [&](MessageHead m) { size += queue_saves(m) ? m.size().get() : 0; });
	return size;
}

MessageHead queue_next_of_kind(NetQueue q, MessageKind kind) {
	if (!q.cursor().get()) return MessageHead::none();
	for (;;) {
		q.cursor().set(q.cursor()->next().get());
		if (!q.cursor().get()) return MessageHead::none();
		const MessageHead m = message_of(*q.cursor());
		if (m && m.kind() == kind) return m;
	}
}

gaddr<MessageHead> queue_current(NetQueue q) {
	return q.cursor().get() ? q.cursor()->message().get() : 0;
}

} // namespace civ3::net

