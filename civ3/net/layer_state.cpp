#include "platform/lifetime.h"
#include "civ3/game/remarks.h"
// The network layer's own state that the game reads (civ3/include/civ3/net/
// layer.h): the queue of received messages that the poll takes from, the
// hosts that a search found, which the lobby lists, the setup's slots of
// players gone, the sends' addressing, the static initialisers and their
// exit destructors, the layer's debug remarks and voice, which is never
// ready.

#include "civ3/guest/bytes.h"
#include "civ3/net/multiplayer.h"
#include "civ3/net/mp_setup.h"
#include "civ3/net/layer_globals.h"
#include "civ3/source_literals.h"
#include "civ3/guest/diagnostics.h"
#include "civ3/guest/override.h"

namespace {
namespace source_literals {

CIV3_STRING(str_mp_enum_host, "NetGetEnumHost[%d] @ %p");
CIV3_STRING(str_mp_queue_size, "MessageQ.size() = %d");
CIV3_STRING(str_mp_received, "NetMsg[%d] from %d(%.4s), size %d");
CIV3_STRING(str_remark_too_many_groups, "Remark Group List *** FULL ***");

} // namespace source_literals
} // namespace

#include "civ3/crt/runtime.h"
#include "civ3/net/layer.h"
#include "civ3/net/mp_object.h"
#include "civ3/net/mp_player.h"
#include "platform/process.h"
#include "platform/sync.h"
#include "platform/timer.h"

#include <cstring>

namespace civ3::net {

namespace {


gaddr<void> new_block(uint32_t size) { return crt::operator_new(size); }

// The setup's slots: a name of 0x104 bytes each, and two words each, the
// id and the word after it (globals::mp_slot_words).
constexpr uint32_t slots = 8;

} // namespace

// ---------------------------------------------------------------- the remarks

// The layer's remark (0x00499900) passes the remarks' printer (0x0058ab60)
// its group, NetWork, before the level: none where the remarks are off
// (globals::remarks_on), nor one of a level above 0 while no group is on
// (globals::remark_groups_enabled), which the printer would refuse too. The
// original keeps its return address in a static of its own while the
// printer runs, which nothing else reads.
bool remark_on(uint32_t level) {
	if (!game::remarks_on().get()) return false;
	if (level && !game::remark_levels().get()) return false;
	return game::print_remark(net_globals::mp_remark_group().get(), static_cast<int32_t>(level), nullptr) != 0;
}

void remark(uint32_t level, gaddr<const char> format, std::initializer_list<crt::FormatArgument> args) {
	if (!game::remarks_on().get()) return;
	if (level && !game::remark_levels().get()) return;
	const gaddr<const char> group = net_globals::mp_remark_group().get();
	game::print_group(group, static_cast<int32_t>(level), format, crt::FormatArguments(args));
}

uint32_t remark_group_add(gaddr<const char> name) {
	const uint32_t count = game::remark_group_count().get();
	uint32_t k = 0;
	while (k < count && game::remark_group_names()[k].get() != name) ++k;
	if (k < count) {
		if (k > 0) return 0;
	} else if (count >= 0x20) {
		game::print_main_remark(0, ::source_literals::str_remark_too_many_groups.ptr());
	} else {
		game::remark_group_names()[count].set(name);
		game::remark_group_count() = count + 1;
	}
	game::remark_levels() = 0;
	game::remark_parse_command_line(civ3::pointer_from_host<const char>(platform::process::command_line()));
	game::print_main_remark(1, ::civ3::source_literals::str_adding_remark_group.ptr(), k, name);
	return 0;
}

// ---------------------------------------------------------------- the setup's slots and the records

void slot_add(gaddr<const char> name, PlayerId id, uint32_t word) {
	for (uint32_t k = 0; k < slots; ++k) {
		if (mp_setup::slot_words()[0][k].get()) continue;
		civ3::bytes_of(mp_setup::slot_names()[k]).strcpy(Bytes(name));
		mp_setup::slot_words()[0][k] = id;
		mp_setup::slot_words()[1][k] = word;
		return;
	}
}

// The original calls the layer's getter of this machine's id for each
// record (0x00495ad1), which only reads it.
int32_t local_player_slot() { return mp_player::local_slot(); }

PlayerId layer_local_id() { return net_globals::mp_local_id().get(); }

uint8_t layer_is_multiplayer() { return static_cast<uint8_t>(civ3::net::is_multiplayer()); }
uint8_t layer_is_host() { return static_cast<uint8_t>(civ3::net::is_multiplayer_host()); }

// ---------------------------------------------------------------- the sends

uint32_t message_send(int32_t to, MessageHead message, uint32_t flags) {
	message.from() = local_player_slot();
	message.to() = to;
	message.send_flags() = flags;
	switch (to) {
	case to_all: message.to_id() = 0; break;
	case to_host: message.to_id() = net_globals::mp_host_id().get(); break;
	case to_self: message.to_id() = net_globals::mp_local_id().get(); break;
	default: message.to_id() = mp_player::id_of(to);
	}
	return layer_send(message);
}

// ---------------------------------------------------------------- the queue of received messages

// MSVC 6's deque<T*>::push_back (0x0049c640): a block of 0x400 pointers made
// where the last is full, and the map of the blocks made, or grown to twice
// the blocks it holds where the last block's place is its last
// (0x0049c990).
void received_push(MessageHead message) {
	const MessageDeque q = the_received();
	const DequeIterator begin = q.begin(), end = q.end();
	// The map grown to `count` places, the old blocks' places from a quarter
	// of it on; where the first of them is.
	const auto grow_map = [&](uint32_t count) {
		const gaddr<MessageBlock> map = new_block(sizeof(MessageBlock) * count).as<MessageBlock>();
		const gaddr<MessageBlock> at = map.plus(static_cast<int32_t>(count >> 2));
		gaddr<MessageBlock> to = at;
		for (gaddr<MessageBlock> from = begin.node(); from != end.node().get().plus(1); from = from.plus(1), to = to.plus(1))
			deref(to).set(deref(from).get());
		civ3::crt::operator_delete(q.map().get());
		q.map() = map;
		q.map_size() = count;
		return at;
	};
	// A new block placed after the last: in the map's next place, or in a
	// grown map's. The iterators are set as the original sets them.
	const auto place = [&](MessageBlock block) {
		if (end.node().get() < q.map().get().plus(static_cast<int32_t>(q.map_size()) - 1)) {
			end.node() = end.node().get().plus(1);
			deref(end.node().get()).set(block);
			end.set(block, end.node());
			return;
		}
		const uint32_t blocks = static_cast<uint32_t>(end.node().get().elements_since(begin.node())) + 1;
		const gaddr<MessageBlock> at = grow_map(2 * blocks);
		const gaddr<MessageBlock> last = at.plus(static_cast<int32_t>(blocks));
		deref(last).set(block);
		begin.set(begin.next(), at);
		end.set(block, last);
	};
	if (q.size() && end.next() != end.last()) {
		const MessageBlock slot = end.next();
		end.next().set(slot.plus(1));
		if (slot.plus(1) != end.last()) {
			if (slot) deref(slot).set(message);
			q.size() += 1;
			return;
		}
		// The block filled: the next one made at once.
		if (slot) deref(slot).set(message);
		const MessageBlock block = new_block(DequeIterator::block_bytes).as<MessagePointer>();
		place(block);
		q.size() += 1;
		return;
	}
	const MessageBlock block = new_block(DequeIterator::block_bytes).as<MessagePointer>();
	if (!q.size()) {
		q.map_size() = 2;
		q.map() = new_block(2 * sizeof(MessageBlock)).as<MessageBlock>();
		// The block in the map's second place, its middle the first element's.
		const gaddr<MessageBlock> place = q.map().get().plus(1);
		deref(place).set(block);
		begin.set(block.plus(DequeIterator::block_size / 2), place);
		end.set(block.plus(DequeIterator::block_size / 2), place);
	} else {
		place(block);
	}
	const MessageBlock slot = end.next();
	end.next().set(slot.plus(1));
	if (slot) deref(slot).set(message);
	q.size() += 1;
}

// MSVC 6's deque<T*>::pop_front, as the take (0x0049b16b) and mp_close
// (0x00499a93) inline it: the block freed once the first has left it, and
// the map once the queue is empty, the iterators then cleared. The map's
// pointer and size stay as they were.
void received_drop_front() {
	const MessageDeque q = the_received();
	const DequeIterator begin = q.begin(), end = q.end();
	begin.next() = begin.next().get().plus(1);
	q.size() -= 1;
	if (q.size() && begin.next() != begin.last()) return;
	const gaddr<MessageBlock> node = begin.node();
	begin.node() = node.plus(1);
	civ3::crt::operator_delete(deref(node).get());
	if (!q.size()) {
		begin.clear();
		end.clear();
		civ3::crt::operator_delete(q.map().get());
	} else {
		begin.set(deref(begin.node().get()).get(), begin.node());
	}
}

gaddr<MessageHead> message_next(uint8_t peek) {
	const MessageDeque q = the_received();
	if (!q.size()) return 0;
	if (static_cast<int32_t>(q.size()) > static_cast<int32_t>(net_globals::mp_received_most().get())) {
		net_globals::mp_received_most() = q.size();
		remark(1, ::source_literals::str_mp_queue_size.ptr(), {q.size()});
	}
	platform::sync::enter(civ3::Bytes(net_globals::received_lock().ptr()).host());
	const MessageHead m = *deref(q.begin().next().get());
	if (!peek) received_drop_front();
	platform::sync::leave(civ3::Bytes(net_globals::received_lock().ptr()).host());
	net_globals::mp_messages_received() = net_globals::mp_messages_received().get() + 1;
	net_globals::mp_bytes_received() = net_globals::mp_bytes_received().get() + m.size();
	remark(3, ::source_literals::str_mp_received.ptr(), {static_cast<uint32_t>(static_cast<int32_t>(m.kind().get())), static_cast<uint32_t>(m.from()), crt::format_argument(m.label().ptr()),
	                                        m.size()});
	return m.ptr();
}

// The static initialiser (0x0049b030): the deque made empty with an
// allocator from its `push ecx` (0x0049b031), an empty class's byte that
// nothing reads, which the rewrite makes 0; its destructor registered.
uint32_t received_initialize() {
	const MessageDeque q = the_received();
	q.allocator() = 0;

	q.begin().clear();
	q.end().clear();
	q.map() = 0;
	q.map_size() = 0;
	q.size() = 0;
	return platform::lifetime::on_exit(&received_destroy);
}

// The deque's destructor (0x0049b060): every element dropped as the take
// drops one, the blocks and the map freed with the last.
void received_destroy() {
	while (the_received().size()) received_drop_front();
}

// ---------------------------------------------------------------- the hosts found

// The hosts' entry `index` from the list's first, or none past the last
// (0x0049b580's walk, which 0x0049b5f0 and 0x0049ae60 share): under the
// list's lock, and the layer's remark of it.
HostEntry host_at(int32_t index) {
	platform::sync::enter(civ3::Bytes(net_globals::hosts_lock().ptr()).host());
	const HostList hosts = the_hosts();
	gaddr<HostEntry> entry = nullptr;
	int32_t left = index;
	for (HostNode n = *hosts.head()->next(); n != hosts.head().get(); n = *n.next()) {
		if (left-- == 0) {
			entry = n.entry().get();
			break;
		}
	}
	platform::sync::leave(civ3::Bytes(net_globals::hosts_lock().ptr()).host());
	remark(1, ::source_literals::str_mp_enum_host.ptr(), {static_cast<uint32_t>(index), crt::format_argument(entry)});
	return HostEntry(entry);
}

void hosts_clear() {
	const HostList hosts = the_hosts();
	const HostNode head = *hosts.head();
	for (HostNode n = *hosts.head()->next(); n != hosts.head().get(); n = *n.next()) {
		if (const HostEntry e = *n.entry(); e) civ3::crt::operator_delete(e.ptr());
	}
	for (gaddr<HostNode> n = head.next().get(); n != head;) {
		const HostNode node(n);
		n = node.next().get();
		node.prev()->next().set(node.next().get());
		node.next()->prev().set(node.prev().get());
		civ3::crt::operator_delete(node.ptr());
		hosts.size() -= 1;
	}
}

void hosts_expire() {
	const int32_t kept = static_cast<int32_t>(host_kept_intervals * net_globals::mp_enum_interval().get());
	platform::sync::enter(civ3::Bytes(net_globals::hosts_lock().ptr()).host());
	const HostList hosts = the_hosts();
	gaddr<HostNode> n = hosts.head()->next().get();
	while (n != hosts.head().get()) {
		const HostNode node(n);
		const HostEntry e = *node.entry();
		if (static_cast<int32_t>(platform::timer::ticks() - e.found_at()) > kept) {
			if (e) {
				forget_host(e);
				civ3::crt::operator_delete(e.ptr());
			}
			n = node.next().get();
			node.prev()->next().set(node.next().get());
			node.next()->prev().set(node.prev().get());
			civ3::crt::operator_delete(node.ptr());
			hosts.size() -= 1;
		} else {
			n = node.next().get();
		}
	}
	platform::sync::leave(civ3::Bytes(net_globals::hosts_lock().ptr()).host());
}

gaddr<const void> host_reply(int32_t index) {
	const HostEntry e = host_at(index);
	return e ? e.reply().get() : 0;
}

uint32_t host_round_trip(int32_t index) {
	const HostEntry e = host_at(index);
	return e ? e.round_trip().get() : 0;
}

void set_search_reply(gaddr<const void> reply, uint32_t size) {
	net_globals::mp_search_reply().set(reply.as<uint8_t>());
	net_globals::mp_search_reply_size() = size;
}

// The static initialiser (0x0049b440): the list's sentinel, a node of its
// own before and after it, its allocator a byte of the initialiser's frame
// that nothing set (0x0049b441), which the rewrite makes 0; its destructor
// registered.
uint32_t hosts_initialize() {
	const HostList hosts = the_hosts();
	hosts.allocator() = 0;

	const HostNode head(new_block(sizeof(HostNodeLayout)).as<HostNode>());
	head.next().set(head);
	head.prev().set(head);
	hosts.head().set(head);
	hosts.size() = 0;
	return platform::lifetime::on_exit(&hosts_destroy);
}

// The list's destructor (0x0049b480): its nodes freed, not their entries,
// then its sentinel.
void hosts_destroy() {
	const HostList hosts = the_hosts();
	const HostNode head = *hosts.head();
	for (gaddr<HostNode> n = head.next().get(); n != head;) {
		const HostNode node(n);
		n = node.next().get();
		node.prev()->next().set(node.next().get());
		node.next()->prev().set(node.prev().get());
		civ3::crt::operator_delete(node.ptr());
		hosts.size() -= 1;
	}
	civ3::crt::operator_delete(hosts.head().get());
	hosts.head().set(0);
	hosts.size() = 0;
}

// ---------------------------------------------------------------- the static initialisers

// The layer's statics (0x0047b510, which jumps to 0x00499830): the session
// none, the ids none, the counts of messages none, the layer's start now,
// and no answer to searches. The original also clears its statics of
// DirectPlay's objects and buffers, which the rewrite has none of.
void layer_initialize() {
	net_globals::multiplayer_state() = layer_none;
	net_globals::mp_host_id() = 0;
	net_globals::mp_local_id() = 0;
	net_globals::mp_messages_received() = 0;
	net_globals::mp_bytes_received() = 0;
	net_globals::mp_messages_sent() = 0;
	net_globals::mp_bytes_sent() = 0;
	const uint32_t now = platform::timer::milliseconds();
	net_globals::mp_search_reply().set(0);
	net_globals::mp_search_reply_size() = 0;
	net_globals::mp_layer_started() = now;
}

// The layer's group of debug remarks, NetWork (0x00499810), added; its
// result lands where the layer's remark keeps its return address.
uint32_t layer_log_initialize() {
	const uint32_t r = remark_group_add(gaddr<const char>(net_globals::mp_remark_group().get()));
	net_globals::mp_remark_return_address() = r;
	return r;
}

// ---------------------------------------------------------------- voice

uint32_t voice_transmit_stop() { return hr::voice_not_initialized; }
uint32_t voice_transmit_start() { return hr::voice_not_initialized; }

} // namespace civ3::net

