// OLE32's CoCreateInstance and DirectPlay 8's COM objects: the peer, its
// addresses and the lobbied application, as adapters on the platform's
// network session (platform/net.h), which holds the session's rules.
//
// Only multiplayer creates COM objects. DirectPlay Voice's classes stay
// unregistered: its callers (0x00499d00, 0x0049a920, 0x0049ab90,
// 0x0049ad80, through 0x0049c130 and 0x0049bf80) ignore the failure and
// leave voice_ready (0x009afa0c) clear, so the voice calls do nothing.
//
// Slots of the interfaces that the game's code does not reach trap with
// their names. The ones it reaches are those of its network layer
// (0x00499810-0x0049ca70) and its message handler (0x0049b9c0), which
// decides by message: what it ignores (send and asynchronous operations'
// completions, peer information, groups) is not sent.

#include "hle/hle.h"
#include "platform/host/rounds.h"
#include "platform/net.h"

#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace hle {

namespace {

namespace net = platform::net;

// HRESULTs.
constexpr uint32_t S_OK = 0;
constexpr uint32_t E_NOINTERFACE = 0x80004002;
constexpr uint32_t E_POINTER = 0x80004003;
constexpr uint32_t E_INVALIDARG = 0x80070057;
constexpr uint32_t CLASS_E_NOAGGREGATION = 0x80040110;
constexpr uint32_t REGDB_E_CLASSNOTREG = 0x80040154;
constexpr uint32_t DPNSUCCESS_PENDING = 0x0015800e;
constexpr uint32_t DPNERR_ALREADYCONNECTED = 0x80158060;
constexpr uint32_t DPNERR_ALREADYINITIALIZED = 0x80158080;
constexpr uint32_t DPNERR_BUFFERTOOSMALL = 0x80158100;
constexpr uint32_t DPNERR_CONNECTIONLOST = 0x80158160;
constexpr uint32_t DPNERR_DOESNOTEXIST = 0x80158180;
constexpr uint32_t DPNERR_HOSTREJECTEDCONNECTION = 0x80158260;
constexpr uint32_t DPNERR_HOSTTERMINATEDSESSION = 0x80158270;
constexpr uint32_t DPNERR_INVALIDHANDLE = 0x80158360;
constexpr uint32_t DPNERR_INVALIDPLAYER = 0x801583b0;
constexpr uint32_t DPNERR_NOCONNECTION = 0x80158400;
constexpr uint32_t DPNERR_NORESPONSE = 0x80158430;
constexpr uint32_t DPNERR_NOTALLOWED = 0x80158440;
constexpr uint32_t DPNERR_NOTHOST = 0x80158450;
constexpr uint32_t DPNERR_SESSIONFULL = 0x801584d0;
constexpr uint32_t DPNERR_UNINITIALIZED = 0x80158500;
constexpr uint32_t DPNERR_USERCANCEL = 0x80158520;

// Message ids of the handler.
constexpr uint32_t DPN_MSGID_APPLICATION_DESC = 0xffff0002;
constexpr uint32_t DPN_MSGID_CONNECT_COMPLETE = 0xffff0005;
constexpr uint32_t DPN_MSGID_CREATE_PLAYER = 0xffff0007;
constexpr uint32_t DPN_MSGID_DESTROY_PLAYER = 0xffff0009;
constexpr uint32_t DPN_MSGID_ENUM_HOSTS_QUERY = 0xffff000a;
constexpr uint32_t DPN_MSGID_ENUM_HOSTS_RESPONSE = 0xffff000b;
constexpr uint32_t DPN_MSGID_HOST_MIGRATE = 0xffff000d;
constexpr uint32_t DPN_MSGID_INDICATE_CONNECT = 0xffff000e;
constexpr uint32_t DPN_MSGID_RECEIVE = 0xffff0011;
constexpr uint32_t DPN_MSGID_TERMINATE_SESSION = 0xffff0016;

constexpr uint32_t DPNOP_SYNC = 0x80000000;
constexpr uint32_t DPNSEND_NOLOOPBACK = 0x20;
constexpr uint32_t DPNCANCEL_CONNECT = 1, DPNCANCEL_ENUM = 2, DPNCANCEL_ALL_OPERATIONS = 0x8000;
constexpr uint32_t DPNENUM_PLAYERS = 1;
constexpr uint32_t DPNINFO_NAME = 1, DPNINFO_DATA = 2;
constexpr uint32_t DPNPLAYER_LOCAL = 2, DPNPLAYER_HOST = 4;
// Address components' types, from DPNA_DATATYPE_STRING (1) to _STRING_ANSI
// (5); binary data (4) comes out of a URL escaped.
constexpr uint32_t DPNA_DATATYPE_STRING = 1, DPNA_DATATYPE_DWORD = 2, DPNA_DATATYPE_GUID = 3,
                   DPNA_DATATYPE_STRING_ANSI = 5;

// Structure sizes the caller sets (dplay8.h).
constexpr uint32_t kAppDescSize = 0x48, kPlayerInfoSize = 0x18, kCapsSize = 0x14, kSpCapsSize = 0x24,
                   kSpInfoSize = 0x20;

using Guid = net::Guid;

Guid read_guid(uint32_t a) {
	Guid g;
	for (size_t i = 0; i < g.size(); ++i) g[i] = rd8(a + static_cast<uint32_t>(i));
	return g;
}
void write_guid(uint32_t a, const Guid& g) {
	for (size_t i = 0; i < g.size(); ++i) wr8(a + static_cast<uint32_t>(i), g[i]);
}
constexpr Guid guid(uint32_t d1, uint16_t d2, uint16_t d3, std::array<uint8_t, 8> d4) {
	return {uint8_t(d1), uint8_t(d1 >> 8), uint8_t(d1 >> 16), uint8_t(d1 >> 24), uint8_t(d2), uint8_t(d2 >> 8),
	        uint8_t(d3), uint8_t(d3 >> 8), d4[0], d4[1], d4[2], d4[3], d4[4], d4[5], d4[6], d4[7]};
}

// The classes and interfaces the exe asks for (its constants at 0x00672b98-0x00672cf8).
constexpr Guid IID_IUnknown = guid(0x00000000, 0, 0, {0xc0, 0, 0, 0, 0, 0, 0, 0x46});
constexpr Guid CLSID_DirectPlay8Peer = guid(0x286f484d, 0x375e, 0x4458, {0xa2, 0x72, 0xb1, 0x38, 0xe2, 0xf8, 0x0a, 0x6a});
constexpr Guid IID_IDirectPlay8Peer = guid(0x5102dacf, 0x241b, 0x11d3, {0xae, 0xa7, 0x00, 0x60, 0x97, 0xb0, 0x14, 0x11});
constexpr Guid CLSID_DirectPlay8Address = guid(0x934a9523, 0xa3ca, 0x4bc5, {0xad, 0xa0, 0xd6, 0xd9, 0x5d, 0x97, 0x94, 0x21});
constexpr Guid IID_IDirectPlay8Address = guid(0x83783300, 0x4063, 0x4c8a, {0x9d, 0xb3, 0x82, 0x83, 0x0a, 0x7f, 0xeb, 0x31});
constexpr Guid CLSID_DirectPlay8LobbiedApplication =
	guid(0x667955ad, 0x6b3b, 0x43ca, {0xb9, 0x49, 0xbc, 0x69, 0xb5, 0xba, 0xff, 0x7f});
constexpr Guid IID_IDirectPlay8LobbiedApplication =
	guid(0x819074a3, 0x016c, 0x11d3, {0xae, 0x14, 0x00, 0x60, 0x97, 0xb0, 0x14, 0x11});
// The one service provider: TCP/IP's.
constexpr Guid CLSID_DP8SP_TCPIP = guid(0xebfe7ba0, 0x628d, 0x11d2, {0xae, 0x0f, 0x00, 0x60, 0x97, 0xb0, 0x14, 0x11});

std::u16string read_wstr(uint32_t a) {
	std::u16string s;
	if (!a) return s;
	for (char16_t ch; (ch = static_cast<char16_t>(rd16(a))) != 0; a += 2) s.push_back(ch);
	return s;
}
uint32_t wstr_bytes(const std::u16string& s) { return static_cast<uint32_t>(2 * (s.size() + 1)); }
void write_wstr(uint32_t a, const std::u16string& s) {
	for (char16_t ch : s) wr16(a, ch), a += 2;
	wr16(a, 0);
}
std::vector<uint8_t> read_bytes(uint32_t a, uint32_t n) {
	std::vector<uint8_t> v(n);
	if (n) {
		reading(a, n);
		std::memcpy(v.data(), rc::mem() + a, n);
	}
	return v;
}
void write_bytes(uint32_t a, std::span<const uint8_t> v) {
	if (!v.empty()) std::memcpy(gw(a, v.size()), v.data(), v.size());
}

// A guest copy of `v` that the HLE frees, or 0 for none.
uint32_t guest_copy(std::span<const uint8_t> v) {
	if (v.empty()) return 0;
	const uint32_t a = galloc(static_cast<uint32_t>(v.size()), false);
	write_bytes(a, v);
	return a;
}

// ------------------------------------------------------------ COM objects

// A guest COM object: its vtable pointer, and nothing else the guest reads.
struct Object {
	uint32_t guest = 0;
	uint32_t refs = 1;
	virtual ~Object() = default;
};

std::map<uint32_t, std::unique_ptr<Object>>& objects() {
	static std::map<uint32_t, std::unique_ptr<Object>> m;
	return m;
}

template <class T> T* self(uint32_t guest) {
	const auto it = objects().find(guest);
	return it == objects().end() ? nullptr : dynamic_cast<T*>(it->second.get());
}

template <class T> T* make(uint32_t vtable, std::unique_ptr<T> object) {
	T* p = object.get();
	p->guest = galloc(8);
	wr32(p->guest, vtable);
	objects()[p->guest] = std::move(object);
	return p;
}

void destroy(uint32_t guest) {
	auto it = objects().find(guest);
	if (it == objects().end()) return;
	auto object = std::move(it->second);
	objects().erase(it);
	object.reset();
	gfree(guest);
}

uint32_t add_ref(rc::Cpu& c) {
	auto* o = self<Object>(A(0));
	return o ? ++o->refs : 0;
}
uint32_t release(rc::Cpu& c) {
	auto* o = self<Object>(A(0));
	if (!o) return 0;
	if (--o->refs) return o->refs;
	destroy(o->guest);
	return 0;
}
template <const Guid* Iid> uint32_t query_interface(rc::Cpu& c) {
	const uint32_t out = A(2);
	if (!out) return E_POINTER;
	const Guid iid = read_guid(A(1));
	if (iid != IID_IUnknown && iid != *Iid) {
		wr32(out, 0);
		return E_NOINTERFACE;
	}
	auto* o = self<Object>(A(0));
	if (!o) return E_POINTER;
	++o->refs;
	wr32(out, A(0));
	return S_OK;
}

// A slot the game's code never calls.
template <const char* Name> void unreached(rc::Cpu& c) { rc::trap(c, rd32(c.esp), Name); }

// A COM method: stdcall, `this` and `N - 1` more arguments.
template <uint32_t (*F)(rc::Cpu&), int N> inline constexpr rc::HostFn method = stdcall<F, N>;

// ---------------------------------------------------------- addresses

// The components of a TCP/IP address that the game sets and reads.
constexpr std::u16string_view kHostName = u"hostname", kPort = u"port";

struct Component {
	std::u16string name;
	uint32_t type;
	std::vector<uint8_t> data;
};

struct Address : Object {
	std::optional<Guid> sp;
	std::vector<Component> components;

	const Component* find(std::u16string_view name) const {
		for (const auto& k : components)
			if (k.name == name) return &k;
		return nullptr;
	}
	// The TCP/IP address of the platform's `at`: its host name widened, as
	// to_net narrows it, and its port.
	static Address from_net(const net::Address& at) {
		Address a;
		a.sp = CLSID_DP8SP_TCPIP;
		std::vector<uint8_t> name;
		for (char ch : at.host) name.push_back(static_cast<uint8_t>(ch)), name.push_back(0);
		name.push_back(0), name.push_back(0);
		a.components.push_back({std::u16string(kHostName), DPNA_DATATYPE_STRING, std::move(name)});
		const uint32_t port = at.port;
		a.components.push_back({std::u16string(kPort), DPNA_DATATYPE_DWORD,
		                        {uint8_t(port), uint8_t(port >> 8), uint8_t(port >> 16), uint8_t(port >> 24)}});
		return a;
	}
	// The platform's view: the host name narrowed, as the game widened it.
	net::Address to_net() const {
		net::Address a;
		if (const auto* h = find(kHostName)) {
			if (h->type == DPNA_DATATYPE_STRING)
				for (size_t i = 0; i + 1 < h->data.size(); i += 2) {
					if (!h->data[i] && !h->data[i + 1]) break;
					a.host.push_back(static_cast<char>(h->data[i]));
				}
			else if (h->type == DPNA_DATATYPE_STRING_ANSI)
				for (uint8_t ch : h->data) {
					if (!ch) break;
					a.host.push_back(static_cast<char>(ch));
				}
		}
		if (const auto* p = find(kPort); p && p->type == DPNA_DATATYPE_DWORD && p->data.size() == 4)
			a.port = static_cast<uint16_t>(p->data[0] | p->data[1] << 8);
		return a;
	}
	// A DirectPlay URL ("x-directplay:/provider=%7B...%7D;hostname=...;port=...").
	std::string url() const {
		std::string u = "x-directplay:/";
		bool first = true;
		const auto add = [&](std::string_view key, const std::string& value) {
			if (!first) u += ';';
			first = false;
			u.append(key).append("=").append(value);
		};
		const auto guid_text = [](const Guid& g) {
			char b[64];
			std::snprintf(b, sizeof b, "%%7B%02X%02X%02X%02X-%02X%02X-%02X%02X-%02X%02X-%02X%02X%02X%02X%02X%02X%%7D", g[3],
			              g[2], g[1], g[0], g[5], g[4], g[7], g[6], g[8], g[9], g[10], g[11], g[12], g[13], g[14], g[15]);
			return std::string(b);
		};
		if (sp) add("provider", guid_text(*sp));
		for (const auto& k : components) {
			std::string name;
			for (char16_t ch : k.name) name.push_back(static_cast<char>(ch));
			std::string value;
			switch (k.type) {
			case DPNA_DATATYPE_STRING:
				for (size_t i = 0; i + 1 < k.data.size() && (k.data[i] || k.data[i + 1]); i += 2)
					value.push_back(static_cast<char>(k.data[i]));
				break;
			case DPNA_DATATYPE_STRING_ANSI:
				for (uint8_t ch : k.data) {
					if (!ch) break;
					value.push_back(static_cast<char>(ch));
				}
				break;
			case DPNA_DATATYPE_DWORD:
				if (k.data.size() == 4)
					value = std::to_string(k.data[0] | k.data[1] << 8 | k.data[2] << 16 | uint32_t{k.data[3]} << 24);
				break;
			case DPNA_DATATYPE_GUID:
				if (k.data.size() == 16) {
					Guid g;
					std::copy(k.data.begin(), k.data.end(), g.begin());
					value = guid_text(g);
				}
				break;
			default:
				for (uint8_t b : k.data) {
					char h[4];
					std::snprintf(h, sizeof h, "%%%02X", b);
					value += h;
				}
			}
			add(name, value);
		}
		return u;
	}
};

constexpr char kAddressBuildW[] = "IDirectPlay8Address::BuildFromURLW";
constexpr char kAddressBuildA[] = "IDirectPlay8Address::BuildFromURLA";
constexpr char kAddressSetEqual[] = "IDirectPlay8Address::SetEqual";
constexpr char kAddressIsEqual[] = "IDirectPlay8Address::IsEqual";
constexpr char kAddressGetURLW[] = "IDirectPlay8Address::GetURLW";
constexpr char kAddressGetUserData[] = "IDirectPlay8Address::GetUserData";
constexpr char kAddressSetUserData[] = "IDirectPlay8Address::SetUserData";
constexpr char kAddressByName[] = "IDirectPlay8Address::GetComponentByName";
constexpr char kAddressByIndex[] = "IDirectPlay8Address::GetComponentByIndex";
constexpr char kAddressGetDevice[] = "IDirectPlay8Address::GetDevice";
constexpr char kAddressSetDevice[] = "IDirectPlay8Address::SetDevice";
constexpr char kAddressFromDp4[] = "IDirectPlay8Address::BuildFromDirectPlay4Address";

uint32_t address_vtable();

Address* make_address(Address copy = {}) {
	auto a = std::make_unique<Address>(std::move(copy));
	a->refs = 1;
	return make(address_vtable(), std::move(a));
}

uint32_t address_duplicate(rc::Cpu& c) {
	auto* a = self<Address>(A(0));
	if (!a) return E_POINTER;
	if (!A(1)) return E_POINTER;
	Address copy;
	copy.sp = a->sp;
	copy.components = a->components;
	wr32(A(1), make_address(std::move(copy))->guest);
	return S_OK;
}
uint32_t address_clear(rc::Cpu& c) {
	auto* a = self<Address>(A(0));
	if (!a) return E_POINTER;
	a->sp.reset();
	a->components.clear();
	return S_OK;
}
uint32_t address_get_url_a(rc::Cpu& c) {
	auto* a = self<Address>(A(0));
	const uint32_t buffer = A(1), count = A(2);
	if (!a || !count) return E_POINTER;
	const std::string u = a->url();
	const uint32_t need = static_cast<uint32_t>(u.size() + 1);
	const uint32_t room = rd32(count);
	wr32(count, need);
	if (!buffer || room < need) return DPNERR_BUFFERTOOSMALL;
	rc::write_cstr(buffer, u);
	return S_OK;
}
uint32_t address_get_sp(rc::Cpu& c) {
	auto* a = self<Address>(A(0));
	if (!a || !A(1)) return E_POINTER;
	if (!a->sp) return DPNERR_DOESNOTEXIST;
	write_guid(A(1), *a->sp);
	return S_OK;
}
uint32_t address_set_sp(rc::Cpu& c) {
	auto* a = self<Address>(A(0));
	if (!a || !A(1)) return E_POINTER;
	a->sp = read_guid(A(1));
	return S_OK;
}
uint32_t address_num_components(rc::Cpu& c) {
	auto* a = self<Address>(A(0));
	if (!a || !A(1)) return E_POINTER;
	wr32(A(1), static_cast<uint32_t>(a->components.size() + (a->sp ? 1 : 0)));
	return S_OK;
}
uint32_t address_add_component(rc::Cpu& c) {
	auto* a = self<Address>(A(0));
	const uint32_t size = A(3), type = A(4);
	if (!a || !A(1) || (size && !A(2))) return E_POINTER;
	if (type < DPNA_DATATYPE_STRING || type > DPNA_DATATYPE_STRING_ANSI) return E_INVALIDARG;
	Component k{read_wstr(A(1)), type, read_bytes(A(2), size)};
	if (k.name == u"provider" && type == DPNA_DATATYPE_GUID && size == 16) {
		Guid g;
		std::copy(k.data.begin(), k.data.end(), g.begin());
		a->sp = g;
		return S_OK;
	}
	for (auto& old : a->components)
		if (old.name == k.name) {
			old = std::move(k);
			return S_OK;
		}
	a->components.push_back(std::move(k));
	return S_OK;
}

uint32_t address_vtable() {
	static const uint32_t vt = make_vtable(
		{method<query_interface<&IID_IDirectPlay8Address>, 3>, method<add_ref, 1>, method<release, 1>,
	     unreached<kAddressBuildW>, unreached<kAddressBuildA>, method<address_duplicate, 2>,
	     unreached<kAddressSetEqual>, unreached<kAddressIsEqual>, method<address_clear, 1>, unreached<kAddressGetURLW>,
	     method<address_get_url_a, 3>, method<address_get_sp, 2>, unreached<kAddressGetUserData>,
	     method<address_set_sp, 2>, unreached<kAddressSetUserData>, method<address_num_components, 2>,
	     unreached<kAddressByName>, unreached<kAddressByIndex>, method<address_add_component, 5>,
	     unreached<kAddressGetDevice>, unreached<kAddressSetDevice>, unreached<kAddressFromDp4>},
		"IDirectPlay8Address");
	return vt;
}

// --------------------------------------------------- lobbied application

// The game asks whether a lobby launched it (0x00499d00): none did, which
// its connection handle 0 says, and the game reads no settings.
struct Lobbied : Object {};

constexpr char kLobbyRegister[] = "IDirectPlay8LobbiedApplication::RegisterProgram";
constexpr char kLobbyUnregister[] = "IDirectPlay8LobbiedApplication::UnRegisterProgram";
constexpr char kLobbySend[] = "IDirectPlay8LobbiedApplication::Send";
constexpr char kLobbyAvailable[] = "IDirectPlay8LobbiedApplication::SetAppAvailable";
constexpr char kLobbyStatus[] = "IDirectPlay8LobbiedApplication::UpdateStatus";
constexpr char kLobbyGetSettings[] = "IDirectPlay8LobbiedApplication::GetConnectionSettings";
constexpr char kLobbySetSettings[] = "IDirectPlay8LobbiedApplication::SetConnectionSettings";

uint32_t lobby_initialize(rc::Cpu& c) {
	wrnz32(A(3), 0);
	return S_OK;
}
uint32_t lobby_close(rc::Cpu&) { return S_OK; }

uint32_t lobby_vtable() {
	static const uint32_t vt = make_vtable(
		{method<query_interface<&IID_IDirectPlay8LobbiedApplication>, 3>, method<add_ref, 1>, method<release, 1>,
	     method<lobby_initialize, 5>, unreached<kLobbyRegister>, unreached<kLobbyUnregister>, unreached<kLobbySend>,
	     unreached<kLobbyAvailable>, unreached<kLobbyStatus>, method<lobby_close, 2>, unreached<kLobbyGetSettings>,
	     unreached<kLobbySetSettings>},
		"IDirectPlay8LobbiedApplication");
	return vt;
}

// ------------------------------------------------------------------ peer

uint32_t hresult(net::Result r) {
	switch (r) {
	case net::Result::ok: return S_OK;
	case net::Result::pending: return DPNSUCCESS_PENDING;
	case net::Result::not_started: return DPNERR_UNINITIALIZED;
	case net::Result::already_started: return DPNERR_ALREADYINITIALIZED;
	case net::Result::in_session: return DPNERR_ALREADYCONNECTED;
	case net::Result::no_session: return DPNERR_NOCONNECTION;
	case net::Result::not_host: return DPNERR_NOTHOST;
	case net::Result::no_player: return DPNERR_INVALIDPLAYER;
	case net::Result::no_response: return DPNERR_NORESPONSE;
	case net::Result::not_allowed: return DPNERR_NOTALLOWED;
	case net::Result::session_full: return DPNERR_SESSIONFULL;
	case net::Result::other_build:
	case net::Result::uncompared_build: return DPNERR_HOSTREJECTEDCONNECTION;
	case net::Result::cancelled: return DPNERR_USERCANCEL;
	}
	return DPNERR_NOCONNECTION;
}

// DPN_APPLICATION_DESC.
net::Description read_description(uint32_t a) {
	net::Description d;
	d.flags = rd32(a + 4);
	d.instance = read_guid(a + 8);
	d.application = read_guid(a + 0x18);
	d.max_players = rd32(a + 0x28);
	d.name = read_wstr(rd32(a + 0x30));
	d.password = read_wstr(rd32(a + 0x34));
	d.reserved = read_bytes(rd32(a + 0x38), rd32(a + 0x3c));
	d.application_reserved = read_bytes(rd32(a + 0x40), rd32(a + 0x44));
	return d;
}
uint32_t description_bytes(const net::Description& d) {
	return kAppDescSize + wstr_bytes(d.name) + (d.password.empty() ? 0 : wstr_bytes(d.password)) +
	       static_cast<uint32_t>(d.reserved.size() + d.application_reserved.size());
}
// Writes `d` at `a` with its strings and data after it (description_bytes).
void write_description(uint32_t a, const net::Description& d) {
	uint32_t at = a + kAppDescSize;
	const auto place = [&](uint32_t n) {
		const uint32_t p = at;
		at += n;
		return p;
	};
	wr32(a, kAppDescSize);
	wr32(a + 4, d.flags);
	write_guid(a + 8, d.instance);
	write_guid(a + 0x18, d.application);
	wr32(a + 0x28, d.max_players);
	wr32(a + 0x2c, d.players);
	const uint32_t name = place(wstr_bytes(d.name));
	write_wstr(name, d.name);
	wr32(a + 0x30, name);
	uint32_t password = 0;
	if (!d.password.empty()) write_wstr(password = place(wstr_bytes(d.password)), d.password);
	wr32(a + 0x34, password);
	const uint32_t reserved = d.reserved.empty() ? 0 : place(static_cast<uint32_t>(d.reserved.size()));
	write_bytes(reserved, d.reserved);
	wr32(a + 0x38, reserved);
	wr32(a + 0x3c, static_cast<uint32_t>(d.reserved.size()));
	const uint32_t app = d.application_reserved.empty() ? 0 : place(static_cast<uint32_t>(d.application_reserved.size()));
	write_bytes(app, d.application_reserved);
	wr32(a + 0x40, app);
	wr32(a + 0x44, static_cast<uint32_t>(d.application_reserved.size()));
}

// The handles of the receive buffers, which the game keeps in each received
// message's head and so in the held messages a saved game holds: counted for
// the process, as the hand-written layer counts its own (civ3/net/layer.cpp),
// so that the two layers' saves are the same.
uint32_t next_buffer = 1;

struct Peer : Object, net::Listener {
	bool initialized = false;
	uint32_t handler = 0, context = 0;
	// The players' contexts, which the handler sets when they are created.
	std::map<net::Player, uint32_t> contexts;
	uint32_t local_context = 0; // Host's, for the local player
	// The local player's information until a session takes it.
	net::PlayerInfo local;
	// Receive buffers the game keeps until ReturnBuffer, by their handles.
	std::map<uint32_t, uint32_t> buffers;
	// The asynchronous join's context and handle.
	uint32_t join_context = 0, join_handle = 0;
	uint32_t next_handle = 0x100;

	~Peer() override {
		if (initialized) net::stop();
		for (const auto& [handle, b] : buffers) gfree(b);
	}

	uint32_t handle() { return next_handle++; }

	uint32_t call(uint32_t id, uint32_t message) {
		RC_DEBUG("dplay8: message %08x for player %08x", id, rd32(message + 4));
		platform::host::rounds::guest_ran();
		return rc::guest_call(handler, {context, id, message});
	}

	void event(const net::Event& e) override {
		switch (e.kind) {
		case net::Event::Kind::player_created: {
			// DPNMSG_CREATE_PLAYER: the handler sets the player's context.
			const uint32_t m = galloc(0xc);
			const auto info = net::player_info(e.player);
			const uint32_t initial = info && info->local ? local_context : 0;
			wr32(m, 0xc);
			wr32(m + 4, e.player);
			wr32(m + 8, initial);
			call(DPN_MSGID_CREATE_PLAYER, m);
			contexts[e.player] = rd32(m + 8);
			gfree(m);
			break;
		}
		case net::Event::Kind::player_destroyed: {
			const uint32_t m = galloc(0x10);
			wr32(m, 0x10);
			wr32(m + 4, e.player);
			wr32(m + 8, contexts[e.player]);
			wr32(m + 0xc, e.reason);
			call(DPN_MSGID_DESTROY_PLAYER, m);
			contexts.erase(e.player);
			gfree(m);
			break;
		}
		case net::Event::Kind::received: {
			// DPNMSG_RECEIVE. The handler keeps the buffer (it returns
			// DPNSUCCESS_PENDING) until the game returns it.
			const uint32_t size = static_cast<uint32_t>(e.data.size());
			const uint32_t buffer = galloc(size ? size : 1, false);
			write_bytes(buffer, e.data);
			const uint32_t m = galloc(0x1c);
			wr32(m, 0x1c);
			wr32(m + 4, e.player);
			wr32(m + 8, contexts[e.player]);
			wr32(m + 0xc, buffer);
			wr32(m + 0x10, size);
			const uint32_t handle = next_buffer++;
			wr32(m + 0x14, handle);
			wr32(m + 0x18, 0);
			if (call(DPN_MSGID_RECEIVE, m) == DPNSUCCESS_PENDING) buffers[handle] = buffer;
			else gfree(buffer);
			gfree(m);
			break;
		}
		case net::Event::Kind::description_changed: {
			const uint32_t m = galloc(8);
			wr32(m, 8);
			call(DPN_MSGID_APPLICATION_DESC, m);
			gfree(m);
			break;
		}
		case net::Event::Kind::host_found: {
			// DPNMSG_ENUM_HOSTS_RESPONSE. The game keeps the sender's
			// address (it adds a reference) and copies the rest.
			Address* sender = make_address(Address::from_net(e.found.host));
			Address device_address;
			device_address.sp = CLSID_DP8SP_TCPIP;
			Address* device = make_address(std::move(device_address));
			const uint32_t desc = galloc(description_bytes(e.found.description));
			write_description(desc, e.found.description);
			const uint32_t data = guest_copy(e.data);
			const uint32_t m = galloc(0x20);
			wr32(m, 0x20);
			wr32(m + 4, sender->guest);
			wr32(m + 8, device->guest);
			wr32(m + 0xc, desc);
			wr32(m + 0x10, data);
			wr32(m + 0x14, static_cast<uint32_t>(e.data.size()));
			wr32(m + 0x18, 0);
			wr32(m + 0x1c, e.found.round_trip_ms);
			call(DPN_MSGID_ENUM_HOSTS_RESPONSE, m);
			gfree(m);
			if (data) gfree(data);
			gfree(desc);
			for (Address* a : {sender, device})
				if (!--a->refs) destroy(a->guest);
			break;
		}
		case net::Event::Kind::join_result: {
			// DPNMSG_CONNECT_COMPLETE.
			const uint32_t reply = guest_copy(e.data);
			const uint32_t m = galloc(0x1c);
			wr32(m, 0x1c);
			wr32(m + 4, join_handle);
			wr32(m + 8, join_context);
			wr32(m + 0xc, e.result == net::Result::ok ? S_OK
			                : e.result == net::Result::not_allowed ? DPNERR_HOSTREJECTEDCONNECTION
			                                                       : hresult(e.result));
			wr32(m + 0x10, reply);
			wr32(m + 0x14, static_cast<uint32_t>(e.data.size()));
			wr32(m + 0x18, e.player);
			call(DPN_MSGID_CONNECT_COMPLETE, m);
			gfree(m);
			if (reply) gfree(reply);
			break;
		}
		case net::Event::Kind::host_migrated: {
			// DPNMSG_HOST_MIGRATE: the handler records the new host, and takes
			// over the host's part where it is the local player (0x0049bbf5).
			const uint32_t m = galloc(0xc);
			wr32(m, 0xc);
			wr32(m + 4, e.player);
			wr32(m + 8, contexts[e.player]);
			call(DPN_MSGID_HOST_MIGRATE, m);
			gfree(m);
			break;
		}
		case net::Event::Kind::session_ended: {
			const uint32_t m = galloc(0x10);
			wr32(m, 0x10);
			wr32(m + 4, e.reason == net::reason_connection_lost ? DPNERR_CONNECTIONLOST : DPNERR_HOSTTERMINATEDSESSION);
			call(DPN_MSGID_TERMINATE_SESSION, m);
			gfree(m);
			break;
		}
		}
	}

	// DPNMSG_INDICATE_CONNECT and DPNMSG_ENUM_HOSTS_QUERY: the handler
	// accepts with 0 and points at its reply.
	Answer query(uint32_t id, std::span<const uint8_t> data) {
		const uint32_t in = guest_copy(data);
		const uint32_t m = galloc(0x24);
		Answer a;
		if (id == DPN_MSGID_INDICATE_CONNECT) {
			wr32(m, 0x24);
			wr32(m + 4, in);
			wr32(m + 8, static_cast<uint32_t>(data.size()));
			a.accept = call(id, m) == S_OK;
			a.reply = read_bytes(rd32(m + 0xc), rd32(m + 0xc) ? rd32(m + 0x10) : 0);
		} else {
			wr32(m, 0x24);
			wr32(m + 0xc, in);
			wr32(m + 0x10, static_cast<uint32_t>(data.size()));
			wr32(m + 0x14, 983); // TCP/IP's dwMaxEnumPayloadSize
			a.accept = call(id, m) == S_OK;
			a.reply = read_bytes(rd32(m + 0x18), rd32(m + 0x18) ? rd32(m + 0x1c) : 0);
		}
		gfree(m);
		if (in) gfree(in);
		return a;
	}
	Answer join_query(std::span<const uint8_t> data) override { return query(DPN_MSGID_INDICATE_CONNECT, data); }
	Answer find_query(std::span<const uint8_t> data) override { return query(DPN_MSGID_ENUM_HOSTS_QUERY, data); }
};

constexpr char kPeerSetAppDesc[] = "IDirectPlay8Peer::SetApplicationDesc";
constexpr char kPeerCreateGroup[] = "IDirectPlay8Peer::CreateGroup";
constexpr char kPeerDestroyGroup[] = "IDirectPlay8Peer::DestroyGroup";
constexpr char kPeerAddToGroup[] = "IDirectPlay8Peer::AddPlayerToGroup";
constexpr char kPeerRemoveFromGroup[] = "IDirectPlay8Peer::RemovePlayerFromGroup";
constexpr char kPeerSetGroupInfo[] = "IDirectPlay8Peer::SetGroupInfo";
constexpr char kPeerGetGroupInfo[] = "IDirectPlay8Peer::GetGroupInfo";
constexpr char kPeerEnumGroupMembers[] = "IDirectPlay8Peer::EnumGroupMembers";
constexpr char kPeerGetPeerAddress[] = "IDirectPlay8Peer::GetPeerAddress";
constexpr char kPeerDestroyPeer[] = "IDirectPlay8Peer::DestroyPeer";
constexpr char kPeerGetPlayerContext[] = "IDirectPlay8Peer::GetPlayerContext";
constexpr char kPeerGetGroupContext[] = "IDirectPlay8Peer::GetGroupContext";
constexpr char kPeerSetCaps[] = "IDirectPlay8Peer::SetCaps";
constexpr char kPeerSetSPCaps[] = "IDirectPlay8Peer::SetSPCaps";
constexpr char kPeerRegisterLobby[] = "IDirectPlay8Peer::RegisterLobby";
constexpr char kPeerTerminateSession[] = "IDirectPlay8Peer::TerminateSession";

#define PEER(var)                       \
	auto* var = self<Peer>(A(0));       \
	if (!var) return E_POINTER;         \
	if (!var->initialized) return DPNERR_UNINITIALIZED

uint32_t peer_initialize(rc::Cpu& c) {
	auto* p = self<Peer>(A(0));
	if (!p) return E_POINTER;
	if (p->initialized) return DPNERR_ALREADYINITIALIZED;
	if (const auto r = net::start(p); r != net::Result::ok) return hresult(r);
	p->initialized = true;
	p->context = A(1);
	p->handler = A(2);
	return S_OK;
}

// Only TCP/IP's, which a machine without a network has too.
uint32_t peer_enum_service_providers(rc::Cpu& c) {
	PEER(p);
	const uint32_t buffer = A(3), size = A(4), count = A(5);
	if (!size || !count) return E_POINTER;
	if (A(1)) return DPNERR_DOESNOTEXIST; // devices of one provider: the game asks for none
	const std::u16string name = u"DirectPlay8 TCP/IP Service Provider";
	const uint32_t need = kSpInfoSize + wstr_bytes(name);
	const uint32_t room = rd32(size);
	wr32(size, need);
	wr32(count, 1);
	if (!buffer || room < need) return DPNERR_BUFFERTOOSMALL;
	wr32(buffer, 0);
	write_guid(buffer + 4, CLSID_DP8SP_TCPIP);
	wr32(buffer + 0x14, buffer + kSpInfoSize);
	wr32(buffer + 0x18, 0);
	wr32(buffer + 0x1c, 0);
	write_wstr(buffer + kSpInfoSize, name);
	return S_OK;
}

// By kind (the game's handle is always 0): DPNCANCEL_CONNECT, _ENUM, and
// _ALL_OPERATIONS. Sends are never pending.
uint32_t peer_cancel_async(rc::Cpu& c) {
	PEER(p);
	const uint32_t flags = A(2);
	if (flags & (DPNCANCEL_CONNECT | DPNCANCEL_ALL_OPERATIONS)) net::stop_joining();
	if (flags & (DPNCANCEL_ENUM | DPNCANCEL_ALL_OPERATIONS)) net::stop_finding();
	return S_OK;
}

uint32_t peer_connect(rc::Cpu& c) {
	PEER(p);
	const auto* host = self<Address>(A(2));
	const uint32_t flags = A(11);
	const auto data = read_bytes(A(6), A(7));
	p->join_context = A(9);
	p->join_handle = flags & DPNOP_SYNC ? 0 : p->handle();
	if (!(flags & DPNOP_SYNC)) wrnz32(A(10), p->join_handle);
	return hresult(net::join(host ? host->to_net() : net::Address{}, p->local, data, flags & DPNOP_SYNC));
}

uint32_t peer_send_to(rc::Cpu& c) {
	PEER(p);
	const uint32_t to = A(1), descs = A(2), n = A(3), flags = A(7);
	std::vector<uint8_t> data;
	for (uint32_t i = 0; i < n; ++i) {
		const auto part = read_bytes(rd32(descs + 8 * i + 4), rd32(descs + 8 * i));
		data.insert(data.end(), part.begin(), part.end());
	}
	RC_DEBUG("dplay8: SendTo(%08x, %u bytes, flags %08x)", to, static_cast<uint32_t>(data.size()), flags);
	const auto r = net::send(to, data, !(flags & DPNSEND_NOLOOPBACK));
	if (r != net::Result::ok) return hresult(r);
	if (flags & DPNOP_SYNC) return S_OK;
	wrnz32(A(6), p->handle());
	return DPNSUCCESS_PENDING;
}

// Only when the game logs (0x0049b290): nothing is ever waiting.
uint32_t peer_get_send_queue_info(rc::Cpu& c) {
	PEER(p);
	wrnz32(A(2), 0);
	wrnz32(A(3), 0);
	return S_OK;
}

uint32_t peer_host(rc::Cpu& c) {
	PEER(p);
	if (!A(1)) return E_POINTER;
	p->local_context = A(6);
	return hresult(net::host(read_description(A(1)), p->local));
}

uint32_t peer_get_application_desc(rc::Cpu& c) {
	PEER(p);
	const uint32_t buffer = A(1), size = A(2);
	if (!size) return E_POINTER;
	const auto d = net::description();
	if (!d) return DPNERR_NOCONNECTION;
	const uint32_t need = description_bytes(*d);
	const uint32_t room = rd32(size);
	wr32(size, need);
	if (!buffer || room < need) return DPNERR_BUFFERTOOSMALL;
	if (rd32(buffer) != kAppDescSize) return E_INVALIDARG;
	write_description(buffer, *d);
	return S_OK;
}

uint32_t peer_enum_players(rc::Cpu& c) {
	PEER(p);
	const uint32_t ids = A(1), count = A(2), flags = A(3);
	if (!count) return E_POINTER;
	if (!net::description()) return DPNERR_NOCONNECTION;
	const auto players = flags & DPNENUM_PLAYERS ? net::players() : std::vector<net::Player>{};
	const uint32_t n = static_cast<uint32_t>(players.size());
	const uint32_t room = rd32(count);
	wr32(count, n);
	if (room < n || (n && !ids)) return DPNERR_BUFFERTOOSMALL;
	for (uint32_t i = 0; i < n; ++i) wr32(ids + 4 * i, players[i]);
	return S_OK;
}

// DPN_PLAYER_INFO.
uint32_t peer_set_peer_info(rc::Cpu& c) {
	PEER(p);
	const uint32_t info = A(1), flags = A(4);
	if (!info) return E_POINTER;
	const uint32_t which = rd32(info + 4);
	if (which & DPNINFO_NAME) p->local.name = read_wstr(rd32(info + 8));
	if (which & DPNINFO_DATA) p->local.data = read_bytes(rd32(info + 0xc), rd32(info + 0x10));
	if (const auto r = net::set_local_info(p->local); r != net::Result::ok) return hresult(r);
	if (flags & DPNOP_SYNC) return S_OK;
	wrnz32(A(3), p->handle());
	return DPNSUCCESS_PENDING;
}

uint32_t peer_get_peer_info(rc::Cpu& c) {
	PEER(p);
	const uint32_t buffer = A(2), size = A(3);
	if (!size) return E_POINTER;
	const auto info = net::player_info(A(1));
	if (!info) return DPNERR_INVALIDPLAYER;
	const uint32_t need = kPlayerInfoSize + wstr_bytes(info->name) + static_cast<uint32_t>(info->data.size());
	const uint32_t room = rd32(size);
	wr32(size, need);
	if (!buffer || room < need) return DPNERR_BUFFERTOOSMALL;
	if (rd32(buffer) != kPlayerInfoSize) return E_INVALIDARG;
	const uint32_t name = buffer + kPlayerInfoSize, data = name + wstr_bytes(info->name);
	wr32(buffer + 4, DPNINFO_NAME | DPNINFO_DATA);
	write_wstr(name, info->name);
	wr32(buffer + 8, name);
	write_bytes(data, info->data);
	wr32(buffer + 0xc, info->data.empty() ? 0 : data);
	wr32(buffer + 0x10, static_cast<uint32_t>(info->data.size()));
	wr32(buffer + 0x14, (info->local ? DPNPLAYER_LOCAL : 0) | (info->host ? DPNPLAYER_HOST : 0));
	return S_OK;
}

uint32_t peer_get_local_host_addresses(rc::Cpu& c) {
	PEER(p);
	const uint32_t out = A(1), count = A(2);
	if (!count) return E_POINTER;
	if (!net::description()) return DPNERR_NOTHOST;
	const auto addresses = net::host_addresses();
	const uint32_t n = static_cast<uint32_t>(addresses.size());
	const uint32_t room = rd32(count);
	wr32(count, n);
	if (room < n || (n && !out)) return DPNERR_BUFFERTOOSMALL;
	for (uint32_t i = 0; i < n; ++i) wr32(out + 4 * i, make_address(Address::from_net(addresses[i]))->guest);
	return S_OK;
}

// The session's players are destroyed before Close returns, and the peer
// can be initialised again.
uint32_t peer_close(rc::Cpu& c) {
	PEER(p);
	net::leave();
	net::stop();
	p->initialized = false;
	p->contexts.clear();
	return S_OK;
}

uint32_t peer_enum_hosts(rc::Cpu& c) {
	PEER(p);
	const uint32_t desc = A(1), flags = A(11);
	const auto* at = self<Address>(A(2));
	const auto r = net::find_hosts(desc ? read_guid(desc + 0x18) : Guid{},
	                               at ? std::optional(at->to_net()) : std::nullopt, read_bytes(A(4), A(5)));
	if (r != net::Result::pending) return hresult(r);
	// A synchronous search returns when its time is up, its hosts reported.
	if (flags & DPNOP_SYNC) return S_OK;
	wrnz32(A(10), p->handle());
	return DPNSUCCESS_PENDING;
}

uint32_t peer_return_buffer(rc::Cpu& c) {
	PEER(p);
	const auto it = p->buffers.find(A(1));
	if (it == p->buffers.end()) return DPNERR_INVALIDHANDLE;
	gfree(it->second);
	p->buffers.erase(it);
	return S_OK;
}

// DPN_CAPS with DirectPlay's defaults; the game only logs them (0x00499d00).
uint32_t peer_get_caps(rc::Cpu& c) {
	PEER(p);
	const uint32_t caps = A(1);
	if (!caps) return E_POINTER;
	if (rd32(caps) != kCapsSize) return E_INVALIDARG;
	wr32(caps + 4, 0);
	wr32(caps + 8, 200);    // dwConnectTimeout
	wr32(caps + 0xc, 14);   // dwConnectRetries
	wr32(caps + 0x10, 60000); // dwTimeoutUntilKeepAlive
	return S_OK;
}

// DPN_SP_CAPS with TCP/IP's defaults. The game logs them and keeps a found
// host for three of its enumeration intervals (0x0049b4e0, 0x0049ae60).
uint32_t peer_get_sp_caps(rc::Cpu& c) {
	PEER(p);
	const uint32_t caps = A(2);
	if (!A(1) || !caps) return E_POINTER;
	if (read_guid(A(1)) != CLSID_DP8SP_TCPIP) return DPNERR_DOESNOTEXIST;
	if (rd32(caps) != kSpCapsSize) return E_INVALIDARG;
	wr32(caps + 4, 7);        // dwFlags: DPNSPCAPS_SUPPORTSDPNSRV, _SUPPORTSBROADCAST, _SUPPORTSALLADAPTERS
	wr32(caps + 8, 3);        // dwNumThreads
	wr32(caps + 0xc, 5);      // dwDefaultEnumCount
	wr32(caps + 0x10, 1500);  // dwDefaultEnumRetryInterval
	wr32(caps + 0x14, 1500);  // dwDefaultEnumTimeout
	wr32(caps + 0x18, 983);   // dwMaxEnumPayloadSize
	wr32(caps + 0x1c, 1);     // dwBuffersPerThread
	wr32(caps + 0x20, 8192);  // dwSystemBufferSize
	return S_OK;
}

// Only when the game logs (0x0049a0e0): DPN_CONNECTION_INFO's statistics,
// none of which a local session has.
uint32_t peer_get_connection_info(rc::Cpu& c) {
	PEER(p);
	const uint32_t info = A(2);
	if (!info) return E_POINTER;
	if (!net::player_info(A(1))) return DPNERR_INVALIDPLAYER;
	const uint32_t size = rd32(info);
	for (uint32_t at = 4; at + 4 <= size; at += 4) wr32(info + at, 0);
	return S_OK;
}

uint32_t peer_vtable() {
	static const uint32_t vt = make_vtable(
		{method<query_interface<&IID_IDirectPlay8Peer>, 3>, method<add_ref, 1>, method<release, 1>,
	     method<peer_initialize, 4>, method<peer_enum_service_providers, 7>, method<peer_cancel_async, 3>,
	     method<peer_connect, 12>, method<peer_send_to, 8>, method<peer_get_send_queue_info, 5>,
	     method<peer_host, 8>, method<peer_get_application_desc, 4>, unreached<kPeerSetAppDesc>,
	     unreached<kPeerCreateGroup>, unreached<kPeerDestroyGroup>, unreached<kPeerAddToGroup>,
	     unreached<kPeerRemoveFromGroup>, unreached<kPeerSetGroupInfo>, unreached<kPeerGetGroupInfo>,
	     method<peer_enum_players, 4>, unreached<kPeerEnumGroupMembers>, method<peer_set_peer_info, 5>,
	     method<peer_get_peer_info, 5>, unreached<kPeerGetPeerAddress>, method<peer_get_local_host_addresses, 4>,
	     method<peer_close, 2>, method<peer_enum_hosts, 12>, unreached<kPeerDestroyPeer>,
	     method<peer_return_buffer, 3>, unreached<kPeerGetPlayerContext>, unreached<kPeerGetGroupContext>,
	     method<peer_get_caps, 3>, unreached<kPeerSetCaps>, unreached<kPeerSetSPCaps>, method<peer_get_sp_caps, 4>,
	     method<peer_get_connection_info, 4>, unreached<kPeerRegisterLobby>, unreached<kPeerTerminateSession>},
		"IDirectPlay8Peer");
	return vt;
}

} // namespace

// ----------------------------------------------------------------- OLE32

HLE_API("ole32", CoCreateInstance, 5) {
	const uint32_t out = A(4);
	if (!out) return E_POINTER;
	wr32(out, 0);
	if (A(1)) return CLASS_E_NOAGGREGATION;
	const Guid clsid = read_guid(A(0)), iid = read_guid(A(3));
	const auto wants = [&](const Guid& own) { return iid == own || iid == IID_IUnknown; };
	uint32_t object = 0;
	if (clsid == CLSID_DirectPlay8Peer) {
		if (!wants(IID_IDirectPlay8Peer)) return E_NOINTERFACE;
		object = make(peer_vtable(), std::make_unique<Peer>())->guest;
	} else if (clsid == CLSID_DirectPlay8Address) {
		if (!wants(IID_IDirectPlay8Address)) return E_NOINTERFACE;
		object = make_address()->guest;
	} else if (clsid == CLSID_DirectPlay8LobbiedApplication) {
		if (!wants(IID_IDirectPlay8LobbiedApplication)) return E_NOINTERFACE;
		object = make(lobby_vtable(), std::make_unique<Lobbied>())->guest;
	} else {
		return REGDB_E_CLASSNOTREG;
	}
	wr32(out, object);
	return S_OK;
}

} // namespace hle
