#include "platform/lifetime.h"
#include "civ3/net/state.h"
#include "civ3/game/remarks.h"
// The network layer's own state that the game reads (civ3/include/civ3/net/
// layer.h): the queue of received messages that the poll takes from, the
// hosts that a search found, which the lobby lists, the setup's slots of
// players gone, the sends' addressing, the static initialisers and their
// exit destructors, the layer's debug remarks and voice, which is never
// ready.

#include "civ3/globals.h"
#include "civ3/text.h"
#include "civ3/net/multiplayer.h"
#include "civ3/net/mp_setup.h"
#include "civ3/net/layer_globals.h"
#include "civ3/source_literals.h"
#include "civ3/diagnostic_sites.h"
#include "civ3/exe_names.h"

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
#include "platform/timer.h"
#include "civ3/game/state.h"

#include <cstring>

namespace civ3::net {

namespace {

CIV3_GLOBAL(mp_received_most, mp_received_most, uint32_t);
CIV3_GLOBAL(mp_remark_return_address, mp_remark_return_address, uint32_t);

void* new_block(uint32_t size) { return crt::operator_new(size); }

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
	if (!game::remarks_on()) return false;
	if (level && !game::remark_groups_enabled()) return false;
	return game::print_remark(civ3::game_state, image_strings::mp_remark_group(), static_cast<int32_t>(level), nullptr) != 0;
}

void remark(uint32_t level, const char* format, std::initializer_list<crt::FormatArgument> args) {
	if (!game::remarks_on()) return;
	if (level && !game::remark_groups_enabled()) return;
	const char* const group = image_strings::mp_remark_group();
	game::print_group(civ3::game_state, group, static_cast<int32_t>(level), format, crt::FormatArguments(args));
}

uint32_t remark_group_add(const char* name) {
	const uint32_t count = game::remark_group_count();
	uint32_t k = 0;
	while (k < count && game::remark_group_names()[static_cast<int32_t>(k)] != name) ++k;
	if (k < count) {
		if (k > 0) return 0;
	} else if (count >= 0x20) {
		game::print_main_remark(civ3::game_state, 0, ::source_literals::str_remark_too_many_groups.ptr());
	} else {
		game::remark_group_names()[static_cast<int32_t>(count)] = name;
		game::remark_group_count() = count + 1;
	}
	game::remark_groups_enabled() = 0;
	game::remark_parse_command_line(civ3::game_state, game::command_line());
	game::print_main_remark(civ3::game_state, 1, ::civ3::source_literals::str_adding_remark_group.ptr(), k, name);
	return 0;
}

// ---------------------------------------------------------------- the setup's slots and the records

void slot_add(const char* name, PlayerId id, uint32_t word) {
	for (uint32_t k = 0; k < slots; ++k) {
		if (mp_setup::slot_words()[0][k]) continue;
		mp_setup::slot_name_set(k, name);
		mp_setup::slot_words()[0][k] = id;
		mp_setup::slot_words()[1][k] = word;
		return;
	}
}

// The original calls the layer's getter of this machine's id for each
// record (0x00495ad1), which only reads it.
int32_t local_player_slot() { return mp_player::local_slot(); }

PlayerId layer_local_id() { return mp_local_id(); }

uint8_t layer_is_multiplayer() { return static_cast<uint8_t>(civ3::net::is_multiplayer()); }
uint8_t layer_is_host() { return static_cast<uint8_t>(civ3::net::is_multiplayer_host()); }

// ---------------------------------------------------------------- the sends

void message_send(int32_t to, MessageHead* message, uint32_t flags) {
	message->from = local_player_slot();
	message->to = to;
	message->send_flags = flags;
	switch (to) {
	case to_all: message->to_id = 0; break;
	case to_host: message->to_id = mp_host_id(); break;
	case to_self: message->to_id = mp_local_id(); break;
	default: message->to_id = mp_player::id_of(to);
	}
	message->MessageHead::send();
}

// ---------------------------------------------------------------- the queue of received messages

} // namespace civ3::net

// MSVC 6's deque<T*>::push_back (0x0049c640): a block of 0x400 pointers made
// where the last is full, and the map of the blocks made, or grown to twice
// the blocks it holds where the last block's place is its last
// (0x0049c990).
void civ3::net::MessageHead::push_received() {
	MessageHead* message = this;
	MessageDeque* q = &the_received_messages();
	DequeIterator* begin = &q->begin, *end = &q->end;
	// The map grown to `count` places, the old blocks' places from a quarter
	// of it on; where the first of them is.
	const auto grow_map = [&](uint32_t count) {
		MessageBlock* const map = static_cast<MessageBlock*>(new_block(sizeof(MessageBlock) * count));
		MessageBlock* const at = (map + static_cast<int32_t>(count >> 2));
		MessageBlock* to = at;
		for (MessageBlock* from = begin->node; from != (end->node + 1); from = (from + 1), to = (to + 1))
			(*to) = (*from);
		civ3::crt::operator_delete(q->map);
		q->map = map;
		q->map_size = count;
		return at;
	};
	// A new block placed after the last: in the map's next place, or in a
	// grown map's. The iterators are set as the original sets them.
	const auto place = [&](MessageBlock block) {
		if (end->node < (q->map + static_cast<int32_t>(q->map_size) - 1)) {
			end->node = (end->node + 1);
			(*end->node) = block;
			end->set(block, end->node);
			return;
		}
		const uint32_t blocks = static_cast<uint32_t>(static_cast<int32_t>(end->node - begin->node)) + 1;
		MessageBlock* const at = grow_map(2 * blocks);
		MessageBlock* const last = (at + static_cast<int32_t>(blocks));
		(*last) = block;
		begin->set(begin->next, at);
		end->set(block, last);
	};
	if (q->size && end->next != end->last) {
		const MessageBlock slot = end->next;
		end->next = (slot + 1);
		if ((slot + 1) != end->last) {
			if (slot) (*slot) = message;
			q->size += 1;
			return;
		}
		// The block filled: the next one made at once.
		if (slot) (*slot) = message;
		const MessageBlock block = static_cast<MessagePointer*>(new_block(DequeIterator::block_bytes));
		place(block);
		q->size += 1;
		return;
	}
	const MessageBlock block = static_cast<MessagePointer*>(new_block(DequeIterator::block_bytes));
	if (!q->size) {
		q->map_size = 2;
		q->map = static_cast<MessageBlock*>(new_block(2 * sizeof(MessageBlock)));
		// The block in the map's second place, its middle the first element's.
		MessageBlock* const place = (q->map + 1);
		(*place) = block;
		begin->set((block + DequeIterator::block_size / 2), place);
		end->set((block + DequeIterator::block_size / 2), place);
	} else {
		place(block);
	}
	const MessageBlock slot = end->next;
	end->next = (slot + 1);
	if (slot) (*slot) = message;
	q->size += 1;
}

namespace civ3::net {

// MSVC 6's deque<T*>::pop_front, as the take (0x0049b16b) and mp_close
// (0x00499a93) inline it: the block freed once the first has left it, and
// the map once the queue is empty, the iterators then cleared. The map's
// pointer and size stay as they were.
void received_drop_front() {
	MessageDeque* q = &the_received_messages();
	DequeIterator* begin = &q->begin, *end = &q->end;
	begin->next = (begin->next + 1);
	q->size -= 1;
	if (q->size && begin->next != begin->last) return;
	MessageBlock* const node = begin->node;
	begin->node = (node + 1);
	civ3::crt::operator_delete((*node));
	if (!q->size) {
		begin->clear();
		end->clear();
		civ3::crt::operator_delete(q->map);
	} else {
		begin->set((*begin->node), begin->node);
	}
}

MessageHead* message_next(uint8_t peek) {
	MessageDeque* q = &the_received_messages();
	if (!q->size) return 0;
	if (static_cast<int32_t>(q->size) > static_cast<int32_t>(mp_received_most())) {
		mp_received_most() = q->size;
		remark(1, ::source_literals::str_mp_queue_size.ptr(), {q->size});
	}
	net_globals::received_lock().lock();
	MessageHead* m = (*q->begin.next);
	if (!peek) received_drop_front();
	net_globals::received_lock().unlock();
	mp_messages_received() = mp_messages_received() + 1;
	mp_bytes_received() = mp_bytes_received() + m->size;
	remark(3, ::source_literals::str_mp_received.ptr(), {static_cast<uint32_t>(static_cast<int32_t>(m->kind)), static_cast<uint32_t>(m->from), crt::format_argument(&m->label),
	                                        m->size});
	return m;
}

// The static initialiser (0x0049b030): the deque made empty with an
// allocator from its `push ecx` (0x0049b031), an empty class's byte that
// nothing reads, which the rewrite makes 0; its destructor registered.
uint32_t received_initialize() {
	MessageDeque* q = &the_received_messages();
	q->allocator = 0;

	q->begin.clear();
	q->end.clear();
	q->map = 0;
	q->map_size = 0;
	q->size = 0;
	return platform::lifetime::on_exit(&received_destroy);
}

// The deque's destructor (0x0049b060): every element dropped as the take
// drops one, the blocks and the map freed with the last.
void received_destroy() {
	while (the_received_messages().size) received_drop_front();
}

// ---------------------------------------------------------------- the hosts found

// The hosts' entry `index` from the list's first, or none past the last
// (0x0049b580's walk, which 0x0049b5f0 and 0x0049ae60 share): under the
// list's lock, and the layer's remark of it.
HostEntry* host_at(int32_t index) {
	net_globals::hosts_lock().lock();
	HostList* hosts = &the_host_list();
	HostEntry* entry = nullptr;
	int32_t left = index;
	for (HostNode* n = hosts->head->next; n != hosts->head; n = n->next) {
		if (left-- == 0) {
			entry = n->entry;
			break;
		}
	}
	net_globals::hosts_lock().unlock();
	remark(1, ::source_literals::str_mp_enum_host.ptr(), {static_cast<uint32_t>(index), crt::format_argument(entry)});
	return static_cast<HostEntry*>(entry);
}

void hosts_clear() {
	HostList* hosts = &the_host_list();
	HostNode* head = hosts->head;
	for (HostNode* n = hosts->head->next; n != hosts->head; n = n->next) {
		if (HostEntry* e = n->entry; e) civ3::crt::operator_delete(e);
	}
	for (HostNode* n = head->next; n != head;) {
		HostNode* node(n);
		n = node->next;
		node->prev->next = node->next;
		node->next->prev = node->prev;
		civ3::crt::operator_delete(node);
		hosts->size -= 1;
	}
}

void hosts_expire() {
	const int32_t kept = static_cast<int32_t>(host_kept_intervals * mp_enum_interval());
	net_globals::hosts_lock().lock();
	HostList* hosts = &the_host_list();
	HostNode* n = hosts->head->next;
	while (n != hosts->head) {
		HostNode* node(n);
		HostEntry* e = node->entry;
		if (static_cast<int32_t>(platform::timer::milliseconds() - e->found_at) > kept) {
			if (e) {
				e->HostEntry::forget();
				civ3::crt::operator_delete(e);
			}
			n = node->next;
			node->prev->next = node->next;
			node->next->prev = node->prev;
			civ3::crt::operator_delete(node);
			hosts->size -= 1;
		} else {
			n = node->next;
		}
	}
	net_globals::hosts_lock().unlock();
}

const uint8_t* host_reply(int32_t index) {
	HostEntry* e = host_at(index);
	return e ? e->reply : 0;
}

uint32_t host_round_trip(int32_t index) {
	HostEntry* e = host_at(index);
	return e ? e->round_trip : 0;
}

void set_search_reply(const void* reply, uint32_t size) {
	mp_search_reply() = reinterpret_cast<uint8_t*>(const_cast<void*>(reply));
	mp_search_reply_size() = size;
}

// The static initialiser (0x0049b440): the list's sentinel, a node of its
// own before and after it, its allocator a byte of the initialiser's frame
// that nothing set (0x0049b441), which the rewrite makes 0; its destructor
// registered.
uint32_t hosts_initialize() {
	HostList* hosts = &the_host_list();
	hosts->allocator = 0;

	HostNode* head(static_cast<HostNode*>(new_block(sizeof(HostNode))));
	head->next = head;
	head->prev = head;
	hosts->head = head;
	hosts->size = 0;
	return platform::lifetime::on_exit(&hosts_destroy);
}

// The list's destructor (0x0049b480): its nodes freed, not their entries,
// then its sentinel.
void hosts_destroy() {
	HostList* hosts = &the_host_list();
	HostNode* head = hosts->head;
	for (HostNode* n = head->next; n != head;) {
		HostNode* node(n);
		n = node->next;
		node->prev->next = node->next;
		node->next->prev = node->prev;
		civ3::crt::operator_delete(node);
		hosts->size -= 1;
	}
	civ3::crt::operator_delete(hosts->head);
	hosts->head = 0;
	hosts->size = 0;
}

// ---------------------------------------------------------------- the static initialisers

// The layer's statics (0x0047b510, which jumps to 0x00499830): the session
// none, the ids none, the counts of messages none, the layer's start now,
// and no answer to searches. The original also clears its statics of
// DirectPlay's objects and buffers, which the rewrite has none of.
void layer_initialize() {
	multiplayer_state() = layer_none;
	mp_host_id() = 0;
	mp_local_id() = 0;
	mp_messages_received() = 0;
	mp_bytes_received() = 0;
	mp_messages_sent() = 0;
	mp_bytes_sent() = 0;
	const uint32_t now = platform::timer::milliseconds();
	mp_search_reply() = 0;
	mp_search_reply_size() = 0;
	mp_layer_started() = now;
}

// The layer's group of debug remarks, NetWork (0x00499810), added; its
// result lands where the layer's remark keeps its return address.
uint32_t layer_log_initialize() {
	const uint32_t r = remark_group_add(static_cast<const char*>(image_strings::mp_remark_group()));
	mp_remark_return_address() = r;
	return r;
}

// ---------------------------------------------------------------- voice

uint32_t voice_transmit_stop() { return hr::voice_not_initialized; }
uint32_t voice_transmit_start() { return hr::voice_not_initialized; }

} // namespace civ3::net

