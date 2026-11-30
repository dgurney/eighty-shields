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
QueueNode* new_node() {
	QueueNode* node = static_cast<QueueNode*>(crt::operator_new(NetQueue::node_size));
	if (node) {
		node->message = 0;
		node->next = 0;
	}
	return node;
}

void free_node(QueueNode* node) { crt::operator_delete(node); }

// Whether a save keeps the message: one not due within the two steps that a
// new message's head is due after (0x0046f640, inlined, as in
// MessageHead::make), or a unit's move, a unit or a city, which the save's
// own units and cities do not replace [guess: the reason].
bool queue_saves(MessageHead* m) {
	const uint32_t soonest = static_cast<uint32_t>(the_mp_object().step) + 2;
	if (m->due_step > soonest) return true;
	const MessageKind kind = m->kind;
	return kind == MessageKind::unit_moved || kind == MessageKind::unit || kind == MessageKind::city;
}

// The node's message, which a walk tests before it reads the message's fields.
MessageHead* message_of(QueueNode* node) { return node->message; }

} // namespace

// The queue: its DataIO, "NETQ" and no messages.
NetQueue::NetQueue() {
	fourcc = civ3::fourcc("NETQ");
	head = 0;
	cursor = 0;
}

NetQueue* queue_construct(NetQueue* q) { return new (q) NetQueue; }

} // namespace civ3::net

void civ3::net::NetQueue::destruct() {
	NetQueue* q = this;
	static_cast<civ3::DataIO*>(q)->DataIO::destruct();
}

civ3::net::NetQueue* civ3::net::NetQueue::delete_queue(uint32_t flags) {
	NetQueue* q = this;
	q->NetQueue::destruct();
	if (flags & 1) crt::operator_delete(q);
	return q;
}

void civ3::net::NetQueue::clear() {
	NetQueue* q = this;
	while (q->head) {
		QueueNode* node = q->head;
		q->cursor = node->next;
		if (node) free_node(node);
		q->head = q->cursor;
	}
}

civ3::Word civ3::net::NetQueue::add(MessageHead* m) {
	NetQueue* q = this;
	q->cursor = q->head;
	if (!q->head) {
		QueueNode* node = new_node();
		q->head = node;
		q->cursor = node;
		node->message = m;
		return node;
	}
	QueueNode* node = new_node();
	node->message = m;
	// The nodes before and at the place, `before` none while the place is
	// the first.
	QueueNode* before = nullptr;
	const auto at = [&] { return static_cast<QueueNode*>(q->cursor); };
	const auto first = [&] { return message_of(q->head); };
	const auto step_on = [&] {
		before = at();
		q->cursor = before->next;
	};
	const auto append = [&] {
		before->next = node;
		q->cursor = node;
	};
	const auto push_front = [&] {
		node->next = q->head;
		q->head = node;
	};
	const auto insert = [&] {
		node->next = at();
		before->next = node;
	};

	// By the due step.
	while (at() && message_of(at())->due_step < m->due_step) step_on();
	if (!at()) return append(), m;
	if (!before && m->due_step < first()->due_step) return push_front(), m;
	if (m->due_step != message_of(at())->due_step) return insert(), m;

	// Of the same step, by the time.
	while (message_of(at())->due_step == m->due_step && message_of(at())->time < m->time) {
		step_on();
		if (!at()) break;
	}
	if (!at()) return append(), m;
	if (!before && m->time < first()->time) return push_front(), m;
	if (m->time != message_of(at())->time) return insert(), m;

	// Of the same time, by the kind.
	const auto kind_of = [](MessageHead* h) { return static_cast<uint32_t>(h->kind); };
	while (message_of(at())->time == m->time && kind_of(message_of(at())) < kind_of(m)) {
		step_on();
		if (!at()) break;
	}
	if (!at()) return append(), m;
	if (!before && kind_of(m) < kind_of(first())) return push_front(), m;
	if (kind_of(m) != kind_of(message_of(at()))) return insert(), m;

	// Of the same kind, by the sender, against the new message's kind.
	const auto from_of = [](MessageHead* h) { return static_cast<uint32_t>(h->from); };
	while (message_of(at())->time == m->time && kind_of(message_of(at())) == kind_of(m) &&
	       from_of(message_of(at())) < kind_of(m)) {
		step_on();
		if (!at()) break;
	}
	if (!at()) return append(), m;
	if (!before && from_of(m) < from_of(first())) {
		QueueNode* old_first = q->head;
		push_front();
		return old_first;
	}
	insert();
	return from_of(m);
}

civ3::net::MessageHead* civ3::net::NetQueue::take(uint32_t step) {
	NetQueue* q = this;
	q->cursor = q->head;
	if (!q->head) return nullptr;
	for (QueueNode* n = q->head; n; n = q->head) {
		MessageHead* m = message_of(n);
		if (!m || m->due_step >= step) break;
		q->head = n->next;
		if (q->cursor) free_node(q->cursor);
		q->cursor = q->head;
	}
	QueueNode* n(q->head);
	if (!n) return nullptr;
	MessageHead* m = message_of(n);
	if (!m || m->due_step != step) return nullptr;
	q->head = n->next;
	QueueNode* taken = q->cursor;
	MessageHead* message = taken->message;
	if (taken) free_node(taken);
	return static_cast<MessageHead*>(message);
}

uint32_t civ3::net::NetQueue::read_bytes(const void* bytes) {
	NetQueue* q = this;
	const uint8_t* const saved = civ3::raw_bytes(bytes);
	// Each message's size, the first dword of its head.
	const auto size_at = [&](uint32_t at) { return civ3::load<uint32_t>(saved + at + offsetof(MessageHead, size)); };
	const int32_t count = civ3::load<int32_t>(saved);
	uint32_t at = NetQueue::count_size;
	if (count != 0) {
		const uint32_t size = size_at(at);
		QueueNode* node = new_node();
		q->head = node;
		q->cursor = node;
		void* const message = crt::operator_new(size);
		civ3::copy_forward(civ3::raw_bytes(message), saved + at, size);
		at += size;
		q->head->message = static_cast<MessageHead*>(message);
		q->head->next = 0;
	}
	for (int32_t i = 1; i < count; ++i) {
		const uint32_t size = size_at(at);
		QueueNode* node = new_node();
		q->cursor->next = node;
		q->cursor = q->cursor->next;
		void* const message = crt::operator_new(size);
		if (!message) {
			platform::process::debug_output(civ3::host_text(::source_literals::str_net_queue_bad_count.ptr()));
			return at;
		}
		civ3::copy_forward(civ3::raw_bytes(message), saved + at, size);
		q->cursor->message = static_cast<MessageHead*>(message);
		at += size;
		q->cursor->next = 0;
	}
	return at;
}

namespace civ3::net {

namespace {

// The walk of NetQueue::write and NetQueue::record_size: from the first node, the
// cursor on each in turn, up to the queue's end or a node without a
// message, where the cursor stays; `each` takes the messages before it.
template <class F> void walk(NetQueue* q, F each) {
	for (q->cursor = q->head; q->cursor; q->cursor = q->cursor->next) {
		MessageHead* m = message_of(q->cursor);
		if (!m) return;
		each(m);
	}
}

} // namespace

} // namespace civ3::net

// (0x00484420, net_queue_write) The count, then each message that a save
// keeps (queue_saves), whole, to `bytes`; it returns the bytes written.
uint32_t civ3::net::NetQueue::write(void* bytes) {
	NetQueue* q = this;
	// The count first, then the messages after it, and the count again as
	// the copy counted them.
	uint32_t count = 0;
	walk(q, [&](MessageHead* m) { count += queue_saves(m) ? 1 : 0; });
	uint8_t* const out = civ3::raw_bytes(bytes);
	civ3::store<uint32_t>(out, count);
	count = 0;
	uint32_t at = NetQueue::count_size;
	walk(q, [&](MessageHead* m) {
		if (!queue_saves(m)) return;
		civ3::copy_forward(out + at, civ3::raw_bytes(m), m->size);
		at += m->size;
		++count;
	});
	civ3::store<uint32_t>(out, count);
	return at;
}

// (0x00484520, net_queue_record_size) The bytes NetQueue::write writes.
uint32_t civ3::net::NetQueue::record_size() {
	NetQueue* q = this;
	uint32_t size = NetQueue::count_size;
	walk(q, [&](MessageHead* m) { size += queue_saves(m) ? m->size : 0; });
	return size;
}

civ3::net::MessageHead* civ3::net::NetQueue::next_of_kind(MessageKind kind) {
	NetQueue* q = this;
	if (!q->cursor) return nullptr;
	for (;;) {
		q->cursor = q->cursor->next;
		if (!q->cursor) return nullptr;
		MessageHead* m = message_of(q->cursor);
		if (m && m->kind == kind) return m;
	}
}

civ3::net::MessageHead* civ3::net::NetQueue::current() {
	NetQueue* q = this;
	return q->cursor ? q->cursor->message : 0;
}

