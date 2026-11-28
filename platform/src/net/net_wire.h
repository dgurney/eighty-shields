// Network session packet kinds and little-endian wire encoding.
#pragma once

#include "platform/host/net.h"
#include "platform/net.h"

#include <cstdint>
#include <cstring>
#include <span>
#include <string>
#include <vector>

namespace platform::net::wire {

// Protocol version compared during handshake; bump on any wire format or semantic change.
inline constexpr uint32_t kProtocol = 4;
// ENet negotiates the smaller channel count. A version 2 host offers one
// channel and needs its longer join header to report the version mismatch.
inline constexpr size_t kChannels = 2;

// On a session's link, ENet's reliable sequenced channel 0.
enum class Kind : uint8_t {
	join = 1,  // joiner to host: identity, allows uncompared builds, info, data
	welcome,   // host to joiner: you, host, next id, description, members, reply
	refuse,    // host to joiner: result, reply, identity
	joined,    // host to members: member
	left,      // host to members: id, reason
	send,      // member to host: to, payload
	deliver,   // host to member: from, payload
	info,      // member to host: info; host to members: id, info
	description, // host to members: description
	end,       // host to members: reason (a session without migrate_host)
	bye,       // either way: the sender leaves
	rejoin,    // member to the new host: id
	flush,     // token: answered with flushed once what came before is in
	flushed,   // token
};

// What a packet may say it holds, past which a reader refuses it: everything
// on a link or in a datagram comes from another machine, on the local network
// or in the session, and is read as untrusted. The largest message the game
// sends is a saved game, whole and compressed by the game (0x00493300, and
// the resynchronisation's); the saves of the largest maps are a few MB, so a
// message has room for ten times that and more. Names and the other texts are
// far shorter in the game (a player's name, the session's name and password).
inline constexpr uint32_t kMaxMessage = 64u << 20; // a game's message, a join's data, an answer's reply
inline constexpr uint32_t kMaxBlob = 64u << 10;    // a player's data, a description's reserved parts
inline constexpr uint32_t kMaxText = 1024;         // a name or password
inline constexpr uint32_t kMaxShort = 256;         // an identity's parts, an address's host
inline constexpr uint32_t kMaxMembers = 32;        // a welcome's members: the transport's peers
// A whole packet on a link: a message with its kind and addressing. ENet's
// largest packet, sent or received, and what a link's packets may hold
// waiting to be read.
inline constexpr size_t kMaxPacket = size_t{kMaxMessage} + (64u << 10);

// Searches go outside ENet, as datagrams on its socket that begin with this
// and the protocol's version, so that machines of other versions ignore each
// other's searches.
inline constexpr char kMagic[4] = {'C', '3', 'R', 'n'};
enum class Datagram : uint8_t {
	query = 1, // nonce, wants an ack, application, data
	answer,    // nonce, wants an ack, description, data
	ack,       // nonce, of a query (0) or an answer (1)
	wake,      // the game's side wakes the transport
};

struct Writer {
	std::vector<uint8_t> b;
	Writer& u8(uint8_t v) {
		b.push_back(v);
		return *this;
	}
	Writer& u16(uint16_t v) { return u8(uint8_t(v)).u8(uint8_t(v >> 8)); }
	Writer& u32(uint32_t v) { return u16(uint16_t(v)).u16(uint16_t(v >> 16)); }
	Writer& bytes(std::span<const uint8_t> v) {
		u32(static_cast<uint32_t>(v.size()));
		b.insert(b.end(), v.begin(), v.end());
		return *this;
	}
	Writer& str(const std::string& s) {
		return bytes({reinterpret_cast<const uint8_t*>(s.data()), s.size()});
	}
	Writer& guid(const Guid& g) {
		b.insert(b.end(), g.begin(), g.end());
		return *this;
	}
	Writer& description(const Description& d) {
		u8(d.migrate_host).guid(d.instance).guid(d.application).u32(d.max_players).u32(d.players);
		return str(d.name).str(d.password).bytes(d.reserved).bytes(d.application_reserved);
	}
	Writer& info(const PlayerInfo& i) { return str(i.name).bytes(i.data); }
	Writer& reason(Reason r) { return u8(uint8_t(r)); }
	Writer& address(const Address& a) { return str(a.host).u16(a.port); }
	Writer& identity(const host::net::Identity& i) {
		return u32(i.protocol).str(i.inputs_key);
	}
};

// Reads what a Writer wrote; a packet too short or too long leaves ok false.
struct Reader {
	std::span<const uint8_t> b;
	size_t at = 0;
	bool ok = true;
	explicit Reader(std::span<const uint8_t> data) : b(data) {}
	bool need(size_t n) {
		if (b.size() - at < n) ok = false;
		return ok;
	}
	uint8_t u8() { return need(1) ? b[at++] : 0; }
	uint16_t u16() {
		const uint16_t lo = u8();
		return static_cast<uint16_t>(lo | u8() << 8);
	}
	uint32_t u32() {
		const uint32_t lo = u16();
		return lo | uint32_t{u16()} << 16;
	}
	// A length past `max` fails as one past the end does; neither allocates.
	bool fits(uint32_t n, uint32_t max) {
		if (n > max) ok = false;
		return ok;
	}
	std::vector<uint8_t> bytes(uint32_t max = kMaxMessage) {
		const uint32_t n = u32();
		if (!fits(n, max) || !need(n)) return {};
		std::vector<uint8_t> v(b.begin() + at, b.begin() + at + n);
		at += n;
		return v;
	}
	std::string str(uint32_t max = kMaxShort) {
		const auto v = bytes(max);
		return {v.begin(), v.end()};
	}
	// A byte that is 0 or 1.
	bool boolean() {
		const uint8_t v = u8();
		if (v > 1) ok = false;
		return v == 1;
	}
	Reason reason() {
		const uint8_t v = u8();
		if (v > uint8_t(Reason::session_ended)) ok = false;
		return static_cast<Reason>(v);
	}
	Guid guid() {
		Guid g{};
		if (need(g.size())) {
			std::memcpy(g.data(), b.data() + at, g.size());
			at += g.size();
		}
		return g;
	}
	Description description() {
		Description d;
		d.migrate_host = boolean();
		d.instance = guid();
		d.application = guid();
		d.max_players = u32();
		d.players = u32();
		d.name = str(kMaxText);
		d.password = str(kMaxText);
		d.reserved = bytes(kMaxBlob);
		d.application_reserved = bytes(kMaxBlob);
		return d;
	}
	PlayerInfo info() {
		PlayerInfo i;
		i.name = str(kMaxText);
		i.data = bytes(kMaxBlob);
		return i;
	}
	Address address() {
		Address a;
		a.host = str();
		a.port = u16();
		return a;
	}
	host::net::Identity identity() {
		host::net::Identity i;
		i.protocol = u32();
		i.inputs_key = str();
		if (i.protocol == 2) {
			str();
			str();
		}
		return i;
	}
	// Whether all of it was read, and nothing more.
	bool done() const { return ok && at == b.size(); }
};

// A datagram: the magic, the protocol's version, the kind and the body.
inline std::vector<uint8_t> datagram(Datagram kind, const std::vector<uint8_t>& body) {
	Writer w;
	w.b.assign(kMagic, kMagic + 4);
	w.u32(kProtocol).u8(uint8_t(kind)).b.insert(w.b.end(), body.begin(), body.end());
	return w.b;
}

// Whether what this machine gives the session is within what a reader takes,
// so that no other machine refuses it.
inline bool fits(const std::string& s) { return s.size() <= kMaxText; }
inline bool fits(const PlayerInfo& i) { return fits(i.name) && i.data.size() <= kMaxBlob; }
inline bool fits(const Description& d) {
	return fits(d.name) && fits(d.password) && d.reserved.size() <= kMaxBlob && d.application_reserved.size() <= kMaxBlob;
}

} // namespace platform::net::wire
