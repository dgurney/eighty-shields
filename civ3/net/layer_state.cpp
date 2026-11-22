// The network layer's own state that the game reads (civ3/include/civ3/net/
// layer.h): the queue of received messages that the poll takes from, the
// hosts that a search found, which the lobby lists, the setup's slots of
// players gone, the sends' addressing, the static initialisers and their
// exit destructors, the layer's debug remarks and voice, which is never
// ready.

#include "civ3/crt/runtime.h"
#include "civ3/net/layer.h"
#include "civ3/net/mp_object.h"
#include "civ3/net/mp_player.h"
#include "platform/process.h"
#include "platform/sync.h"
#include "platform/timer.h"

#include <cstring>

CIV3_RECOMPILED(remark);
CIV3_RECOMPILED(remark_print);
CIV3_RECOMPILED(remark_parse_command_line);
CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(is_multiplayer_host);
CIV3_HAND_WRITTEN(atexit);

namespace civ3::net {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

uint32_t new_block(rc::Cpu& c, uint32_t size) { return direct<crt::operator_new>(c, size).addr; }
void free_block(rc::Cpu& c, uint32_t block) { direct<crt::operator_delete>(c, gaddr<void>(block)); }

// The setup's slots: a name of 0x104 bytes each, and two words each, the
// id and the word after it (globals::mp_slot_words).
constexpr uint32_t slots = 8;
constexpr uint32_t slot_name_size = 0x104;
constexpr uint32_t slot_second_words = 4 * slots;

} // namespace

// ---------------------------------------------------------------- the remarks

// The layer's remark (0x00499900) passes the remarks' printer (0x0058ab60)
// its group, NetWork, before the level: none where the remarks are off
// (globals::remarks_on), nor one of a level above 0 while no group is on
// (globals::remark_groups_enabled), which the printer would refuse too. The
// original keeps its return address in a static of its own while the
// printer runs, which nothing else reads.
bool remark_on(rc::Cpu& c, uint32_t level) {
	if (!rc::rd32(c.mem, globals::remarks_on)) return false;
	if (level && !(rc::rd32(c.mem, globals::remark_groups_enabled) | rc::rd32(c.mem, globals::remark_groups_enabled + 4)))
		return false;
	return static_cast<uint8_t>(call(c, civ3_remark_print, {rc::rd32(c.mem, globals::mp_remark_group), level, 0}));
}

void remark(rc::Cpu& c, uint32_t level, uint32_t format, std::initializer_list<uint32_t> args, uint32_t depth) {
	if (!rc::rd32(c.mem, globals::remarks_on)) return;
	if (level && !(rc::rd32(c.mem, globals::remark_groups_enabled) | rc::rd32(c.mem, globals::remark_groups_enabled + 4)))
		return;
	const uint32_t group = rc::rd32(c.mem, globals::mp_remark_group);
	const uint32_t* a = args.begin();
	switch (args.size()) {
	case 0: call_at(c, depth, civ3_remark_print, {group, level, format}); break;
	case 1: call_at(c, depth, civ3_remark_print, {group, level, format, a[0]}); break;
	case 2: call_at(c, depth, civ3_remark_print, {group, level, format, a[0], a[1]}); break;
	case 4: call_at(c, depth, civ3_remark_print, {group, level, format, a[0], a[1], a[2], a[3]}); break;
	case 6: call_at(c, depth, civ3_remark_print, {group, level, format, a[0], a[1], a[2], a[3], a[4], a[5]}); break;
	default: rc::trap(c, 0x00499900, "the layer's remark: no call of that many arguments");
	}
}

uint32_t remark_group_add(rc::Cpu& c, gaddr<const char> name) {
	const uint32_t count = rc::rd32(c.mem, globals::remark_group_count);
	uint32_t k = 0;
	while (k < count && rc::rd32(c.mem, globals::remark_group_names + 4 * k) != name.addr) ++k;
	if (k < count) {
		if (k > 0) return 0;
	} else if (count >= 0x20) {
		call(c, civ3_remark, {0, globals::str_remark_too_many_groups});
	} else {
		rc::wr32(c.mem, globals::remark_group_names + 4 * count, name.addr);
		rc::wr32(c.mem, globals::remark_group_count, count + 1);
	}
	rc::wr32(c.mem, globals::remark_groups_enabled, 0);
	rc::wr32(c.mem, globals::remark_groups_enabled + 4, 0);
	call(c, civ3_remark_parse_command_line, {platform::process::command_line(c)});
	call(c, civ3_remark, {1, globals::str_adding_remark_group, k, name.addr});
	return 0;
}

// ---------------------------------------------------------------- the setup's slots and the records

void slot_add(rc::Cpu& c, gaddr<const char> name, PlayerId id, uint32_t word) {
	for (uint32_t k = 0; k < slots; ++k) {
		if (rc::rd32(c.mem, globals::mp_slot_words + 4 * k)) continue;
		copy_str(c, globals::mp_slot_names + k * slot_name_size, name.addr);
		rc::wr32(c.mem, globals::mp_slot_words + 4 * k, id);
		rc::wr32(c.mem, globals::mp_slot_words + slot_second_words + 4 * k, word);
		return;
	}
}

// The original calls the layer's getter of this machine's id for each
// record (0x00495ad1), which only reads it.
int32_t local_player_slot(rc::Cpu& c) { return mp_player::local_slot(c); }

PlayerId layer_local_id(rc::Cpu& c) { return rc::rd32(c.mem, globals::mp_local_id); }

uint8_t layer_is_multiplayer(rc::Cpu& c) { return static_cast<uint8_t>(call(c, civ3_is_multiplayer)); }
uint8_t layer_is_host(rc::Cpu& c) { return static_cast<uint8_t>(call(c, civ3_is_multiplayer_host)); }

// ---------------------------------------------------------------- the sends

uint32_t message_send(rc::Cpu& c, int32_t to, MessageHead message, uint32_t flags) {
	message.from() = direct<local_player_slot>(c);
	message.to() = to;
	message.send_flags() = flags;
	switch (to) {
	case to_all: message.to_id() = 0; break;
	case to_host: message.to_id() = rc::rd32(c.mem, globals::mp_host_id); break;
	case to_self: message.to_id() = rc::rd32(c.mem, globals::mp_local_id); break;
	default: message.to_id() = mp_player::id_of(c, to);
	}
	return direct<layer_send>(c, message);
}

// ---------------------------------------------------------------- the queue of received messages

// MSVC 6's deque<T*>::push_back (0x0049c640): a block of 0x400 pointers made
// where the last is full, and the map of the blocks made, or grown to twice
// the blocks it holds where the last block's place is its last
// (0x0049c990).
void received_push(rc::Cpu& c, uint32_t message) {
	const MessageDeque q = the_received(c);
	const DequeIterator begin = q.begin(), end = q.end();
	// The map grown to `count` places, the old blocks' places from a quarter
	// of it on; where the first of them is.
	const auto grow_map = [&](uint32_t count) {
		const int32_t bytes = static_cast<int32_t>(4 * count);
		const uint32_t map = new_block(c, u32(bytes < 0 ? 0 : bytes));
		const uint32_t at = map + 4 * (count >> 2);
		uint32_t to = at;
		for (uint32_t from = begin.node(); from != end.node() + 4; from += 4, to += 4) rc::wr32(c.mem, to, rc::rd32(c.mem, from));
		free_block(c, q.map());
		q.map() = map;
		q.map_size() = count;
		return at;
	};
	// A new block placed after the last: in the map's next place, or in a
	// grown map's. The iterators are set as the original sets them.
	const auto place = [&](uint32_t block) {
		if (end.node() < q.map() + 4 * q.map_size() - 4) {
			end.node() += 4;
			rc::wr32(c.mem, end.node(), block);
			end.set(block, end.node());
			return;
		}
		const uint32_t blocks = ((end.node() - begin.node()) >> 2) + 1;
		const uint32_t at = grow_map(2 * blocks);
		const uint32_t last = at + 4 * blocks;
		rc::wr32(c.mem, last, block);
		begin.set(begin.next(), at);
		end.set(block, last);
	};
	if (q.size() && end.next() != end.last()) {
		const uint32_t slot = end.next();
		end.next().set(slot + 4);
		if (slot + 4 != end.last()) {
			if (slot) rc::wr32(c.mem, slot, message);
			q.size() += 1;
			return;
		}
		// The block filled: the next one made at once.
		if (slot) rc::wr32(c.mem, slot, message);
		const uint32_t block = new_block(c, DequeIterator::block_bytes);
		place(block);
		q.size() += 1;
		return;
	}
	const uint32_t block = new_block(c, DequeIterator::block_bytes);
	if (!q.size()) {
		q.map_size() = 2;
		q.map() = new_block(c, 8);
		rc::wr32(c.mem, q.map() + 4, block);
		begin.set(block + DequeIterator::block_bytes / 2, q.map() + 4);
		end.set(block + DequeIterator::block_bytes / 2, q.map() + 4);
	} else {
		place(block);
	}
	const uint32_t slot = end.next();
	end.next().set(slot + 4);
	if (slot) rc::wr32(c.mem, slot, message);
	q.size() += 1;
}

// MSVC 6's deque<T*>::pop_front, as the take (0x0049b16b) and mp_close
// (0x00499a93) inline it: the block freed once the first has left it, and
// the map once the queue is empty, the iterators then cleared. The map's
// pointer and size stay as they were.
void received_drop_front(rc::Cpu& c) {
	const MessageDeque q = the_received(c);
	const DequeIterator begin = q.begin(), end = q.end();
	begin.next() += 4;
	q.size() -= 1;
	if (q.size() && begin.next() != begin.last()) return;
	const uint32_t node = begin.node();
	begin.node() = node + 4;
	free_block(c, rc::rd32(c.mem, node));
	if (!q.size()) {
		begin.clear();
		end.clear();
		free_block(c, q.map());
	} else {
		begin.set(rc::rd32(c.mem, begin.node()), begin.node());
	}
}

gaddr<MessageHead> message_next(rc::Cpu& c, uint8_t peek) {
	const MessageDeque q = the_received(c);
	if (!q.size()) return 0;
	if (static_cast<int32_t>(q.size()) > static_cast<int32_t>(rc::rd32(c.mem, globals::mp_received_most))) {
		rc::wr32(c.mem, globals::mp_received_most, q.size());
		remark(c, 1, globals::str_mp_queue_size, {q.size()});
	}
	platform::sync::enter(c, globals::mp_received_lock);
	const MessageHead m(c.mem, rc::rd32(c.mem, q.begin().next()));
	if (!peek) received_drop_front(c);
	platform::sync::leave(c, globals::mp_received_lock);
	rc::wr32(c.mem, globals::mp_messages_received, rc::rd32(c.mem, globals::mp_messages_received) + 1);
	rc::wr32(c.mem, globals::mp_bytes_received, rc::rd32(c.mem, globals::mp_bytes_received) + m.size());
	remark(c, 3, globals::str_mp_received, {u32(static_cast<int32_t>(m.kind().get())), u32(m.from()), m.addr + static_cast<uint32_t>(offsetof(MessageHeadLayout, label)),
	                                        m.size()});
	return m.addr;
}

// The static initialiser (0x0049b030): the deque made empty with an
// allocator from its `push ecx` (0x0049b031), an empty class's byte that
// nothing reads, which the rewrite makes 0; its destructor registered.
uint32_t received_initialize(rc::Cpu& c) {
	const MessageDeque q = the_received(c);
	q.allocator() = 0;
	dead_stack_copied(c, q.allocator().addr, 1);
	q.begin().clear();
	q.end().clear();
	q.map() = 0;
	q.map_size() = 0;
	q.size() = 0;
	return call(c, civ3_atexit, {entries::mp_received_destroy});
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
	platform::sync::enter(c, globals::mp_hosts_lock);
	const HostList hosts = the_hosts(c);
	uint32_t entry = 0;
	int32_t left = index;
	for (HostNode n(c.mem, hosts.head()->next().get()); n.addr != hosts.head().get(); n = HostNode(c.mem, n.next().get())) {
		if (left-- == 0) {
			entry = n.entry().get();
			break;
		}
	}
	platform::sync::leave(c, globals::mp_hosts_lock);
	remark(c, 1, globals::str_mp_enum_host, {u32(index), entry});
	return {c.mem, entry};
}

void hosts_clear(rc::Cpu& c) {
	const HostList hosts = the_hosts(c);
	const uint32_t head = hosts.head().get();
	for (HostNode n(c.mem, hosts.head()->next().get()); n.addr != hosts.head().get(); n = HostNode(c.mem, n.next().get())) {
		if (const HostEntry e = *n.entry(); e.addr) free_block(c, e.addr);
	}
	for (uint32_t n = HostNode(c.mem, head).next().get(); n != head;) {
		const HostNode node(c.mem, n);
		n = node.next().get();
		HostNode(c.mem, node.prev().get()).next().set(node.next().get());
		HostNode(c.mem, node.next().get()).prev().set(node.prev().get());
		free_block(c, node.addr);
		hosts.size() -= 1;
	}
}

void hosts_expire(rc::Cpu& c) {
	const int32_t kept = static_cast<int32_t>(host_kept_intervals * rc::rd32(c.mem, globals::mp_enum_interval));
	platform::sync::enter(c, globals::mp_hosts_lock);
	const HostList hosts = the_hosts(c);
	uint32_t n = hosts.head()->next().get();
	while (n != hosts.head().get()) {
		const HostNode node(c.mem, n);
		const HostEntry e = *node.entry();
		if (static_cast<int32_t>(platform::timer::ticks(c) - e.found_at()) > kept) {
			if (e.addr) {
				forget_host(c, e.addr);
				free_block(c, e.addr);
			}
			n = node.next().get();
			HostNode(c.mem, node.prev().get()).next().set(node.next().get());
			HostNode(c.mem, node.next().get()).prev().set(node.prev().get());
			free_block(c, node.addr);
			hosts.size() -= 1;
		} else {
			n = node.next().get();
		}
	}
	platform::sync::leave(c, globals::mp_hosts_lock);
}

gaddr<const void> host_reply(rc::Cpu& c, int32_t index) {
	const HostEntry e = host_at(c, index);
	return e.addr ? e.reply().get() : 0;
}

uint32_t host_round_trip(rc::Cpu& c, int32_t index) {
	const HostEntry e = host_at(c, index);
	return e.addr ? e.round_trip().get() : 0;
}

void set_search_reply(rc::Cpu& c, gaddr<const void> reply, uint32_t size) {
	rc::wr32(c.mem, globals::mp_search_reply, reply.addr);
	rc::wr32(c.mem, globals::mp_search_reply_size, size);
}

// The static initialiser (0x0049b440): the list's sentinel, a node of its
// own before and after it, its allocator a byte of the initialiser's frame
// that nothing set (0x0049b441), which the rewrite makes 0; its destructor
// registered.
uint32_t hosts_initialize(rc::Cpu& c) {
	const HostList hosts = the_hosts(c);
	hosts.allocator() = 0;
	dead_stack_copied(c, hosts.allocator().addr, 1);
	const HostNode head(c.mem, new_block(c, sizeof(HostNodeLayout)));
	head.next().set(head.addr);
	head.prev().set(head.addr);
	hosts.head().set(head.addr);
	hosts.size() = 0;
	return call(c, civ3_atexit, {entries::mp_hosts_destroy});
}

// The list's destructor (0x0049b480): its nodes freed, not their entries,
// then its sentinel.
void hosts_destroy(rc::Cpu& c) {
	const HostList hosts = the_hosts(c);
	const uint32_t head = hosts.head().get();
	for (uint32_t n = HostNode(c.mem, head).next().get(); n != head;) {
		const HostNode node(c.mem, n);
		n = node.next().get();
		HostNode(c.mem, node.prev().get()).next().set(node.next().get());
		HostNode(c.mem, node.next().get()).prev().set(node.prev().get());
		free_block(c, node.addr);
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
	rc::wr32(c.mem, globals::multiplayer_state, layer_none);
	rc::wr32(c.mem, globals::mp_host_id, 0);
	rc::wr32(c.mem, globals::mp_local_id, 0);
	rc::wr32(c.mem, globals::mp_messages_received, 0);
	rc::wr32(c.mem, globals::mp_bytes_received, 0);
	rc::wr32(c.mem, globals::mp_messages_sent, 0);
	rc::wr32(c.mem, globals::mp_bytes_sent, 0);
	const uint32_t now = platform::timer::milliseconds(c);
	rc::wr32(c.mem, globals::mp_search_reply, 0);
	rc::wr32(c.mem, globals::mp_search_reply_size, 0);
	rc::wr32(c.mem, globals::mp_layer_started, now);
}

// The layer's group of debug remarks, NetWork (0x00499810), added; its
// result lands where the layer's remark keeps its return address.
uint32_t layer_log_initialize(rc::Cpu& c) {
	const uint32_t r = direct<remark_group_add>(c, gaddr<const char>(rc::rd32(c.mem, globals::mp_remark_group)));
	rc::wr32(c.mem, globals::mp_remark_return_address, r);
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
