// The network layer (0x00499810 to 0x0049ca70, and the game's wrappers of
// it from 0x0047b300): the game's side of a network session. The original
// drives DirectPlay 8's peer through its COM objects; this one calls the
// platform's session (platform/net.h) directly, and its handler takes the
// platform's events where the original's took DirectPlay's messages
// (hle/src/dplay8.cpp is the table of correspondences, and still serves
// the builds without hand-written code). civ3/net/layer.cpp holds what
// talks to the session, civ3/net/layer_state.cpp the layer's own state
// that the game reads (the queue of received messages, the hosts found,
// the setup's slots of players gone) and civ3/net/departures.cpp what the
// game does when a player has gone.
//
// What the layer keeps in guest memory is what the game reads: the state
// of the session (globals::multiplayer_state), this machine's and the
// host's ids, the queue that the poll takes messages from, the hosts that
// the lobby lists, and what a host answers searches with. DirectPlay's
// objects, its buffers and its statistics are gone: only the original's
// network code named their globals.
//
// DirectPlay Voice is not part of the remaster (#435). The original's voice
// start-up fails under it, as DirectPlay Voice's COM classes are not
// registered, and every caller ignores the failure: voice_ready stays
// clear, and the voice functions return DVERR_NOTINITIALIZED.
#pragma once

#include "civ3/guest/bytes.h"
#include "civ3/guest/word.h"
#include "civ3/guest/native.h"
#include "civ3/net/message.h"
#include "civ3/guest/override.h"
#include "civ3/guest/view.h"

#include <cstdint>

namespace civ3::net {
struct HostNode;
}

namespace civ3::net {

// The session's states (globals::multiplayer_state): none, the layer
// started, hosting under way, joining under way, hosting, joined, and
// closing (0x00499d00, 0x0049a920, 0x0049ab90, 0x00499940).
enum LayerState : int32_t {
	layer_none = 0,
	layer_started = 1,
	layer_hosting = 2,
	layer_joining = 3,
	layer_host = 4,
	layer_joined = 5,
	layer_closing = 6,
};

// The HRESULTs the layer returns, as the original's code and DirectPlay
// make them.
namespace hr {
inline constexpr uint32_t ok = 0;
inline constexpr uint32_t pending = 0x0015800e;            // DPNSUCCESS_PENDING
inline constexpr uint32_t no_interface = 0x80004002;       // E_NOINTERFACE
inline constexpr uint32_t pointer = 0x80004003;            // E_POINTER
inline constexpr uint32_t invalid_arg = 0x80070057;        // E_INVALIDARG
inline constexpr uint32_t class_not_registered = 0x80040154; // REGDB_E_CLASSNOTREG
inline constexpr uint32_t already_connected = 0x80158060;
inline constexpr uint32_t already_initialized = 0x80158080;
inline constexpr uint32_t buffer_too_small = 0x80158100;
inline constexpr uint32_t connection_lost = 0x80158160;
inline constexpr uint32_t host_rejected = 0x80158260;
inline constexpr uint32_t invalid_address = 0x80158370;
inline constexpr uint32_t invalid_handle = 0x80158360;
inline constexpr uint32_t invalid_player = 0x801583b0;
inline constexpr uint32_t no_connection = 0x80158400;
inline constexpr uint32_t no_response = 0x80158430;
inline constexpr uint32_t not_allowed = 0x80158440;
inline constexpr uint32_t not_host = 0x80158450;
inline constexpr uint32_t session_full = 0x801584d0;
inline constexpr uint32_t uninitialized = 0x80158500;
inline constexpr uint32_t user_cancel = 0x80158520;
// What the handler answers a search or a join with while the network
// object finds no machine's player (0x0049b9eb, 0x0049ba58).
inline constexpr uint32_t refused = 0x80158610;
// mp_close's of a layer never started (0x0049994f).
inline constexpr uint32_t not_started = 0x80158640;
// DirectPlay Voice's: not initialised (0x0049bcf9), and a target that is
// none of its players (0x0049bd76).
inline constexpr uint32_t voice_not_initialized = 0x80150169;
inline constexpr uint32_t voice_invalid_target = 0x80150087;
} // namespace hr

// The DirectPlay ids the game knows a player by: the platform's, which
// never makes 0 (platform::net::everyone).
using PlayerId = uint32_t;

// ---------------------------------------------------------------- the queue of received messages

// A deque element, and a block of them, which the deque's map points to.
using MessagePointer = gaddr<MessageHead>;
using MessageBlock = gaddr<MessagePointer>;

// A std::deque<MessageHead*>'s iterator, as MSVC 6 lays it out: the block
// it is in, the block's end, the element, and the block's place in the map.
struct DequeIteratorLayout {
	MessageBlock first;                // 0x00
	MessageBlock last;                 // 0x04
	MessageBlock next;                 // 0x08
	gaddr<MessageBlock> node;          // 0x0c
};
static_assert(sizeof(DequeIteratorLayout) == 0x10);

struct DequeIterator : View<DequeIterator, DequeIteratorLayout> {
	using View::View;
	CIV3_FIELDS(first, last, next, node)

	// The iterator at `next` of the block whose place in the map is `node`
	// (0x0049ca10).
	void set(const rc::Cpu& c, MessageBlock to, gaddr<MessageBlock> at) const {
		first() = deref(c, at).get();
		last() = deref(c, at).get().plus(block_size);
		next() = to;
		node() = at;
	}
	void clear() const { first() = nullptr, last() = nullptr, next() = nullptr, node() = nullptr; }

	// A block of the deque: 0x400 pointers.
	static constexpr int32_t block_size = 0x400;
	static constexpr uint32_t block_bytes = block_size * 4;
};

// The layer's queue of the messages that came (globals::mp_received), a
// std::deque<MessageHead*> that the handler appends each received message
// to and the poll takes them from (0x0049b100).
struct MessageDequeLayout {
	// An empty class's byte, which nothing reads (0x0049b030).
	uint8_t allocator;                 // 0x00
	uint8_t pad0[3];
	embed<DequeIterator> begin;        // 0x04
	embed<DequeIterator> end;          // 0x14
	gaddr<MessageBlock> map;           // 0x24
	uint32_t map_size;                 // 0x28
	uint32_t size;                     // 0x2c, globals::mp_received_count
};
static_assert(offsetof(MessageDequeLayout, begin) == 0x04);
static_assert(offsetof(MessageDequeLayout, end) == 0x14);
static_assert(offsetof(MessageDequeLayout, map) == 0x24);
static_assert(offsetof(MessageDequeLayout, size) == 0x2c);
static_assert(sizeof(MessageDequeLayout) == 0x30);

struct MessageDeque : View<MessageDeque, MessageDequeLayout> {
	using View::View;
	CIV3_FIELDS(allocator, begin, end, map, map_size, size)
};

CIV3_GLOBAL(the_received, mp_received, MessageDeque);

// ---------------------------------------------------------------- the hosts found

// DPN_APPLICATION_DESC as a host found describes its session: the found
// host's entry keeps a copy, whose pointers are of no session of this
// machine's (the original's point into DirectPlay's message, freed as its
// handler returns), so nothing reads them.
struct SessionDescriptionLayout {
	uint32_t size;                     // 0x00, 0x48
	uint32_t flags;                    // 0x04
	uint8_t instance[16];              // 0x08, the session's GUID
	uint8_t application[16];           // 0x18
	uint32_t max_players;              // 0x28
	uint32_t players;                  // 0x2c
	uint32_t name;                     // 0x30
	uint32_t password;                 // 0x34
	uint32_t reserved;                 // 0x38
	uint32_t reserved_size;            // 0x3c
	uint32_t application_reserved;     // 0x40
	uint32_t application_reserved_size; // 0x44
};
static_assert(offsetof(SessionDescriptionLayout, instance) == 0x08);
static_assert(offsetof(SessionDescriptionLayout, max_players) == 0x28);
static_assert(sizeof(SessionDescriptionLayout) == 0x48);

struct SessionDescription : View<SessionDescription, SessionDescriptionLayout> {
	using View::View;
	CIV3_FIELDS(size, flags, instance, application, max_players, players, name, password, reserved, reserved_size,
	            application_reserved, application_reserved_size)
};

// A host that a search found (0x0049b680), with the host's answer after it.
struct HostEntryLayout {
	// GetTickCount's when its last answer came; 0 for one whose answer
	// changed size, which the next expiry drops.
	uint32_t found_at;                 // 0x00
	uint32_t round_trip;               // 0x04, ms
	char name[0x40];                   // 0x08, the session's
	gaddr<void> reply;                 // 0x48, the bytes after the entry
	uint32_t reply_size;               // 0x4c
	// The host's address, an IDirectPlay8Address in the original; 0 in the
	// rewrite, which keeps it on the host's side (layer.cpp's hosts).
	uint32_t address;                  // 0x50
	embed<SessionDescription> description; // 0x54
};
static_assert(offsetof(HostEntryLayout, reply) == 0x48);
static_assert(offsetof(HostEntryLayout, address) == 0x50);
static_assert(offsetof(HostEntryLayout, description) == 0x54);
static_assert(sizeof(HostEntryLayout) == 0x9c);

struct HostEntry : View<HostEntry, HostEntryLayout> {
	using View::View;
	CIV3_FIELDS(found_at, round_trip, name, reply, reply_size, address, description)
};

struct HostNode;

// A std::list<HostEntry*>'s node.
struct HostNodeLayout {
	gaddr<HostNode> next;              // 0x00
	gaddr<HostNode> prev;              // 0x04
	gaddr<HostEntry> entry;            // 0x08
};
static_assert(sizeof(HostNodeLayout) == 0x0c);

struct HostNode : View<HostNode, HostNodeLayout> {
	using View::View;
	CIV3_FIELDS(next, prev, entry)
};

// The hosts found (globals::mp_hosts), a std::list<HostEntry*>.
struct HostListLayout {
	uint8_t allocator;                 // 0x00, an empty class's byte (0x0049b441)
	uint8_t pad0[3];
	gaddr<HostNode> head;              // 0x04, the list's sentinel
	uint32_t size;                     // 0x08
};
static_assert(sizeof(HostListLayout) == 0x0c);

struct HostList : View<HostList, HostListLayout> {
	using View::View;
	CIV3_FIELDS(allocator, head, size)
};

CIV3_GLOBAL(the_hosts, mp_hosts, HostList);

// A found host's entry is kept for three of DirectPlay's enumeration
// intervals since its last answer (0x0049b4e0, 0x0049ae60).
inline constexpr uint32_t host_kept_intervals = 3;
// TCP/IP's enumeration interval, DPN_SP_CAPS' dwDefaultEnumRetryInterval,
// which the original takes from GetSPCaps (0x0049a54e) into
// globals::mp_enum_interval: DirectPlay's default, which the HLE's adapter
// answers too (hle/src/dplay8.cpp, peer_get_sp_caps).
inline constexpr uint32_t enum_interval_ms = 1500;

// ---------------------------------------------------------------- the game's functions

// (0x0047b300, mp_slot_add) The first free of the setup's eight slots
// (globals::mp_slot_names and the two words of globals::mp_slot_words)
// given `name`, the player's id `id` and `word`: a departed player's
// (the handler's destroy, 0x0049bbd3, with DirectPlay's reason), or a
// joining one's. None where all eight hold an id.
void slot_add(rc::Cpu& c, gaddr<const char> name, PlayerId id, uint32_t word);
// (0x00495ab0, mp_local_player_slot) This machine's record
// (mp_player::local_slot).
int32_t local_player_slot(rc::Cpu& c);
// (0x00495b00, mp_departures_handle) The first of the setup's slots that
// names a player gone whose record is found handled: in the setup, the
// record's slot emptied (mp_session_remove_player); in a game, the
// player's machine counted out, the turn's wait ended where it was the
// player's, its civilization dropped where it is in the game, and either
// the game left where it was this machine's player, or "<name> <label>" in
// the log and the record and the network object's replies of the player
// emptied; then the slot emptied. Where no slot's player is found, every
// slot emptied. Whether one was handled.
uint8_t departures_handle(rc::Cpu& c);

// (0x0047b470, mp_message_next) The next message that came, taken from the
// queue, or with `peek` left in it; none where the queue is empty
// (0x0049b100, inlined).
gaddr<MessageHead> message_next(rc::Cpu& c, uint8_t peek);
// (0x0047b480, mp_message_return) A received message's buffer given back
// (0x0049b270, inlined); 0, or the session's error.
uint32_t message_return(rc::Cpu& c, gaddr<MessageHead> message);
// (0x0047b490, mp_message_send) `message` sent to `to` (net::Destination
// or a record 1 to 8) with `flags`: its head's sender, destination and
// addressee set, then the layer's send.
uint32_t message_send(rc::Cpu& c, int32_t to, MessageHead message, uint32_t flags);
// (0x0049b290, mp_layer_send) `message` sent to its head's addressee with
// its head's flags: the head's sequence and time set first. The HRESULT.
uint32_t layer_send(rc::Cpu& c, MessageHead message);

// (0x0047b530, mp_layer_is_multiplayer) and (0x0047b550,
// mp_layer_is_host): the network interface's jumps to is_multiplayer and
// is_multiplayer_host.
uint8_t layer_is_multiplayer(rc::Cpu& c);
uint8_t layer_is_host(rc::Cpu& c);
// (0x0049a340, mp_layer_local_id) globals::mp_local_id.
PlayerId layer_local_id(rc::Cpu& c);

// (0x0047b560, mp_host_begin) The layer started for the application
// `guid`: the session's network started with the layer's handler, the
// session's description made, and a search for hosts on the local network
// begun. 0 or the error. `unused` is not read.
uint32_t host_begin(rc::Cpu& c, gaddr<const uint8_t> guid, uint32_t unused);
// (0x0049a920, mp_host_session) This machine's player named `player` and a
// session named `session` hosted, the search ended. The HRESULT.
uint32_t host_session(rc::Cpu& c, gaddr<const char> player, gaddr<const char> session);
// (0x0049a850, mp_set_player_name) This machine's player named `name`.
uint32_t set_player_name(rc::Cpu& c, gaddr<const char> name);
// (0x0049ae60, mp_join_found_host) The session of the `index`th host
// found joined as `name`, while its entry is fresh; with `wait` the join's
// result is waited for.
uint32_t join_found_host(rc::Cpu& c, gaddr<const char> name, int32_t index, uint8_t wait);
// (0x0049af20, mp_connect) The session at `address`, a host name or
// address, on port 0x8fe or, for an odd `attempt`, 0x8ff, joined as
// `name`.
uint32_t connect(rc::Cpu& c, gaddr<const char> name, gaddr<const char> address, uint8_t wait, int32_t attempt);
// (0x0049af60, mp_connect_ip) The same at the IPv4 address `ip`, its first
// byte the first number.
uint32_t connect_ip(rc::Cpu& c, gaddr<const char> name, uint32_t ip, uint8_t wait, int32_t attempt);
// (0x0049ad80, mp_join_complete) Where the join's result has come and is
// 0, what a join that waited does after it (the search ended); the
// result.
uint32_t join_complete(rc::Cpu& c);
// (0x0049c600, mp_cancel_connect) The join under way ended; its result
// comes as cancelled. 0, as CancelAsyncOperation's.
uint32_t cancel_connect(rc::Cpu& c);
// (0x00499940, mp_close) The session left, the network stopped and the
// layer's state emptied. 0, or where the layer was not started its
// HRESULT.
uint32_t close(rc::Cpu& c);
// (0x0047b520, mp_host_end) mp_close.
uint32_t host_end(rc::Cpu& c);

// (0x0049b4e0, mp_hosts_expire) The hosts found that last answered more
// than three enumeration intervals ago dropped.
void hosts_expire(rc::Cpu& c);
// (0x0049b580, mp_host_reply) The `index`th host's answer, none past the
// last. (0x0049b5f0, mp_host_round_trip) Its round trip in ms, 0 past the
// last.
gaddr<const void> host_reply(rc::Cpu& c, int32_t index);
uint32_t host_round_trip(rc::Cpu& c, int32_t index);
// (0x0049b660, mp_set_search_reply) What a host answers a search with:
// `size` bytes at `reply` (mp_session_describe's).
void set_search_reply(rc::Cpu& c, gaddr<const void> reply, uint32_t size);

// The static initialisers' (0x0047b510, 0x00499810, 0x0049b030 and
// 0x0049b440) and the exit's destructors of the queue and the list
// (0x0049b050, 0x0049b480).
void layer_initialize(rc::Cpu& c);
uint32_t layer_log_initialize(rc::Cpu& c);
uint32_t received_initialize(rc::Cpu& c);
void received_destroy(rc::Cpu& c);
uint32_t hosts_initialize(rc::Cpu& c);
void hosts_destroy(rc::Cpu& c);

// (0x0058aad0, remark_group_add) The debug remarks' group `name` added
// where it is not one already, then the command line's /R switches read
// again; 0.
uint32_t remark_group_add(rc::Cpu& c, gaddr<const char> name);

// (0x0049bcf0, voice_transmit_stop), (0x0049bda0, voice_transmit_start)
// and (0x0049bd20, voice_transmit_to, civ3/ui/diplomacy_window.cpp): voice
// is never ready (above).
uint32_t voice_transmit_stop(rc::Cpu& c);
uint32_t voice_transmit_start(rc::Cpu& c);

// ---------------------------------------------------------------- inside the layer

// The queue's append of a received message (0x0049c640, inlined), and its
// take (0x0049b100), which layer.cpp's handler and close share.
void received_push(rc::Cpu& c, MessageHead message);
// The queue's first element dropped, its block freed where it was its last
// and the map where it was the queue's (mp_close's loop, 0x00499a93).
void received_drop_front(rc::Cpu& c);
// A remark of the layer's group (0x00499900): whether the remarks print one
// of `level`; and the remark printed with its arguments, a guest pointer or
// integer each, called `depth` below esp (past a local it points to).
bool remark_on(rc::Cpu& c, uint32_t level);
void remark(rc::Cpu& c, uint32_t level, gaddr<const char> format, std::initializer_list<Word> args, uint32_t depth = 0);
// The hosts' entries freed and the list emptied (0x0049a6e0, 0x00499a14).
void hosts_clear(rc::Cpu& c);
// The hosts' entry `index` from the first, none past the last, under the
// list's lock, with the layer's remark of it (0x0049ae76, 0x0049b580,
// 0x0049b5f0).
HostEntry host_at(rc::Cpu& c, int32_t index);
// The address of the found host whose entry is `entry` forgotten, as the
// original releases the entry's IDirectPlay8Address (layer.cpp).
void forget_host(rc::Cpu& c, HostEntry entry);

} // namespace civ3::net

CIV3_NATIVE(cdecl, civ3::net::slot_add, mp_slot_add);
CIV3_NATIVE(cdecl, civ3::net::local_player_slot, mp_local_player_slot);
CIV3_NATIVE(cdecl, civ3::net::departures_handle, mp_departures_handle);
CIV3_NATIVE(cdecl, civ3::net::message_next, mp_message_next);
CIV3_NATIVE(cdecl, civ3::net::message_return, mp_message_return);
CIV3_NATIVE(cdecl, civ3::net::message_send, mp_message_send);
CIV3_NATIVE(cdecl, civ3::net::layer_send, mp_layer_send);
CIV3_NATIVE(cdecl, civ3::net::layer_is_multiplayer, mp_layer_is_multiplayer);
CIV3_NATIVE(cdecl, civ3::net::layer_is_host, mp_layer_is_host);
CIV3_NATIVE(cdecl, civ3::net::layer_local_id, mp_layer_local_id);
CIV3_NATIVE(stdcall, civ3::net::host_begin, mp_host_begin);
CIV3_NATIVE(cdecl, civ3::net::host_session, mp_host_session);
CIV3_NATIVE(cdecl, civ3::net::set_player_name, mp_set_player_name);
CIV3_NATIVE(cdecl, civ3::net::join_found_host, mp_join_found_host);
CIV3_NATIVE(cdecl, civ3::net::connect, mp_connect);
CIV3_NATIVE(cdecl, civ3::net::connect_ip, mp_connect_ip);
CIV3_NATIVE(cdecl, civ3::net::join_complete, mp_join_complete);
CIV3_NATIVE(cdecl, civ3::net::cancel_connect, mp_cancel_connect);
CIV3_NATIVE(cdecl, civ3::net::close, mp_close);
CIV3_NATIVE(cdecl, civ3::net::host_end, mp_host_end);
CIV3_NATIVE(cdecl, civ3::net::hosts_expire, mp_hosts_expire);
CIV3_NATIVE(cdecl, civ3::net::host_reply, mp_host_reply);
CIV3_NATIVE(cdecl, civ3::net::host_round_trip, mp_host_round_trip);
CIV3_NATIVE(cdecl, civ3::net::set_search_reply, mp_set_search_reply);
CIV3_NATIVE(cdecl, civ3::net::layer_initialize, mp_layer_initialize);
CIV3_NATIVE(cdecl, civ3::net::layer_log_initialize, mp_layer_log_initialize);
CIV3_NATIVE(cdecl, civ3::net::received_initialize, mp_received_initialize);
CIV3_NATIVE(cdecl, civ3::net::received_destroy, mp_received_destroy);
CIV3_NATIVE(cdecl, civ3::net::hosts_initialize, mp_hosts_initialize);
CIV3_NATIVE(cdecl, civ3::net::hosts_destroy, mp_hosts_destroy);
CIV3_NATIVE(cdecl, civ3::net::remark_group_add, remark_group_add);
CIV3_NATIVE(cdecl, civ3::net::voice_transmit_stop, voice_transmit_stop);
CIV3_NATIVE(cdecl, civ3::net::voice_transmit_start, voice_transmit_start);
