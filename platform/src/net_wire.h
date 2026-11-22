// The network session's packets (platform/src/net_node.cpp): their kinds and
// little-endian encoding, the same on every host.
#pragma once

#include "platform/host/net.h"
#include "platform/net.h"

#include <cstdint>
#include <cstring>
#include <span>
#include <string>
#include <vector>

namespace platform::net::wire {

// The protocol's version, which peers compare (platform/host/net.h's
// identity). Raise it with any change to what this file encodes or to what a
// packet means.
inline constexpr uint32_t kProtocol = 2;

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

// Searches go outside ENet, as datagrams on its socket that begin with this.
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
	Writer& wstr(const std::u16string& s) {
		u32(static_cast<uint32_t>(s.size()));
		for (char16_t c : s) u16(c);
		return *this;
	}
	Writer& guid(const Guid& g) {
		b.insert(b.end(), g.begin(), g.end());
		return *this;
	}
	Writer& description(const Description& d) {
		u32(d.flags).guid(d.instance).guid(d.application).u32(d.max_players).u32(d.players);
		return wstr(d.name).wstr(d.password).bytes(d.reserved).bytes(d.application_reserved);
	}
	Writer& info(const PlayerInfo& i) { return wstr(i.name).bytes(i.data); }
	Writer& address(const Address& a) { return str(a.host).u16(a.port); }
	Writer& identity(const host::net::Identity& i) {
		return u32(i.protocol).str(i.inputs_key).str(i.exe_md5).str(i.jgl_md5);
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
	std::vector<uint8_t> bytes() {
		const uint32_t n = u32();
		if (!need(n)) return {};
		std::vector<uint8_t> v(b.begin() + at, b.begin() + at + n);
		at += n;
		return v;
	}
	std::string str() {
		const auto v = bytes();
		return {v.begin(), v.end()};
	}
	std::u16string wstr() {
		const uint32_t n = u32();
		if (!need(size_t{n} * 2)) return {};
		std::u16string s;
		for (uint32_t i = 0; i < n; ++i) s.push_back(static_cast<char16_t>(u16()));
		return s;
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
		d.flags = u32();
		d.instance = guid();
		d.application = guid();
		d.max_players = u32();
		d.players = u32();
		d.name = wstr();
		d.password = wstr();
		d.reserved = bytes();
		d.application_reserved = bytes();
		return d;
	}
	PlayerInfo info() {
		PlayerInfo i;
		i.name = wstr();
		i.data = bytes();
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
		i.exe_md5 = str();
		i.jgl_md5 = str();
		return i;
	}
	// Whether all of it was read, and nothing more.
	bool done() const { return ok && at == b.size(); }
};

} // namespace platform::net::wire
