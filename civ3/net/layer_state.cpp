#include "civ3/game/native/remarks.h"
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

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

gaddr<void> new_block(rc::Cpu& c, uint32_t size) { return direct<crt::operator_new>(c, size); }
void free_block(rc::Cpu& c, gaddr<void> block) { direct<crt::operator_delete>(c, block); }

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
bool remark_on(rc::Cpu& c, uint32_t level) {
	if (!game::remarks_on(c).get()) return false;
	if (level && !game::remark_levels(c).get()) return false;
	return direct<game::remark_print>(c, net_globals::mp_remark_group(c).get(), static_cast<int32_t>(level), nullptr) != 0;
}

void remark(rc::Cpu& c, uint32_t level, gaddr<const char> format, std::initializer_list<Word> args, uint32_t depth) {
	if (!game::remarks_on(c).get()) return;
	if (level && !game::remark_levels(c).get()) return;
	const gaddr<const char> group = net_globals::mp_remark_group(c).get();
	const Word* a = args.begin();
	switch (args.size()) {
	case 0: game::print_remark_at(c, depth, group, static_cast<int32_t>(level), format); break;
	case 1: game::print_remark_at(c, depth, group, static_cast<int32_t>(level), format, a[0]); break;
	case 2: game::print_remark_at(c, depth, group, static_cast<int32_t>(level), format, a[0], a[1]); break;
	case 4: game::print_remark_at(c, depth, group, static_cast<int32_t>(level), format, a[0], a[1], a[2], a[3]); break;
	case 6: game::print_remark_at(c, depth, group, static_cast<int32_t>(level), format, a[0], a[1], a[2], a[3], a[4], a[5]); break;
	default: trap_at(c, DiagnosticSite::network_remark, "the layer's remark: no call of that many arguments");
	}
}

uint32_t remark_group_add(rc::Cpu& c, gaddr<const char> name) {
	const uint32_t count = game::remark_group_count(c).get();
	uint32_t k = 0;
	while (k < count && game::remark_group_names(c)[k].get() != name) ++k;
	if (k < count) {
		if (k > 0) return 0;
	} else if (count >= 0x20) {
		game::print_main_remark_at(c, 0, 0, ::source_literals::str_remark_too_many_groups.ptr());
	} else {
		game::remark_group_names(c)[count].set(name);
		game::remark_group_count(c) = count + 1;
	}
	game::remark_levels(c) = 0;
	direct<game::remark_parse_command_line>(c, civ3::from_platform<gaddr<const char>>(platform::process::command_line(c)));
	game::print_main_remark_at(c, 0, 1, ::civ3::source_literals::str_adding_remark_group.ptr(), k, name);
	return 0;
}

// ---------------------------------------------------------------- the setup's slots and the records

void slot_add(rc::Cpu& c, gaddr<const char> name, PlayerId id, uint32_t word) {
	for (uint32_t k = 0; k < slots; ++k) {
		if (mp_setup::slot_words(c)[0][k].get()) continue;
		civ3::bytes_of(mp_setup::slot_names(c)[k]).strcpy(Bytes(c, name));
		mp_setup::slot_words(c)[0][k] = id;
		mp_setup::slot_words(c)[1][k] = word;
		return;
	}
}

// The original calls the layer's getter of this machine's id for each
// record (0x00495ad1), which only reads it.
int32_t local_player_slot(rc::Cpu& c) { return mp_player::local_slot(c); }

PlayerId layer_local_id(rc::Cpu& c) { return net_globals::mp_local_id(c).get(); }

uint8_t layer_is_multiplayer(rc::Cpu& c) { return static_cast<uint8_t>(civ3::direct<civ3::net::is_multiplayer>(c)); }
uint8_t layer_is_host(rc::Cpu& c) { return static_cast<uint8_t>(civ3::direct<civ3::net::is_multiplayer_host>(c)); }

// ---------------------------------------------------------------- the sends

uint32_t message_send(rc::Cpu& c, int32_t to, MessageHead message, uint32_t flags) {
	message.from() = direct<local_player_slot>(c);
	message.to() = to;
	message.send_flags() = flags;
	switch (to) {
	case to_all: message.to_id() = 0; break;
	case to_host: message.to_id() = net_globals::mp_host_id(c).get(); break;
	case to_self: message.to_id() = net_globals::mp_local_id(c).get(); break;
	default: message.to_id() = mp_player::id_of(c, to);
	}
	return direct<layer_send>(c, message);
}

// ---------------------------------------------------------------- the queue of received messages

// MSVC 6's deque<T*>::push_back (0x0049c640): a block of 0x400 pointers made
// where the last is full, and the map of the blocks made, or grown to twice
// the blocks it holds where the last block's place is its last
// (0x0049c990).
namespace {


} // namespace

void received_push(rc::Cpu& c, MessageHead message) {
	const MessageDeque q = the_received(c);
	const DequeIterator begin = q.begin(), end = q.end();
	// The map grown to `count` places, the old blocks' places from a quarter
	// of it on; where the first of them is.
	const auto grow_map = [&](uint32_t count) {
		const int32_t bytes = static_cast<int32_t>(4 * count);
		const gaddr<MessageBlock> map = new_block(c, u32(bytes < 0 ? 0 : bytes)).as<MessageBlock>();
		const gaddr<MessageBlock> at = map.plus(static_cast<int32_t>(count >> 2));
		gaddr<MessageBlock> to = at;
		for (gaddr<MessageBlock> from = begin.node(); from != end.node().get().plus(1); from = from.plus(1), to = to.plus(1))
			deref(c, to).set(deref(c, from).get());
		free_block(c, q.map().get());
		q.map() = map;
		q.map_size() = count;
		return at;
	};
	// A new block placed after the last: in the map's next place, or in a
	// grown map's. The iterators are set as the original sets them.
	const auto place = [&](MessageBlock block) {
		if (end.node().get() < q.map().get().plus(static_cast<int32_t>(q.map_size()) - 1)) {
			end.node() = end.node().get().plus(1);
			deref(c, end.node().get()).set(block);
			end.set(c, block, end.node());
			return;
		}
		const uint32_t blocks = static_cast<uint32_t>(end.node().get().elements_since(begin.node())) + 1;
		const gaddr<MessageBlock> at = grow_map(2 * blocks);
		const gaddr<MessageBlock> last = at.plus(static_cast<int32_t>(blocks));
		deref(c, last).set(block);
		begin.set(c, begin.next(), at);
		end.set(c, block, last);
	};
	if (q.size() && end.next() != end.last()) {
		const MessageBlock slot = end.next();
		end.next().set(slot.plus(1));
		if (slot.plus(1) != end.last()) {
			if (slot) deref(c, slot).set(message);
			q.size() += 1;
			return;
		}
		// The block filled: the next one made at once.
		if (slot) deref(c, slot).set(message);
		const MessageBlock block = new_block(c, DequeIterator::block_bytes).as<MessagePointer>();
		place(block);
		q.size() += 1;
		return;
	}
	const MessageBlock block = new_block(c, DequeIterator::block_bytes).as<MessagePointer>();
	if (!q.size()) {
		q.map_size() = 2;
		q.map() = new_block(c, 8).as<MessageBlock>();
		// The block in the map's second place, its middle the first element's.
		const gaddr<MessageBlock> place = q.map().get().plus(1);
		deref(c, place).set(block);
		begin.set(c, block.plus(DequeIterator::block_size / 2), place);
		end.set(c, block.plus(DequeIterator::block_size / 2), place);
	} else {
		place(block);
	}
	const MessageBlock slot = end.next();
	end.next().set(slot.plus(1));
	if (slot) deref(c, slot).set(message);
	q.size() += 1;
}

// MSVC 6's deque<T*>::pop_front, as the take (0x0049b16b) and mp_close
// (0x00499a93) inline it: the block freed once the first has left it, and
// the map once the queue is empty, the iterators then cleared. The map's
// pointer and size stay as they were.
void received_drop_front(rc::Cpu& c) {
	const MessageDeque q = the_received(c);
	const DequeIterator begin = q.begin(), end = q.end();
	begin.next() = begin.next().get().plus(1);
	q.size() -= 1;
	if (q.size() && begin.next() != begin.last()) return;
	const gaddr<MessageBlock> node = begin.node();
	begin.node() = node.plus(1);
	free_block(c, deref(c, node).get());
	if (!q.size()) {
		begin.clear();
		end.clear();
		free_block(c, q.map().get());
	} else {
		begin.set(c, deref(c, begin.node().get()).get(), begin.node());
	}
}

gaddr<MessageHead> message_next(rc::Cpu& c, uint8_t peek) {
	const MessageDeque q = the_received(c);
	if (!q.size()) return 0;
	if (static_cast<int32_t>(q.size()) > static_cast<int32_t>(net_globals::mp_received_most(c).get())) {
		net_globals::mp_received_most(c) = q.size();
		remark(c, 1, ::source_literals::str_mp_queue_size.ptr(), {q.size()});
	}
	platform::sync::enter(c, civ3::to_platform(net_globals::received_lock(c).ptr()));
	const MessageHead m = *deref(c, q.begin().next().get());
	if (!peek) received_drop_front(c);
	platform::sync::leave(c, civ3::to_platform(net_globals::received_lock(c).ptr()));
	net_globals::mp_messages_received(c) = net_globals::mp_messages_received(c).get() + 1;
	net_globals::mp_bytes_received(c) = net_globals::mp_bytes_received(c).get() + m.size();
	remark(c, 3, ::source_literals::str_mp_received.ptr(), {u32(static_cast<int32_t>(m.kind().get())), u32(m.from()), m.label().ptr(),
	                                        m.size()});
	return m.ptr();
}

// The static initialiser (0x0049b030): the deque made empty with an
// allocator from its `push ecx` (0x0049b031), an empty class's byte that
// nothing reads, which the rewrite makes 0; its destructor registered.
uint32_t received_initialize(rc::Cpu& c) {
	const MessageDeque q = the_received(c);
	q.allocator() = 0;
	dead_stack_copied(c, q.allocator().ptr(), 1);
	q.begin().clear();
	q.end().clear();
	q.map() = 0;
	q.map_size() = 0;
	q.size() = 0;
	return direct<crt::atexit>(c, code_of<&received_destroy>());
}

// The deque's destructor (0x0049b060): every element dropped as the take
// drops one, the blocks and the map freed with the last.
void received_destroy(rc::Cpu& c) {
	while (the_received(c).size()) received_drop_front(c);
}

// ---------------------------------------------------------------- the hosts found

// The hosts' entry `index` from the list's first, or none past the last
// (0x0049b580's walk, which 0x0049b5f0 and 0x0049ae60 share): under the
// list's lock, and the layer's remark of it.
HostEntry host_at(rc::Cpu& c, int32_t index) {
	platform::sync::enter(c, civ3::to_platform(net_globals::hosts_lock(c).ptr()));
	const HostList hosts = the_hosts(c);
	gaddr<HostEntry> entry = nullptr;
	int32_t left = index;
	for (HostNode n = *hosts.head()->next(); n != hosts.head().get(); n = *n.next()) {
		if (left-- == 0) {
			entry = n.entry().get();
			break;
		}
	}
	platform::sync::leave(c, civ3::to_platform(net_globals::hosts_lock(c).ptr()));
	remark(c, 1, ::source_literals::str_mp_enum_host.ptr(), {u32(index), entry});
	return HostEntry(c, entry);
}

void hosts_clear(rc::Cpu& c) {
	const HostList hosts = the_hosts(c);
	const HostNode head = *hosts.head();
	for (HostNode n = *hosts.head()->next(); n != hosts.head().get(); n = *n.next()) {
		if (const HostEntry e = *n.entry(); e) free_block(c, e.ptr());
	}
	for (gaddr<HostNode> n = head.next().get(); n != head;) {
		const HostNode node(c, n);
		n = node.next().get();
		node.prev()->next().set(node.next().get());
		node.next()->prev().set(node.prev().get());
		free_block(c, node.ptr());
		hosts.size() -= 1;
	}
}

void hosts_expire(rc::Cpu& c) {
	const int32_t kept = static_cast<int32_t>(host_kept_intervals * net_globals::mp_enum_interval(c).get());
	platform::sync::enter(c, civ3::to_platform(net_globals::hosts_lock(c).ptr()));
	const HostList hosts = the_hosts(c);
	gaddr<HostNode> n = hosts.head()->next().get();
	while (n != hosts.head().get()) {
		const HostNode node(c, n);
		const HostEntry e = *node.entry();
		if (static_cast<int32_t>(platform::timer::ticks(c) - e.found_at()) > kept) {
			if (e) {
				forget_host(c, e);
				free_block(c, e.ptr());
			}
			n = node.next().get();
			node.prev()->next().set(node.next().get());
			node.next()->prev().set(node.prev().get());
			free_block(c, node.ptr());
			hosts.size() -= 1;
		} else {
			n = node.next().get();
		}
	}
	platform::sync::leave(c, civ3::to_platform(net_globals::hosts_lock(c).ptr()));
}

gaddr<const void> host_reply(rc::Cpu& c, int32_t index) {
	const HostEntry e = host_at(c, index);
	return e ? e.reply().get() : 0;
}

uint32_t host_round_trip(rc::Cpu& c, int32_t index) {
	const HostEntry e = host_at(c, index);
	return e ? e.round_trip().get() : 0;
}

void set_search_reply(rc::Cpu& c, gaddr<const void> reply, uint32_t size) {
	net_globals::mp_search_reply(c).set(reply.as<uint8_t>());
	net_globals::mp_search_reply_size(c) = size;
}

// The static initialiser (0x0049b440): the list's sentinel, a node of its
// own before and after it, its allocator a byte of the initialiser's frame
// that nothing set (0x0049b441), which the rewrite makes 0; its destructor
// registered.
uint32_t hosts_initialize(rc::Cpu& c) {
	const HostList hosts = the_hosts(c);
	hosts.allocator() = 0;
	dead_stack_copied(c, hosts.allocator().ptr(), 1);
	const HostNode head(c, new_block(c, sizeof(HostNodeLayout)).as<HostNode>());
	head.next().set(head);
	head.prev().set(head);
	hosts.head().set(head);
	hosts.size() = 0;
	return direct<crt::atexit>(c, code_of<&hosts_destroy>());
}

// The list's destructor (0x0049b480): its nodes freed, not their entries,
// then its sentinel.
void hosts_destroy(rc::Cpu& c) {
	const HostList hosts = the_hosts(c);
	const HostNode head = *hosts.head();
	for (gaddr<HostNode> n = head.next().get(); n != head;) {
		const HostNode node(c, n);
		n = node.next().get();
		node.prev()->next().set(node.next().get());
		node.next()->prev().set(node.prev().get());
		free_block(c, node.ptr());
		hosts.size() -= 1;
	}
	free_block(c, hosts.head().get());
	hosts.head().set(0);
	hosts.size() = 0;
}

// ---------------------------------------------------------------- the static initialisers

// The layer's statics (0x0047b510, which jumps to 0x00499830): the session
// none, the ids none, the counts of messages none, the layer's start now,
// and no answer to searches. The original also clears its statics of
// DirectPlay's objects and buffers, which the rewrite has none of.
void layer_initialize(rc::Cpu& c) {
	net_globals::multiplayer_state(c) = layer_none;
	net_globals::mp_host_id(c) = 0;
	net_globals::mp_local_id(c) = 0;
	net_globals::mp_messages_received(c) = 0;
	net_globals::mp_bytes_received(c) = 0;
	net_globals::mp_messages_sent(c) = 0;
	net_globals::mp_bytes_sent(c) = 0;
	const uint32_t now = platform::timer::milliseconds(c);
	net_globals::mp_search_reply(c).set(0);
	net_globals::mp_search_reply_size(c) = 0;
	net_globals::mp_layer_started(c) = now;
}

// The layer's group of debug remarks, NetWork (0x00499810), added; its
// result lands where the layer's remark keeps its return address.
uint32_t layer_log_initialize(rc::Cpu& c) {
	const uint32_t r = direct<remark_group_add>(c, gaddr<const char>(net_globals::mp_remark_group(c).get()));
	net_globals::mp_remark_return_address(c) = r;
	return r;
}

// ---------------------------------------------------------------- voice

uint32_t voice_transmit_stop(rc::Cpu&) { return hr::voice_not_initialized; }
uint32_t voice_transmit_start(rc::Cpu&) { return hr::voice_not_initialized; }

} // namespace civ3::net

CIV3_ADAPTER(mp_slot_add, civ3::net::slot_add);
CIV3_ADAPTER(mp_local_player_slot, civ3::net::local_player_slot);
CIV3_ADAPTER(mp_layer_local_id, civ3::net::layer_local_id);
CIV3_ADAPTER(mp_layer_is_multiplayer, civ3::net::layer_is_multiplayer);
CIV3_ADAPTER(mp_layer_is_host, civ3::net::layer_is_host);
CIV3_ADAPTER(mp_message_send, civ3::net::message_send);
CIV3_ADAPTER(mp_message_next, civ3::net::message_next);
CIV3_ADAPTER(mp_received_initialize, civ3::net::received_initialize);
CIV3_ADAPTER(mp_received_destroy, civ3::net::received_destroy);
CIV3_ADAPTER(mp_hosts_expire, civ3::net::hosts_expire);
CIV3_ADAPTER(mp_host_reply, civ3::net::host_reply);
CIV3_ADAPTER(mp_host_round_trip, civ3::net::host_round_trip);
CIV3_ADAPTER(mp_set_search_reply, civ3::net::set_search_reply);
CIV3_ADAPTER(mp_hosts_initialize, civ3::net::hosts_initialize);
CIV3_ADAPTER(mp_hosts_destroy, civ3::net::hosts_destroy);
CIV3_ADAPTER(mp_layer_initialize, civ3::net::layer_initialize);
CIV3_ADAPTER(mp_layer_log_initialize, civ3::net::layer_log_initialize);
CIV3_ADAPTER(remark_group_add, civ3::net::remark_group_add);
CIV3_ADAPTER(voice_transmit_stop, civ3::net::voice_transmit_stop);
CIV3_ADAPTER(voice_transmit_start, civ3::net::voice_transmit_start);
