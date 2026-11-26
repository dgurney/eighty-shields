// The network layer's session (civ3/include/civ3/net/layer.h): the start, the
// hosting, the joins, the sends and the close on the platform's session
// (platform/net.h), and the handler of its events, which does for each what
// the original's handler (0x0049b9c0) does for the DirectPlay message that
// the HLE's adapter makes of it (hle/src/dplay8.cpp). Where the original
// calls one of DirectPlay's methods, this calls what the adapter calls in its
// place, in the same order, so that a session with the original's layer on
// the adapter and one with this layer play the same game.
//
// Dropped with DirectPlay's objects: its service providers, its addresses
// and their URLs, its capabilities and connection statistics, the
// enumeration of the session's players (0x009afd3c, which only the
// statistics read), and the remarks that print only those (DPN_CAPS,
// DPN_SP_CAPS, HostAddr, SelfAddr, the local host's addresses, NetQ and
// the connection's figures), as no platform call stands for them. The
// remarks never print in the remaster in any case: none of their groups is
// on, which only a /R switch of the command line turns on
// (remark_parse_command_line, 0x0058a981), and the remaster's command line
// is the exe's path alone (platform/src/process.cpp).

#include "civ3/net/layer_globals.h"
#include "civ3/engine/debug_trace.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "civ3/source_literals.h"
#include "civ3/guest/override.h"

namespace {
namespace source_literals {

CIV3_LITERAL(str_mp_default_session, char16_t[19], u"Mission Impossible");
CIV3_STRING(str_mp_description, "%S - %d/%d flags:%X");
CIV3_STRING(str_mp_join_data, "Firaxis");
CIV3_STRING(str_mp_join_refusal, "You are so uncool, get outa here");
CIV3_STRING(str_mp_join_welcome, "You are a hipster, come on in");
CIV3_STRING(str_mp_port, "Port = %d");
CIV3_STRING(str_mp_receive_bytes, "RecvBytes = %u");
CIV3_STRING(str_mp_receive_calls, "RecvCalls = %u");
CIV3_STRING(str_mp_send_bytes, "SendBytes = %u");
CIV3_STRING(str_mp_send_calls, "SendCalls = %u");
CIV3_STRING(str_mp_sent, "[%4d] %4d.%03d NetMsg[%d] to %d, size %d");
CIV3_STRING(str_mp_time_alive, "TimeAlive = %u");

} // namespace source_literals
} // namespace

#include "civ3/game/prefs.h"
#include "civ3/net/layer.h"
#include "civ3/net/mp_object.h"
#include "civ3/net/mp_session.h"
#include "civ3/net/session.h"
#include "platform/heap.h"
#include "platform/net.h"
#include "platform/sync.h"
#include "platform/timer.h"

#include <algorithm>
#include <cstring>
#include <map>
#include <optional>
#include <string>
#include <vector>


namespace civ3::net {

namespace {

namespace pn = platform::net;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
bool failed(uint32_t hr) { return static_cast<int32_t>(hr) < 0; }

int32_t state(const rc::Cpu& c) { return static_cast<int32_t>(net_globals::multiplayer_state(c).get()); }
void set_state(rc::Cpu& c, LayerState s) { net_globals::multiplayer_state(c) = s; }

// The HRESULT that the adapter's methods make of the session's results
// (hle/src/dplay8.cpp, hresult).
uint32_t hresult(pn::Result r) {
	switch (r) {
	case pn::Result::ok: return hr::ok;
	case pn::Result::pending: return hr::pending;
	case pn::Result::not_started: return hr::uninitialized;
	case pn::Result::already_started: return hr::already_initialized;
	case pn::Result::in_session: return hr::already_connected;
	case pn::Result::no_session: return hr::no_connection;
	case pn::Result::not_host: return hr::not_host;
	case pn::Result::no_player: return hr::invalid_player;
	case pn::Result::no_response: return hr::no_response;
	case pn::Result::not_allowed: return hr::not_allowed;
	case pn::Result::session_full: return hr::session_full;
	case pn::Result::other_build: return hr::host_rejected;
	case pn::Result::uncompared_build: return hr::host_rejected;
	case pn::Result::cancelled: return hr::user_cancel;
	}
	return hr::no_connection;
}

// The game's strings as DirectPlay's: each byte widened with its sign, as
// `movsx ax, byte` does (0x0049a93d), to the NUL or 0x104 characters.
constexpr uint32_t max_text = 0x104;
std::u16string widen(const rc::Cpu& c, gaddr<const char> text) {
	std::u16string s;
	if (!text) return s;
	const Bytes bytes(c, text);
	for (uint32_t k = 0; k < max_text; ++k) {
		const int8_t b = bytes.at<int8_t>(k);
		if (!b) break;
		s.push_back(static_cast<char16_t>(static_cast<int16_t>(b)));
	}
	return s;
}
// And back: each character's low byte, to the NUL or 0x104 characters
// (0x0049b939).
std::string narrow(const std::u16string& s) {
	std::string out;
	for (char16_t ch : s) {
		if (out.size() == max_text || !(ch & 0xff)) break;
		out.push_back(static_cast<char>(ch & 0xff));
	}
	return out;
}

std::vector<uint8_t> guest_bytes(const rc::Cpu& c, gaddr<const void> at, uint32_t n) {
	const Bytes bytes(c, at);
	std::vector<uint8_t> v(n);
	for (uint32_t k = 0; k < n; ++k) v[k] = bytes.at<uint8_t>(k);
	return v;
}
std::vector<uint8_t> guest_text(const rc::Cpu& c, gaddr<const char> text) {
	const Bytes bytes(c, text);
	std::vector<uint8_t> v;
	for (uint32_t k = 0;; ++k) {
		v.push_back(bytes.at<uint8_t>(k));
		if (!v.back()) return v;
	}
}

// Where the handler's name of a player sits below esp, as the original's
// frame holds it (0x0049b92e): its callees take its address.
constexpr uint32_t name_depth = 0x108;
gaddr<char> place_name(rc::Cpu& c, const std::string& name) {
	const gaddr<char> at = Frame(c).local<char[name_depth]>(name_depth).ptr();
	Bytes(c, at).copy(name.c_str(), name.size() + 1);
	return at;
}

class Session final : public pn::Listener {
public:
	rc::Cpu* cpu = nullptr;
	bool started = false;
	// The local player's information, SetPeerInfo's, which hosting and
	// joining take (the adapter's Peer::local).
	pn::PlayerInfo local;
	// The layer's description (the original's at 0x009afccc), which hosting
	// gives the session and which the description's read refreshes.
	pn::Description description;
	// Where a join goes (the original's second address object, 0x009afd6c):
	// none, a host found or the address given, or the device's copy, which
	// hosting makes (0x0049a9c1).
	std::optional<pn::Address> host_address;
	// The players' contexts, which the handler sets as each is created to the
	// first four bytes of its name (0x0049b9b0) and which each received
	// message's head takes (0x0049bc5f).
	std::map<pn::Player, uint32_t> contexts;
	// The received messages' blocks, by the handle that their heads keep, of
	// a heap of the layer's own, as the adapter's are of the HLE's.
	uint32_t heap = 0;
	std::map<uint32_t, gaddr<void>> buffers;
	// The found hosts' addresses, by their entries (the entries' own field
	// holds the original's address object).
	std::map<gaddr<HostEntry>, pn::Address> found;

	void event(const pn::Event& e) override;
	Answer join_query(std::span<const uint8_t> data) override;
	Answer find_query(std::span<const uint8_t> data) override;

private:
	void created(rc::Cpu& c, pn::Player p);
	void destroyed(rc::Cpu& c, pn::Player p, uint32_t reason);
	void received(rc::Cpu& c, pn::Player p, const std::vector<uint8_t>& data);
	void host_found(rc::Cpu& c, const pn::Event& e);
};

Session& session() {
	static Session s;
	return s;
}

// A process-wide count, which the adapter keeps too (hle/src/dplay8.cpp,
// next_buffer), so that the handles a saved game's held messages keep are the
// same with this layer and without it.
uint32_t next_buffer = 1;

// The description read anew from the session (0x0049a000): DirectPlay's
// GetApplicationDesc, which fails outside a session; its remark.
uint32_t description_read(rc::Cpu& c) {
	const auto d = pn::description();
	if (!d) return hr::no_connection;
	session().description = *d;
	if (remark_on(c, 1)) {
		// The session's name as the remark's %S takes it, a wide string where
		// the frame holds it.
		const std::u16string& name = d->name;
		const uint32_t depth = (2 * static_cast<uint32_t>(name.size()) + 2 + 3) & ~3u;
		const gaddr<uint8_t> at = Frame(c).local<uint8_t>(depth).ptr();
		Bytes(c, at).copy(name.c_str(), (name.size() + 1) * sizeof(char16_t));
		remark(c, 1, ::source_literals::str_mp_description.ptr(), {at, d->players, d->max_players, d->flags}, depth);
	}
	return hr::ok;
}

// The voice's start (0x0049c130) as it goes without DirectPlay Voice: its
// players and their count cleared, voice not ready, and the preference
// "Voice Quality" read and written back; where it asks for voice, the voice
// test (0x0049bf80) fails at its CoCreateInstance as the class is not
// registered. Every caller ignores the result.
uint32_t voice_start(rc::Cpu& c) {
	for (uint32_t k = 0; k < 8; ++k) net_globals::voice_players(c)[k] = 0;
	net_globals::voice_ready(c) = 0;
	net_globals::voice_player_count(c) = 0;
	const int32_t quality = direct<prefs::read_and_write_int>(c, ::civ3::source_literals::str_voice_quality.ptr().as<const char>(), 0);
	if (quality == 0 || static_cast<uint32_t>(quality) > 7) return hr::voice_not_initialized;
	return hr::class_not_registered;
}

// What a join that has its result does next (0x0049acb2, 0x0049ad8e), and
// hosting (0x0049aa49): the voice's start, the description read, and the
// search for hosts ended (CancelAsyncOperation, DPNCANCEL_ENUM).
void session_begun(rc::Cpu& c) {
	voice_start(c);
	description_read(c);
	pn::stop_finding();
}

// The join of the session at the host's address as `name` (0x0049ab90):
// this machine's player named, then the session's join with the game's
// connect data, "Firaxis"; with `wait` the join's result is handled first.
uint32_t join(rc::Cpu& c, gaddr<const char> name, uint8_t wait) {
	Session& s = session();
	if (!s.host_address) return hr::invalid_address;
	s.local.name = widen(c, name);
	if (const auto r = pn::set_local_info(s.local); r != pn::Result::ok) return hresult(r);
	set_state(c, layer_joining);
	const std::vector<uint8_t> data = guest_bytes(c, ::source_literals::str_mp_join_data.ptr(), 8);
	const uint32_t result = hresult(pn::join(*s.host_address, s.local, data, wait != 0));
	net_globals::mp_join_result(c) = result;
	set_state(c, failed(result) ? layer_started : layer_joined);
	if (!failed(result) && wait) session_begun(c);
	return result;
}

// The join's address made from the host's name or address `host` and `port`
// (0x0049a5d0), as the adapter makes the platform's of DirectPlay's.
void set_host_address(rc::Cpu& c, gaddr<const char> host, uint32_t port) {
	session().host_address = pn::Address{narrow(widen(c, host)), static_cast<uint16_t>(port)};
	remark(c, 2, ::source_literals::str_mp_port.ptr(), {port});
}

uint32_t port_of(int32_t attempt) { return 0x8fe + (attempt % 2 != 0 ? 1 : 0); }

// ---------------------------------------------------------------- the handler

void Session::event(const pn::Event& e) {
	const Code<uint32_t(uint32_t)> trace_value = code_of<&engine::debug_trace>().as<uint32_t(uint32_t)>();
	rc::Cpu& c = *cpu;
	const CallbackRegisters kept(c);
	switch (e.kind) {
	case pn::Event::Kind::player_created: created(c, e.player); break;
	case pn::Event::Kind::player_destroyed: destroyed(c, e.player, e.reason); break;
	case pn::Event::Kind::received: received(c, e.player, e.data); break;
	case pn::Event::Kind::description_changed: description_read(c); break;
	case pn::Event::Kind::host_found: host_found(c, e); break;
	case pn::Event::Kind::join_result: {
		// DPNMSG_CONNECT_COMPLETE's result, as the adapter makes it.
		const uint32_t result = e.result == pn::Result::ok ? hr::ok
		                        : e.result == pn::Result::not_allowed ? hr::host_rejected
		                                                              : hresult(e.result);
		net_globals::mp_join_result(c) = result;
		trace_value(c, result);
		break;
	}
	case pn::Event::Kind::host_migrated:
		trace_value(c, e.player);
		net_globals::mp_host_id(c) = e.player;
		if (e.player == net_globals::mp_local_id(c).get()) set_state(c, layer_host);
		break;
	case pn::Event::Kind::session_ended:
		// DPNMSG_TERMINATE_SESSION, which the original's handler ignores: the
		// players' departures say it.
		break;
	}
}

// DPNMSG_CREATE_PLAYER (0x0049b8b0): the host's and this machine's ids
// noted, and the player added to the staging screen's records.
void Session::created(rc::Cpu& c, pn::Player p) {
	const auto info = pn::player_info(p);
	if (!info) {
		contexts[p] = 0;
		return;
	}
	if (info->host) net_globals::mp_host_id(c) = p;
	if (info->local) net_globals::mp_local_id(c) = p;
	const std::string name = narrow(info->name);
	const gaddr<char> at = place_name(c, name);
	platform::sync::enter(c, civ3::to_platform(net_globals::players_lock(c).ptr()));
	direct_at<session_add_player>(c, name_depth, the_mp_session(c), at, p);
	platform::sync::leave(c, civ3::to_platform(net_globals::players_lock(c).ptr()));
	// The name's first four bytes, zeros after its end: the original copies
	// the name with its NUL into its frame (0x0049b934..0x0049b948), so only
	// a name of fewer than three characters leaves bytes of what the frame
	// held there (docs/re/departures.md, "A player's context past a short
	// name").
	uint32_t context = 0;
	for (size_t k = 0; k < std::min<size_t>(name.size(), 4); ++k) context |= uint32_t{static_cast<uint8_t>(name[k])} << (8 * k);
	contexts[p] = context;
}

// DPNMSG_DESTROY_PLAYER (0x0049bb40): the player's name, id and reason in
// the first free of the setup's slots, whose name and id the poll's
// departures take; nothing reads the reason (stored at 0x0047b34f).
void Session::destroyed(rc::Cpu& c, pn::Player p, uint32_t reason) {
	if (const auto info = pn::player_info(p)) {
		const gaddr<char> at = place_name(c, narrow(info->name));
		platform::sync::enter(c, civ3::to_platform(net_globals::players_lock(c).ptr()));
		direct_at<slot_add>(c, name_depth, at, p, reason);
		platform::sync::leave(c, civ3::to_platform(net_globals::players_lock(c).ptr()));
	}
	contexts.erase(p);
}

// DPNMSG_RECEIVE (0x0049bc35): the message's head given its sender, its
// buffer's handle and its sender's context, and the message queued. Its
// block holds a whole head at least, which the handler writes into.
void Session::received(rc::Cpu& c, pn::Player p, const std::vector<uint8_t>& data) {
	if (!heap) heap = platform::heap::create();
	const uint32_t size = std::max<uint32_t>(static_cast<uint32_t>(data.size()), head_size);
	const MessageHead block = civ3::from_platform<MessageHead>(c, platform::heap::allocate(c, heap, size, true));
	if (!data.empty()) civ3::bytes_of(block).copy(data.data(), data.size());
	const uint32_t handle = next_buffer++;
	buffers[handle] = block.ptr();
	const MessageHead m = block;
	m.to_id() = p;
	m.buffer() = handle;
	m.label() = contexts[p];
	platform::sync::enter(c, civ3::to_platform(net_globals::received_lock(c).ptr()));
	received_push(c, block);
	platform::sync::leave(c, civ3::to_platform(net_globals::received_lock(c).ptr()));
}

// DPNMSG_ENUM_HOSTS_RESPONSE (0x0049b680): the host's entry, by its
// session's instance, given the answer where it is of the same size, else
// marked to expire and a new entry made after the others.
void Session::host_found(rc::Cpu& c, const pn::Event& e) {
	const pn::Description& d = e.found.description;
	const std::string name = narrow(d.name);
	const uint32_t at = platform::timer::ticks(c);
	const uint32_t size = static_cast<uint32_t>(e.data.size());
	const auto describe = [&](HostEntry entry) {
		entry.found_at() = at;
		entry.round_trip() = e.found.round_trip_ms;
		const SessionDescription copy = entry.description();
		copy.size() = sizeof(SessionDescriptionLayout);
		copy.flags() = d.flags;
		for (uint32_t k = 0; k < 16; ++k) copy.instance()[k] = d.instance[k], copy.application()[k] = d.application[k];
		copy.max_players() = d.max_players;
		copy.players() = d.players;
		copy.name() = 0;
		copy.password() = 0;
		copy.reserved() = 0;
		copy.reserved_size() = static_cast<uint32_t>(d.reserved.size());
		copy.application_reserved() = 0;
		copy.application_reserved_size() = static_cast<uint32_t>(d.application_reserved.size());
		// lstrcpynA's of 0x40.
		const size_t n = std::min<size_t>(name.size(), 0x3f);
		for (size_t k = 0; k < n; ++k) entry.name().bytes()[static_cast<uint32_t>(k)].set(static_cast<uint8_t>(name[k]));
		entry.name().bytes()[static_cast<uint32_t>(n)].set(0);
		if (size) Bytes(entry.reply()).copy(e.data.data(), size);
	};
	platform::sync::enter(c, civ3::to_platform(net_globals::hosts_lock(c).ptr()));
	const HostList hosts = the_hosts(c);
	for (HostNode n = *hosts.head()->next(); n != hosts.head().get(); n = *n.next()) {
		const HostEntry entry = *n.entry();
		bool same = true;
		for (uint32_t k = 0; k < 16 && same; ++k) same = entry.description().instance()[k] == d.instance[k];
		if (!same) continue;
		if (entry.reply_size() == size) {
			describe(entry);
			platform::sync::leave(c, civ3::to_platform(net_globals::hosts_lock(c).ptr()));
			return;
		}
		entry.found_at() = 0;
		break;
	}
	const HostEntry entry = HostEntry(c, direct<crt::operator_new>(c, size + sizeof(HostEntryLayout)).as<HostEntry>());
	entry.address() = 0;
	entry.reply().set((civ3::bytes_of(entry) + static_cast<uint32_t>(sizeof(HostEntryLayout))).ptr());
	entry.reply_size() = size;
	describe(entry);
	found[entry.ptr()] = e.found.host;
	const HostNode head = *hosts.head();
	const HostNode node = HostNode(c, direct<crt::operator_new>(c, sizeof(HostNodeLayout)).as<HostNode>());
	node.next().set(head);
	node.prev().set(head.prev().get() ? head.prev().get() : node.ptr());
	head.prev().set(node);
	node.prev()->next().set(node);
	node.entry().set(entry);
	hosts.size() += 1;
	platform::sync::leave(c, civ3::to_platform(net_globals::hosts_lock(c).ptr()));
}

// DPNMSG_INDICATE_CONNECT (0x0049ba4e): a machine may join where the network
// object finds machines' players and its connect data is the game's,
// "Firaxis" (eight bytes, its NUL included), and is told so, or that it is
// not welcome. A shorter connect data is not the game's (docs/re/departures.md,
// "A join's connect data shorter than the game's").
pn::Listener::Answer Session::join_query(std::span<const uint8_t> data) {
	rc::Cpu& c = *cpu;
	const CallbackRegisters kept(c);
	if (!the_mp_object(c).unknown_1c()) return {};
	const std::vector<uint8_t> ours = guest_bytes(c, ::source_literals::str_mp_join_data.ptr(), 8);
	const bool game = data.size() >= ours.size() && std::equal(ours.begin(), ours.end(), data.begin());
	return {game, guest_text(c, game ? ::source_literals::str_mp_join_welcome.ptr() : ::source_literals::str_mp_join_refusal.ptr())};
}

// DPNMSG_ENUM_HOSTS_QUERY (0x0049b9e1): a search answered with the session's
// description (mp_set_search_reply's), where the network object finds
// machines' players.
pn::Listener::Answer Session::find_query(std::span<const uint8_t>) {
	rc::Cpu& c = *cpu;
	const CallbackRegisters kept(c);
	if (!the_mp_object(c).unknown_1c()) return {};
	const gaddr<uint8_t> reply = net_globals::mp_search_reply(c).get();
	return {true, reply ? guest_bytes(c, reply, net_globals::mp_search_reply_size(c).get()) : std::vector<uint8_t>{}};
}

} // namespace

void forget_host(rc::Cpu&, HostEntry entry) { session().found.erase(entry.ptr()); }

// ---------------------------------------------------------------- the start and the close

uint32_t host_begin(rc::Cpu& c, gaddr<const uint8_t> guid, uint32_t) {
	Session& s = session();
	// The start-up (0x00499d00): the locks, the network started for the
	// handler, the description of a session that keeps going when its host
	// leaves, of eight players at most.
	platform::sync::initialize(c, civ3::to_platform(net_globals::hosts_lock(c).ptr()));
	platform::sync::initialize(c, civ3::to_platform(net_globals::received_lock(c).ptr()));
	platform::sync::initialize(c, civ3::to_platform(net_globals::players_lock(c).ptr()));
	s.cpu = &c;
	if (const auto r = pn::start(&s); r != pn::Result::ok) return hresult(r);
	s.started = true;
	s.description = {};
	s.description.flags = pn::Description::migrate_host;
	if (guid)
		for (uint32_t k = 0; k < 16; ++k) s.description.application[k] = Bytes(c, guid).at<uint8_t>(k);
	s.description.max_players = 8;
	s.description.name = ::source_literals::str_mp_default_session.get();
	set_state(c, layer_started);
	// The voice's test where the preferences ask for voice, which fails as
	// voice_start's does.
	direct<prefs::read_and_write_int>(c, ::civ3::source_literals::str_voice_quality.ptr().as<const char>(), 0);
	// The device's address and its service provider's capabilities
	// (0x0049a460): of TCP/IP's, the enumeration interval that keeps hosts
	// found.
	net_globals::mp_enum_interval(c) = enum_interval_ms;
	// The search for the application's sessions on the local network,
	// without end (0x0049a6e0).
	platform::sync::enter(c, civ3::to_platform(net_globals::hosts_lock(c).ptr()));
	hosts_clear(c);
	s.found.clear();
	platform::sync::leave(c, civ3::to_platform(net_globals::hosts_lock(c).ptr()));
	s.host_address.reset();
	const uint32_t result = hresult(pn::find_hosts(s.description.application, std::nullopt, {}));
	return failed(result) ? result : 0;
}

uint32_t close(rc::Cpu& c) {
	Session& s = session();
	if (state(c) == layer_none) return hr::not_started;
	if (!s.started) return hr::no_interface;
	const uint32_t alive = platform::timer::milliseconds(c) - net_globals::mp_layer_started(c).get();
	remark(c, 1, ::source_literals::str_mp_time_alive.ptr(), {alive});
	remark(c, 1, ::source_literals::str_mp_receive_calls.ptr(), {net_globals::mp_messages_received(c).get()});
	remark(c, 1, ::source_literals::str_mp_receive_bytes.ptr(), {net_globals::mp_bytes_received(c).get()});
	remark(c, 1, ::source_literals::str_mp_send_calls.ptr(), {net_globals::mp_messages_sent(c).get()});
	remark(c, 1, ::source_literals::str_mp_send_bytes.ptr(), {net_globals::mp_bytes_sent(c).get()});
	set_state(c, layer_closing);
	// The voice's stop (0x0049c580), which has nothing to stop. The peer's
	// Close: the session left, every player's departure handled before it
	// returns, and the network stopped.
	pn::leave();
	pn::stop();
	s.started = false;
	s.contexts.clear();
	platform::timer::sleep(c, 100);
	platform::sync::enter(c, civ3::to_platform(net_globals::hosts_lock(c).ptr()));
	hosts_clear(c);
	s.found.clear();
	platform::sync::leave(c, civ3::to_platform(net_globals::hosts_lock(c).ptr()));
	platform::sync::enter(c, civ3::to_platform(net_globals::received_lock(c).ptr()));
	while (the_received(c).size()) received_drop_front(c);
	platform::sync::leave(c, civ3::to_platform(net_globals::received_lock(c).ptr()));
	// The peer's release, with the buffers of the messages that came.
	s.host_address.reset();
	for (const auto& [handle, block] : s.buffers) platform::heap::release(s.heap, civ3::to_platform(block));
	s.buffers.clear();
	platform::sync::destroy(c, civ3::to_platform(net_globals::hosts_lock(c).ptr()));
	platform::sync::destroy(c, civ3::to_platform(net_globals::received_lock(c).ptr()));
	platform::sync::destroy(c, civ3::to_platform(net_globals::players_lock(c).ptr()));
	set_state(c, layer_none);
	net_globals::mp_host_id(c) = 0;
	net_globals::mp_local_id(c) = 0;
	s.description = {};
	net_globals::mp_messages_received(c) = 0;
	net_globals::mp_bytes_received(c) = 0;
	net_globals::mp_messages_sent(c) = 0;
	net_globals::mp_bytes_sent(c) = 0;
	net_globals::mp_layer_started(c) = platform::timer::milliseconds(c);
	net_globals::mp_search_reply(c).set(0);
	net_globals::mp_search_reply_size(c) = 0;
	return 0;
}

uint32_t host_end(rc::Cpu& c) { return direct<close>(c); }

// ---------------------------------------------------------------- hosting and joining

uint32_t host_session(rc::Cpu& c, gaddr<const char> player, gaddr<const char> name) {
	Session& s = session();
	s.local.name = widen(c, player);
	if (const auto r = pn::set_local_info(s.local); r != pn::Result::ok) return hresult(r);
	s.host_address = pn::Address{};
	s.description.name = widen(c, name);
	set_state(c, layer_hosting);
	const uint32_t result = hresult(pn::host(s.description, s.local));
	set_state(c, failed(result) ? layer_started : layer_host);
	if (!failed(result)) session_begun(c);
	return result;
}

uint32_t set_player_name(rc::Cpu& c, gaddr<const char> name) {
	Session& s = session();
	s.local.name = widen(c, name);
	const uint32_t result = hresult(pn::set_local_info(s.local));
	return failed(result) ? result : 0;
}

uint32_t join_found_host(rc::Cpu& c, gaddr<const char> name, int32_t index, uint8_t wait) {
	Session& s = session();
	const HostEntry entry = host_at(c, index);
	if (!entry) return hr::invalid_address;
	const int32_t kept = static_cast<int32_t>(host_kept_intervals * net_globals::mp_enum_interval(c).get());
	if (static_cast<int32_t>(platform::timer::ticks(c) - entry.found_at()) > kept) return hr::invalid_address;
	const auto it = s.found.find(entry.ptr());
	if (it == s.found.end()) return hr::invalid_address;
	s.host_address = it->second;
	return join(c, name, wait);
}

uint32_t connect(rc::Cpu& c, gaddr<const char> name, gaddr<const char> address, uint8_t wait, int32_t attempt) {
	set_host_address(c, address, port_of(attempt));
	return join(c, name, wait);
}

uint32_t connect_ip(rc::Cpu& c, gaddr<const char> name, uint32_t ip, uint8_t wait, int32_t attempt) {
	// "%d.%d.%d.%d" of its bytes, from the first (0x0049af9d).
	const std::string text = std::to_string(ip & 0xff) + '.' + std::to_string(ip >> 8 & 0xff) + '.' +
	                         std::to_string(ip >> 16 & 0xff) + '.' + std::to_string(ip >> 24);
	session().host_address = pn::Address{text, static_cast<uint16_t>(port_of(attempt))};
	remark(c, 2, ::source_literals::str_mp_port.ptr(), {port_of(attempt)});
	return join(c, name, wait);
}

uint32_t join_complete(rc::Cpu& c) {
	if (net_globals::mp_join_result(c).get() == 0) session_begun(c);
	return net_globals::mp_join_result(c).get();
}

uint32_t cancel_connect(rc::Cpu&) {
	if (!session().started) return hr::uninitialized;
	pn::stop_joining();
	return hr::ok;
}

// ---------------------------------------------------------------- the messages

uint32_t layer_send(rc::Cpu& c, MessageHead message) {
	const uint32_t size = message.size();
	const uint32_t sent = net_globals::mp_messages_sent(c).get() + 1;
	net_globals::mp_messages_sent(c) = sent;
	net_globals::mp_bytes_sent(c) = net_globals::mp_bytes_sent(c).get() + message.size();
	message.sequence() = sent;
	message.sent_at() = platform::timer::milliseconds(c) - net_globals::mp_layer_started(c).get();
	// DPNSEND_SYNC and DPNSEND_NOLOOPBACK of the head's flags.
	constexpr uint32_t sync = 0x80000000, no_loopback = 0x20;
	const uint32_t flags = message.send_flags();
	uint32_t result = hr::uninitialized;
	if (session().started) {
		const auto r = pn::send(message.to_id(), guest_bytes(c, message.ptr(), size), !(flags & no_loopback));
		result = r != pn::Result::ok ? hresult(r) : flags & sync ? hr::ok : hr::pending;
	}
	if (result == hr::connection_lost || !failed(result)) {
		// The original's statistics of the session's players every ten
		// seconds, where the remarks of level 3 print, were DirectPlay's
		// (GetSendQueueInfo, GetConnectionInfo).
		remark_on(c, 3);
		const uint32_t at = message.sent_at();
		remark(c, 3, ::source_literals::str_mp_sent.ptr(), {message.sequence(), at / 1000, at % 1000, u32(static_cast<int32_t>(message.kind().get())),
		                                    u32(message.to()), message.size()});
	}
	return result;
}

uint32_t message_return(rc::Cpu& c, gaddr<MessageHead> message) {
	Session& s = session();
	if (!s.started) return hr::uninitialized;
	const auto it = s.buffers.find(MessageHead(c, message).buffer());
	if (it == s.buffers.end()) return hr::invalid_handle;
	platform::heap::release(s.heap, civ3::to_platform(it->second));
	s.buffers.erase(it);
	return 0;
}

} // namespace civ3::net

CIV3_ADAPTER(mp_host_begin, civ3::net::host_begin);
CIV3_ADAPTER(mp_close, civ3::net::close);
CIV3_ADAPTER(mp_host_end, civ3::net::host_end);
CIV3_ADAPTER(mp_host_session, civ3::net::host_session);
CIV3_ADAPTER(mp_set_player_name, civ3::net::set_player_name);
CIV3_ADAPTER(mp_join_found_host, civ3::net::join_found_host);
CIV3_ADAPTER(mp_connect, civ3::net::connect);
CIV3_ADAPTER(mp_connect_ip, civ3::net::connect_ip);
CIV3_ADAPTER(mp_join_complete, civ3::net::join_complete);
CIV3_ADAPTER(mp_cancel_connect, civ3::net::cancel_connect);
CIV3_ADAPTER(mp_layer_send, civ3::net::layer_send);
CIV3_ADAPTER(mp_message_return, civ3::net::message_return);
