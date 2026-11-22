// The network session's backend (platform/net.h, platform/src/net_node.h):
// the game's side of a node, and its transport over ENet.

#include "net_node.h"
#include "net_wire.h"

#include "net_identity.h"
#include "platform/clock.h"
#include "platform/host/config.h"
#include "platform/host/rounds.h"
#include "rc/log.h"
#include "rc/runtime.h"

#include <SDL3/SDL.h>

#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#endif
#include <enet/enet.h>
#ifndef _WIN32
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#endif

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <random>
#include <set>
#include <thread>

namespace platform::net {

namespace {

// DirectPlay's connect gives up when its default dwConnectRetries (14) retries,
// dwConnectTimeout (200 ms) apart, go unanswered: the join's failure comes as
// late, which the game's join (0x0047afa0, which tries again on each failure
// until its own dialog's time is up) was written for.
constexpr uint64_t kJoinTimeoutUs = 15 * 200'000;
// TCP/IP's dwDefaultEnumRetryInterval, which the game's EnumHosts asks for
// (0x0049a6e0 passes 0) and by which it ages the hosts it found (0x0049b4e0).
constexpr uint64_t kEnumIntervalUs = 1'500'000;
// The ports a host may listen on, from the base, and that a search on the
// local network asks at: DirectPlay's hosts took the first free one from
// 2302, and the game's Direct IP join asks at 2302 and 2303 in turn
// (0x0049af20, 0x0049af60).
constexpr uint16_t kPorts = 16;
// ENet's peers of a host: the game's 8 players, joiners being refused and
// the members that rejoin a new host.
constexpr size_t kPeers = 32;
// A search's datagrams in deterministic mode are sent again this often until
// their receiver's transport says it has them, and given up after the last.
constexpr uint32_t kResendMs = 100, kGiveUpMs = 5000;
// How long leaving waits for the others' transports to have its goodbye.
constexpr uint32_t kLeaveMs = 3000;
// How long a new host waits for the members to come back to it.
constexpr uint32_t kRejoinMs = 15000;

constexpr const char* kUncomparedAdvice =
	"\nTo play anyway, both players set AllowUncomparedBuilds=1 in the [Network] section of civ3remaster.ini. If "
	"the builds differ, the game can go out of step between the two machines.";

uint32_t now_ms() {
	using namespace std::chrono;
	return static_cast<uint32_t>(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
}

bool enet_ready() {
	static const bool ok = [] {
		if (enet_initialize() != 0) {
			RC_WARN("net: ENet could not start: no network play");
			return false;
		}
		std::atexit(enet_deinitialize);
		return true;
	}();
	return ok;
}

std::string ip_of(const ENetAddress& a) {
	char b[64] = {};
	if (enet_address_get_host_ip(&a, b, sizeof b) != 0) return {};
	return b;
}

ENetAddress loopback(uint16_t port) {
	ENetAddress a{};
	enet_address_set_host_ip(&a, "127.0.0.1");
	a.port = port;
	return a;
}

// The broadcast addresses of this machine's networks, and its own, which a
// search on the local network asks at.
std::vector<ENetAddress> search_addresses() {
	std::vector<ENetAddress> out;
	ENetAddress any{};
	any.host = ENET_HOST_BROADCAST;
	out.push_back(any);
	out.push_back(loopback(0));
#ifndef _WIN32
	ifaddrs* list = nullptr;
	if (getifaddrs(&list) == 0) {
		for (ifaddrs* i = list; i; i = i->ifa_next) {
			if (!i->ifa_addr || i->ifa_addr->sa_family != AF_INET || !(i->ifa_flags & IFF_BROADCAST) ||
			    !i->ifa_broadaddr)
				continue;
			ENetAddress a{};
			a.host = reinterpret_cast<const sockaddr_in*>(i->ifa_broadaddr)->sin_addr.s_addr;
			if (std::none_of(out.begin(), out.end(), [&](const ENetAddress& o) { return o.host == a.host; }))
				out.push_back(a);
		}
		freeifaddrs(list);
	}
#endif
	return out;
}

std::vector<std::string> own_addresses() {
	std::vector<std::string> out;
#ifndef _WIN32
	ifaddrs* list = nullptr;
	if (getifaddrs(&list) == 0) {
		for (ifaddrs* i = list; i; i = i->ifa_next) {
			if (!i->ifa_addr || i->ifa_addr->sa_family != AF_INET || !(i->ifa_flags & IFF_UP) ||
			    (i->ifa_flags & IFF_LOOPBACK))
				continue;
			ENetAddress a{};
			a.host = reinterpret_cast<const sockaddr_in*>(i->ifa_addr)->sin_addr.s_addr;
			out.push_back(ip_of(a));
		}
		freeifaddrs(list);
	}
#else
	char name[256] = {};
	ENetAddress a{};
	if (gethostname(name, sizeof name) == 0 && enet_address_set_host(&a, name) == 0) out.push_back(ip_of(a));
#endif
	if (out.empty()) out.push_back("127.0.0.1");
	return out;
}

// A deterministic session's instance comes out the same on every run.
Guid make_instance() {
	static std::mt19937 rng{platform::clock::deterministic() ? 0x4e455438u : std::random_device{}()};
	Guid g;
	for (size_t i = 0; i < g.size(); i += 4) {
		const uint32_t r = rng();
		for (size_t k = 0; k < 4; ++k) g[i + k] = static_cast<uint8_t>(r >> (8 * k));
	}
	g[7] = static_cast<uint8_t>((g[7] & 0x0f) | 0x40); // version 4, as CoCreateGuid's
	g[8] = static_cast<uint8_t>((g[8] & 0x3f) | 0x80);
	return g;
}

// ENet's buffer: its fields' order is the host's own (unix.h, win32.h).
ENetBuffer buffer(const std::vector<uint8_t>& d) {
	ENetBuffer b;
	b.data = const_cast<uint8_t*>(d.data());
	b.dataLength = d.size();
	return b;
}

std::vector<uint8_t> datagram(wire::Datagram kind, const std::vector<uint8_t>& body) {
	std::vector<uint8_t> d(wire::kMagic, wire::kMagic + 4);
	d.push_back(static_cast<uint8_t>(kind));
	d.insert(d.end(), body.begin(), body.end());
	return d;
}

} // namespace

// ------------------------------------------------------------ the transport

struct Transport {
	// A link to another machine.
	struct Link {
		uint32_t id = 0;
		ENetPeer* peer = nullptr;
		enum class State { connecting, open, closing } state = State::connecting;
		std::vector<std::vector<uint8_t>> queued; // until it opens
		Player player = 0;    // the member it carries: the host on a member's link
		bool to_host = false; // this machine's link to its host
		bool bye = false;     // the other side said it leaves
		bool accepted = false;
		bool joining = false; // a join's link, until welcome or refuse
		bool asked = false;   // the host's: its join went to the game, which is yet to answer
		bool rejoin_asked = false;
		bool rejoining = false;
	};
	// A flush: the links whose transports are yet to answer its token, and
	// who asked (this machine's game, or a member whose flush the host passes on).
	struct Wait {
		std::set<uint32_t> links;
		bool local = false;
		uint32_t origin = 0, origin_token = 0;
	};
	struct Resend {
		ENetAddress to;
		std::vector<uint8_t> bytes;
		uint32_t next_ms, give_up_ms;
	};
	enum class Mode { idle, hosting, joining, member };

	Node& node;
	const NodeOptions& opt;
	std::thread thread;
	std::mutex lock;
	std::condition_variable changed;
	std::deque<std::function<void()>> commands;
	bool quit = false;
	ENetSocket waker = ENET_SOCKET_NULL;

	// What the game's side reads: the port, the flushes done (under `lock`)
	// and the counts that its waits wait for.
	std::atomic<uint16_t> port{0};
	std::set<uint32_t> finished;
	std::atomic<uint32_t> members_known{0}, closing{0};

	// The transport's thread's alone.
	ENetHost* host = nullptr;
	std::map<uint32_t, std::unique_ptr<Link>> links;
	uint32_t next_link = 1;
	Mode mode = Mode::idle;
	Player self = 0, host_id = 0;
	bool migrate = false;
	std::vector<Arrival::Member> roster; // the session's members as this transport knows them
	std::map<Player, uint32_t> routes;   // the host's: member to link
	uint32_t host_link = 0;
	std::map<Player, uint32_t> awaiting; // a new host's: members to come back, by deadline
	std::map<Player, std::vector<std::vector<uint8_t>>> held; // for them meanwhile
	std::vector<std::vector<uint8_t>> pending_up; // a member's sends while it has no host
	std::vector<std::pair<uint32_t, Player>> early; // rejoins that came before this machine knew it hosts
	std::map<uint32_t, Wait> waits;
	uint32_t next_token = 1;
	std::map<uint64_t, Resend> resends; // by nonce and kind
	bool finding = false;

	Transport(Node& n, const NodeOptions& o) : node(n), opt(o) {
		waker = enet_socket_create(ENET_SOCKET_TYPE_DATAGRAM);
		thread = std::thread([this] { run(); });
	}

	~Transport() {
		{
			std::lock_guard lk(lock);
			quit = true;
		}
		wake();
		thread.join();
		if (waker != ENET_SOCKET_NULL) enet_socket_destroy(waker);
	}

	void wake() {
		const uint16_t p = port;
		if (waker == ENET_SOCKET_NULL || !p) {
			changed.notify_all();
			return;
		}
		const auto d = datagram(wire::Datagram::wake, {});
		ENetBuffer b = buffer(d);
		const ENetAddress to = loopback(p);
		enet_socket_send(waker, &to, &b, 1);
		changed.notify_all();
	}

	// The shadow check's copy (rc::in_shadow_copy) has no transport's thread,
	// and reaches no other machine.
	void post(std::function<void()> fn) {
		if (rc::in_shadow_copy()) return;
		{
			std::lock_guard lk(lock);
			commands.push_back(std::move(fn));
		}
		wake();
	}

	// Runs `fn` on the transport's thread and waits for it.
	template <class F> auto call(F fn) -> decltype(fn()) {
		using R = decltype(fn());
		if (rc::in_shadow_copy()) return R{};
		std::optional<R> result;
		post([&] {
			R r = fn();
			std::lock_guard lk(lock);
			result = std::move(r);
			changed.notify_all();
		});
		std::unique_lock lk(lock);
		changed.wait(lk, [&] { return result.has_value(); });
		return std::move(*result);
	}

	// Waits on the game's side until `done`, which the transport's thread
	// makes true under `lock`, or `ms` pass.
	template <class F> bool await(F done, uint32_t ms) {
		const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(ms);
		std::unique_lock lk(lock);
		while (!done()) {
			if (std::chrono::steady_clock::now() >= until) return false;
			// The counts change without a notification: look again soon.
			changed.wait_for(lk, std::chrono::milliseconds(2));
		}
		return true;
	}

	void hand(Arrival a) { node.arrived(std::move(a)); }

	// ------------------------------------------------- the thread

	static thread_local Transport* current;

	void run() {
		current = this;
		for (;;) {
			std::deque<std::function<void()>> todo;
			{
				std::lock_guard lk(lock);
				if (quit) break;
				todo.swap(commands);
			}
			for (auto& fn : todo) fn();
			if (host) {
				ENetEvent ev;
				for (int n = 0; n < 1024 && enet_host_service(host, &ev, 0) > 0; ++n) on_event(ev);
				enet_host_flush(host);
			}
			tick();
			closing = static_cast<uint32_t>(std::count_if(links.begin(), links.end(), [](const auto& l) {
				return l.second->state == Link::State::closing;
			}));
			if (host) {
				enet_uint32 cond = ENET_SOCKET_WAIT_RECEIVE | ENET_SOCKET_WAIT_INTERRUPT;
				enet_socket_wait(host->socket, &cond, 10);
			} else {
				std::unique_lock lk(lock);
				changed.wait_for(lk, std::chrono::milliseconds(10), [&] { return quit || !commands.empty(); });
			}
		}
		close_host();
	}

	static int intercept_cb(ENetHost* h, ENetEvent*) {
		return current ? current->intercept(h) : 0;
	}

	bool open_host(uint16_t want_base, bool any_port) {
		if (!enet_ready()) return false;
		close_host();
		for (uint16_t k = 0; k < (any_port ? 1 : kPorts); ++k) {
			ENetAddress a{};
			a.host = ENET_HOST_ANY;
			a.port = any_port ? 0 : static_cast<uint16_t>(want_base + k);
			host = enet_host_create(&a, kPeers, 1, 0, 0);
			if (host) break;
		}
		if (!host) {
			RC_WARN("net%s: no port to listen on from %u", tag().c_str(), want_base);
			return false;
		}
		host->intercept = intercept_cb;
		// The default 32 MiB each would leave the game's largest messages
		// less room than its ceiling (net_wire.h).
		host->maximumPacketSize = wire::kMaxPacket;
		host->maximumWaitingData = wire::kMaxPacket;
		port = host->address.port;
		return true;
	}

	void close_host() {
		for (auto& [id, l] : links) l->peer->data = nullptr;
		links.clear();
		if (host) enet_host_destroy(host);
		host = nullptr;
		port = 0;
	}

	std::string tag() const { return opt.name.empty() ? "" : " (" + opt.name + ")"; }

	void timeouts(ENetPeer* p) {
		if (opt.timeout_ms) enet_peer_timeout(p, 0, opt.timeout_ms, opt.timeout_ms);
	}

	Link* link(uint32_t id) {
		const auto it = links.find(id);
		return it == links.end() ? nullptr : it->second.get();
	}

	void send(Link* l, const std::vector<uint8_t>& bytes) {
		if (!l || l->state == Link::State::closing) return;
		if (l->state == Link::State::connecting) {
			l->queued.push_back(bytes);
			return;
		}
		ENetPacket* p = enet_packet_create(bytes.data(), bytes.size(), ENET_PACKET_FLAG_RELIABLE);
		if (enet_peer_send(l->peer, 0, p) != 0) enet_packet_destroy(p);
	}

	void send_to(Player id, const std::vector<uint8_t>& bytes) {
		if (awaiting.count(id)) {
			held[id].push_back(bytes);
			return;
		}
		const auto r = routes.find(id);
		if (r != routes.end()) send(link(r->second), bytes);
	}

	void to_members(const std::vector<uint8_t>& bytes, Player except) {
		for (const auto& [id, l] : routes)
			if (id != except) send(link(l), bytes);
		for (auto& [id, h] : held)
			if (id != except) h.push_back(bytes);
	}

	Link* connect(const Address& at) {
		if (!host) return nullptr;
		ENetAddress a{};
		if (enet_address_set_host(&a, at.host.empty() ? "127.0.0.1" : at.host.c_str()) != 0) return nullptr;
		a.port = at.port;
		ENetPeer* p = enet_host_connect(host, &a, 1, 0);
		if (!p) return nullptr;
		timeouts(p);
		auto l = std::make_unique<Link>();
		l->id = next_link++;
		l->peer = p;
		p->data = l.get();
		Link* raw = l.get();
		links[raw->id] = std::move(l);
		return raw;
	}

	void drop(Link* l, bool now) {
		if (!l) return;
		if (l->state == Link::State::open && !now) {
			l->state = Link::State::closing;
			enet_peer_disconnect_later(l->peer, 0);
			return;
		}
		l->peer->data = nullptr;
		enet_peer_reset(l->peer);
		forget(l);
	}

	// A link that is gone: what waited on it waits no more.
	void forget(Link* l) {
		for (auto& [t, w] : waits) w.links.erase(l->id);
		links.erase(l->id);
	}

	// ----------------------------------------------------- events

	void on_event(ENetEvent& ev) {
		Link* l = static_cast<Link*>(ev.peer->data);
		switch (ev.type) {
		case ENET_EVENT_TYPE_CONNECT:
			if (!l) {
				// Another machine's link to this one.
				auto nl = std::make_unique<Link>();
				nl->id = next_link++;
				nl->peer = ev.peer;
				nl->state = Link::State::open;
				ev.peer->data = nl.get();
				timeouts(ev.peer);
				links[nl->id] = std::move(nl);
				break;
			}
			l->state = Link::State::open;
			for (auto& q : l->queued) send(l, q);
			l->queued.clear();
			break;
		case ENET_EVENT_TYPE_RECEIVE:
			if (l) packet(l, {ev.packet->data, ev.packet->dataLength});
			enet_packet_destroy(ev.packet);
			break;
		case ENET_EVENT_TYPE_DISCONNECT:
			ev.peer->data = nullptr;
			if (l) {
				const bool bye = l->bye || l->state == Link::State::closing;
				gone(l, bye);
				forget(l);
			}
			break;
		default: break;
		}
	}

	// A link that went: a member's departure, its host's, or a join's end.
	void gone(Link* l, bool bye) {
		const uint32_t reason = bye ? reason_normal : reason_connection_lost;
		if (l->joining) {
			l->joining = false;
			if (mode == Mode::joining) {
				mode = Mode::idle;
				Arrival a{Arrival::Kind::join_failed};
				a.result = Result::no_response;
				hand(std::move(a));
			}
			return;
		}
		if (mode == Mode::hosting && l->accepted && l->player) {
			departed(l->player, reason);
			return;
		}
		if (mode == Mode::member && l->id == host_link) {
			host_link = 0;
			lost_host(l->player, reason);
		}
	}

	// The host's: a member left or was lost. The others hear of it from here,
	// after everything it sent, and this machine's game when it next takes.
	void departed(Player id, uint32_t reason) {
		routes.erase(id);
		awaiting.erase(id);
		held.erase(id);
		std::erase_if(roster, [&](const Arrival::Member& m) { return m.id == id; });
		members_known = static_cast<uint32_t>(roster.size());
		to_members(wire::Writer{}.u8(uint8_t(wire::Kind::left)).u32(id).u32(reason).b, 0);
		Arrival a{Arrival::Kind::left};
		a.player = id;
		a.reason = reason;
		hand(std::move(a));
	}

	// A member's: its host left. Where the session migrates, every member
	// picks the member that joined first of those left, and the others go to
	// it; otherwise the session ends.
	void lost_host(Player old, uint32_t reason) {
		std::erase_if(roster, [&](const Arrival::Member& m) { return m.id == old; });
		members_known = static_cast<uint32_t>(roster.size());
		if (!migrate || roster.empty()) {
			mode = Mode::idle;
			roster.clear();
			members_known = 0;
			Arrival a{Arrival::Kind::ended};
			a.reason = reason == reason_normal ? reason_session_terminated : reason_connection_lost;
			hand(std::move(a));
			return;
		}
		Arrival left{Arrival::Kind::left};
		left.player = old;
		left.reason = reason;
		hand(std::move(left));
		const Arrival::Member next = roster.front();
		host_id = next.id;
		Arrival m{Arrival::Kind::migrated};
		m.player = next.id;
		hand(std::move(m));
		if (next.id == self) {
			mode = Mode::hosting;
			routes.clear();
			for (const auto& r : roster)
				if (r.id != self) awaiting[r.id] = now_ms() + kRejoinMs;
			RC_INFO("net%s: the host left; this machine hosts now", tag().c_str());
			// What this member sent while it had no host is for the others.
			for (auto& p : pending_up) relay_up(self, p);
			pending_up.clear();
			for (auto [lid, id] : early) rejoined(link(lid), id);
			early.clear();
			return;
		}
		Address at = next.address;
		Link* nl = connect(at);
		if (!nl) {
			lost_host(next.id, reason_connection_lost);
			return;
		}
		nl->to_host = true;
		nl->rejoining = true;
		nl->player = next.id;
		host_link = nl->id;
		send(nl, wire::Writer{}.u8(uint8_t(wire::Kind::rejoin)).u32(self).b);
		for (auto& p : pending_up) send(nl, p);
		pending_up.clear();
		RC_INFO("net%s: the host left; going to the new host at %s:%u", tag().c_str(), at.host.c_str(), at.port);
	}

	void rejoined(Link* l, Player id) {
		if (!l || mode != Mode::hosting || !awaiting.count(id)) return;
		awaiting.erase(id);
		l->accepted = true;
		l->player = id;
		routes[id] = l->id;
		for (auto& h : held[id]) send(l, h);
		held.erase(id);
	}

	// The host's: what a member (or the host itself, `from`) sent with kind send.
	void relay_up(Player from, const std::vector<uint8_t>& bytes) {
		wire::Reader r(bytes);
		r.u8();
		const Player to = r.u32();
		const auto payload = r.bytes();
		if (!r.done()) return;
		const auto out = wire::Writer{}.u8(uint8_t(wire::Kind::deliver)).u32(from).bytes(payload).b;
		if (to == everyone) {
			to_members(out, from);
		} else if (to != self) {
			send_to(to, out);
		}
		if (from != self && (to == everyone || to == self)) {
			Arrival a{Arrival::Kind::received};
			a.player = from;
			a.data = payload;
			hand(std::move(a));
		}
	}

	bool known(Player id) const {
		return std::any_of(roster.begin(), roster.end(), [&](const Arrival::Member& m) { return m.id == id; });
	}

	// What a welcome says of the session, as a member's transport must have
	// it: this machine and its host distinct members, and no id twice or 0.
	static bool sound(const Arrival& a) {
		std::set<Player> ids;
		for (const auto& m : a.members)
			if (!m.id || !ids.insert(m.id).second) return false;
		return a.you && a.host && a.you != a.host && ids.count(a.you) && ids.count(a.host);
	}

	// What another machine sends on a link: anything at all, from any machine
	// that reaches this one's port. A packet that is malformed, or of a kind
	// that this machine's state or the link does not expect, is dropped.
	void packet(Link* l, std::span<const uint8_t> bytes) {
		wire::Reader r(bytes);
		const auto kind = static_cast<wire::Kind>(r.u8());
		if (!r.ok) return;
		// What only a member's host tells it.
		const bool from_host = mode == Mode::member && l->id == host_link && !l->joining;
		switch (kind) {
		case wire::Kind::join: {
			Arrival a{Arrival::Kind::join_request};
			// The identity first, which every version of the protocol reads.
			a.identity = r.identity();
			if (!r.ok || l->accepted || l->asked) return;
			// The host's transport refuses another build at once: what the two
			// would play would not be the same game. Two builds without the
			// inputs key may be different ones, which only both players'
			// leave lets play.
			const bool both_allow = r.u8() != 0 && opt.allow_uncompared;
			const Result why = a.identity != opt.identity                       ? Result::other_build
			                   : !a.identity.comparable() && !(r.ok && both_allow) ? Result::uncompared_build
			                                                                        : Result::ok;
			if (why != Result::ok) {
				send(l, wire::Writer{}
				            .u8(uint8_t(wire::Kind::refuse))
				            .u32(uint32_t(why))
				            .bytes({})
				            .identity(opt.identity)
				            .b);
				drop(l, false);
				Arrival n{Arrival::Kind::refused_peer};
				n.result = why;
				n.identity = a.identity;
				hand(std::move(n));
				return;
			}
			a.info = r.info();
			a.data = r.bytes();
			if (!r.done()) return;
			if (mode != Mode::hosting) {
				send(l, wire::Writer{}
				            .u8(uint8_t(wire::Kind::refuse))
				            .u32(uint32_t(Result::no_session))
				            .bytes({})
				            .identity(opt.identity)
				            .b);
				drop(l, false);
				return;
			}
			l->asked = true;
			a.link = l->id;
			a.address = {ip_of(l->peer->address), l->peer->address.port};
			hand(std::move(a));
			return;
		}
		case wire::Kind::welcome: {
			Arrival a{Arrival::Kind::welcome};
			a.you = r.u32();
			a.host = r.u32();
			a.description = r.description();
			const uint32_t n = r.u32();
			if (n > wire::kMaxMembers) return;
			for (uint32_t i = 0; i < n && r.ok; ++i) {
				Arrival::Member m;
				m.id = r.u32();
				m.info = r.info();
				m.address = r.address();
				a.members.push_back(std::move(m));
			}
			a.data = r.bytes();
			if (!r.done() || !l->joining || mode != Mode::joining || !sound(a)) return;
			l->joining = false;
			l->player = a.host;
			mode = Mode::member;
			self = a.you;
			host_id = a.host;
			host_link = l->id;
			migrate = a.description.flags & Description::migrate_host;
			roster = a.members;
			members_known = static_cast<uint32_t>(roster.size());
			hand(std::move(a));
			return;
		}
		case wire::Kind::refuse: {
			Arrival a{Arrival::Kind::refused};
			a.result = static_cast<Result>(r.u32());
			a.data = r.bytes();
			a.identity = r.identity();
			if (!r.done() || !l->joining || mode != Mode::joining) return;
			// Only the refusals a host makes; any other number is one too.
			if (a.result != Result::no_session && a.result != Result::session_full && a.result != Result::other_build &&
			    a.result != Result::uncompared_build)
				a.result = Result::not_allowed;
			l->joining = false;
			mode = Mode::idle;
			hand(std::move(a));
			drop(l, true);
			return;
		}
		case wire::Kind::joined: {
			Arrival a{Arrival::Kind::joined};
			a.member.id = r.u32();
			a.member.info = r.info();
			a.member.address = r.address();
			if (!r.done() || !from_host || !a.member.id || known(a.member.id)) return;
			roster.push_back(a.member);
			members_known = static_cast<uint32_t>(roster.size());
			hand(std::move(a));
			return;
		}
		case wire::Kind::left: {
			const Player id = r.u32();
			const uint32_t reason = r.u32();
			// The host's own departure is its link's end.
			if (!r.done() || !from_host || !known(id) || id == self || id == host_id) return;
			std::erase_if(roster, [&](const Arrival::Member& m) { return m.id == id; });
			members_known = static_cast<uint32_t>(roster.size());
			Arrival a{Arrival::Kind::left};
			a.player = id;
			a.reason = reason;
			hand(std::move(a));
			return;
		}
		case wire::Kind::send: {
			if (mode != Mode::hosting || !l->accepted) return;
			relay_up(l->player, {bytes.begin(), bytes.end()});
			return;
		}
		case wire::Kind::deliver: {
			Arrival a{Arrival::Kind::received};
			a.player = r.u32();
			a.data = r.bytes();
			if (!r.done() || !from_host || !known(a.player)) return;
			hand(std::move(a));
			return;
		}
		case wire::Kind::info: {
			Arrival a{Arrival::Kind::info};
			if (mode == Mode::hosting) {
				if (!l->accepted) return;
				a.player = l->player;
				a.info = r.info();
				if (!r.done()) return;
				to_members(wire::Writer{}.u8(uint8_t(wire::Kind::info)).u32(a.player).info(a.info).b, a.player);
			} else {
				a.player = r.u32();
				a.info = r.info();
				if (!r.done() || !from_host || !known(a.player) || a.player == self) return;
			}
			for (auto& m : roster)
				if (m.id == a.player) m.info = a.info;
			hand(std::move(a));
			return;
		}
		case wire::Kind::description: {
			Arrival a{Arrival::Kind::description};
			a.description = r.description();
			if (!r.done() || !from_host) return;
			hand(std::move(a));
			return;
		}
		case wire::Kind::end: {
			const uint32_t reason = r.u32();
			if (!r.done() || !from_host) return;
			mode = Mode::idle;
			roster.clear();
			members_known = 0;
			Arrival a{Arrival::Kind::ended};
			a.reason = reason;
			hand(std::move(a));
			drop(l, true);
			return;
		}
		case wire::Kind::bye: l->bye = true; return;
		case wire::Kind::rejoin: {
			const Player id = r.u32();
			// A member comes back on a link of its own, once; never as this
			// machine or its host.
			if (!r.done() || l->accepted || l->rejoin_asked || l->to_host || id == self || !known(id)) return;
			l->rejoin_asked = true;
			if (mode == Mode::member) {
				// The member noticed the host's departure first.
				early.push_back({l->id, id});
				return;
			}
			rejoined(l, id);
			return;
		}
		case wire::Kind::flush: {
			const uint32_t token = r.u32();
			if (!r.done()) return;
			if (mode == Mode::hosting && l->accepted) {
				// A member's flush: done once the others have what it sent.
				Wait w;
				w.origin = l->id;
				w.origin_token = token;
				const uint32_t mine = next_token++;
				for (const auto& [id, lid] : routes)
					if (id != l->player) {
						w.links.insert(lid);
						send(link(lid), wire::Writer{}.u8(uint8_t(wire::Kind::flush)).u32(mine).b);
					}
				waits[mine] = std::move(w);
				return;
			}
			send(l, wire::Writer{}.u8(uint8_t(wire::Kind::flushed)).u32(token).b);
			return;
		}
		case wire::Kind::flushed: {
			const uint32_t token = r.u32();
			if (!r.done()) return;
			if (auto it = waits.find(token); it != waits.end()) it->second.links.erase(l->id);
			return;
		}
		}
	}

	// ---------------------------------------------------- searches

	int intercept(ENetHost* h) {
		const uint8_t* d = h->receivedData;
		const size_t n = h->receivedDataLength;
		if (n < 5 || std::memcmp(d, wire::kMagic, 4) != 0) return 0;
		const auto kind = static_cast<wire::Datagram>(d[4]);
		wire::Reader r({d + 5, n - 5});
		const ENetAddress from = h->receivedAddress;
		switch (kind) {
		case wire::Datagram::wake: break;
		case wire::Datagram::query: {
			Arrival a{Arrival::Kind::find_query};
			a.nonce = r.u32();
			const bool ack = r.u8();
			const Guid app = r.guid();
			a.data = r.bytes();
			if (!r.done()) break;
			if (ack) ack_to(from, a.nonce, 0);
			if (mode != Mode::hosting) break;
			(void)app; // the game's side compares it with the session's
			a.address = {ip_of(from), from.port};
			a.description.application = app;
			hand(std::move(a));
			break;
		}
		case wire::Datagram::answer: {
			Arrival a{Arrival::Kind::find_answer};
			a.nonce = r.u32();
			const bool ack = r.u8();
			a.description = r.description();
			a.data = r.bytes();
			if (!r.done()) break;
			if (ack) ack_to(from, a.nonce, 1);
			if (!finding) break;
			a.address = {ip_of(from), from.port};
			hand(std::move(a));
			break;
		}
		case wire::Datagram::ack: {
			const uint32_t nonce = r.u32();
			const uint8_t which = r.u8();
			if (r.done()) resends.erase(uint64_t{nonce} << 8 | which | uint64_t{from.port} << 40);
			break;
		}
		}
		return 1;
	}

	void ack_to(const ENetAddress& to, uint32_t nonce, uint8_t which) {
		raw(to, datagram(wire::Datagram::ack, wire::Writer{}.u32(nonce).u8(which).b));
	}

	void raw(const ENetAddress& to, const std::vector<uint8_t>& d) {
		if (!host) return;
		ENetBuffer b = buffer(d);
		enet_socket_send(host->socket, &to, &b, 1);
	}

	// A datagram that the receiver's transport is to say it has, sent again
	// until it does.
	void reliable_raw(const ENetAddress& to, const std::vector<uint8_t>& d, uint32_t nonce, uint8_t which) {
		raw(to, d);
		const uint32_t t = now_ms();
		resends[uint64_t{nonce} << 8 | which | uint64_t{to.port} << 40] = {to, d, t + kResendMs, t + kGiveUpMs};
	}

	void query(const std::optional<Address>& at, uint32_t nonce, const Guid& app, const std::vector<uint8_t>& data) {
		if (!host) return;
		const bool acked = opt.gated;
		const auto d = datagram(wire::Datagram::query, wire::Writer{}.u32(nonce).u8(acked).guid(app).bytes(data).b);
		const auto game_port = [&](uint16_t p) -> uint16_t {
			return p >= 2302 && p < 2302 + kPorts ? static_cast<uint16_t>(opt.port_base + (p - 2302))
			       : p                             ? p
			                                       : opt.port_base;
		};
		if (at) {
			ENetAddress a{};
			if (enet_address_set_host(&a, at->host.empty() ? "127.0.0.1" : at->host.c_str()) != 0) return;
			a.port = game_port(at->port);
			if (acked) reliable_raw(a, d, nonce, 0);
			else raw(a, d);
			return;
		}
		if (opt.gated) {
			// Deterministic mode asks only the hosts that the LAN directory
			// names, which a host enters in a step before.
			if (opt.lan_dir.empty()) return;
			std::error_code ec;
			std::vector<uint16_t> ports;
			for (const auto& e : std::filesystem::directory_iterator(opt.lan_dir, ec)) {
				const std::string name = e.path().filename().string();
				const unsigned long p = std::strtoul(name.c_str(), nullptr, 10);
				if (p && p < 65536 && p != port) ports.push_back(static_cast<uint16_t>(p));
			}
			std::sort(ports.begin(), ports.end());
			for (uint16_t p : ports) reliable_raw(loopback(p), d, nonce, 0);
			return;
		}
		for (ENetAddress a : search_addresses())
			for (uint16_t k = 0; k < kPorts; ++k) {
				a.port = static_cast<uint16_t>(opt.port_base + k);
				if (a.port == port && a.host == loopback(0).host) continue;
				raw(a, d);
			}
	}

	void answer(const Address& to, uint32_t nonce, const Description& d, const std::vector<uint8_t>& data) {
		ENetAddress a{};
		if (enet_address_set_host_ip(&a, to.host.c_str()) != 0) return;
		a.port = to.port;
		const auto bytes = datagram(wire::Datagram::answer, wire::Writer{}.u32(nonce).u8(opt.gated).description(d).bytes(data).b);
		if (opt.gated) reliable_raw(a, bytes, nonce, 1);
		else raw(a, bytes);
	}

	// ------------------------------------------------------ timers

	void tick() {
		const uint32_t t = now_ms();
		for (auto it = resends.begin(); it != resends.end();) {
			Resend& s = it->second;
			if (int32_t(t - s.give_up_ms) >= 0) {
				it = resends.erase(it);
				continue;
			}
			if (int32_t(t - s.next_ms) >= 0) {
				raw(s.to, s.bytes);
				s.next_ms = t + kResendMs;
			}
			++it;
		}
		std::vector<Player> late;
		for (const auto& [id, deadline] : awaiting)
			if (int32_t(t - deadline) >= 0) late.push_back(id);
		for (Player id : late) departed(id, reason_connection_lost);
		// Flushes whose links have all answered. This machine's own waits for
		// its search's datagrams too, and for the members that are to come
		// back to it as their new host, so that what it sends them meanwhile
		// has reached them as well.
		std::vector<uint32_t> done;
		for (auto it = waits.begin(); it != waits.end();) {
			Wait& w = it->second;
			if (!w.links.empty() || (w.local && (!resends.empty() || !awaiting.empty()))) {
				++it;
				continue;
			}
			if (w.origin) {
				if (Link* o = link(w.origin)) send(o, wire::Writer{}.u8(uint8_t(wire::Kind::flushed)).u32(w.origin_token).b);
			} else {
				done.push_back(it->first);
			}
			it = waits.erase(it);
		}
		if (!done.empty()) {
			std::lock_guard lk(lock);
			finished.insert(done.begin(), done.end());
			changed.notify_all();
		}
	}

	// A flush of this machine's: its token.
	uint32_t start_flush() {
		const uint32_t token = next_token++;
		Wait w;
		w.local = true;
		for (auto& [id, l] : links) {
			// A closing link is done when it is gone: ENet's disconnect
			// completes once the other side has everything before it.
			w.links.insert(id);
			if (l->state != Link::State::closing) send(l.get(), wire::Writer{}.u8(uint8_t(wire::Kind::flush)).u32(token).b);
		}
		waits[token] = std::move(w);
		return token;
	}

};

thread_local Transport* Transport::current = nullptr;

// ------------------------------------------------------------ the identity

NodeOptions options_from_environment() {
	NodeOptions o;
	if (const char* v = std::getenv("CIV3R_NET_PORT"); v && *v) {
		const unsigned long p = std::strtoul(v, nullptr, 10);
		if (p > 0 && p + kPorts < 65536) o.port_base = static_cast<uint16_t>(p);
	}
	if (const char* v = std::getenv("CIV3R_NET_LAN"); v && *v) o.lan_dir = v;
	if (const char* v = std::getenv("CIV3R_NET_TIMEOUT_MS"); v && *v) o.timeout_ms = static_cast<uint32_t>(std::strtoul(v, nullptr, 10));
	o.gated = platform::clock::deterministic();
	o.identity = host::net::identity();
	o.allow_uncompared = platform::host::config().allow_uncompared_builds;
	return o;
}

} // namespace platform::net

namespace platform::host::net {

bool Identity::comparable() const {
	return !inputs_key.empty() && std::all_of(inputs_key.begin(), inputs_key.end(), [](char c) {
		return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
	});
}

Identity identity() {
	namespace id = platform::net::identity_of_build;
	Identity i;
	i.protocol = platform::net::wire::kProtocol;
	i.inputs_key = id::inputs_key;
	if (const char* v = std::getenv("CIV3R_NET_BUILD_KEY"); v && *v) i.inputs_key = v;
	i.exe_md5 = id::exe_md5;
	i.jgl_md5 = id::jgl_md5;
	return i;
}

std::string identity_differences(const Identity& mine, const Identity& other, bool other_is_host) {
	const char* whose = other_is_host ? "The host's" : "The other player's";
	std::string out;
	char b[512];
	if (other.protocol != mine.protocol) {
		std::snprintf(b, sizeof b, "%s build speaks version %u of the network protocol, this one version %u.\n", whose,
		              other.protocol, mine.protocol);
		out += b;
	}
	if (other.inputs_key != mine.inputs_key || !mine.comparable()) {
		if (other.comparable() && mine.comparable())
			std::snprintf(b, sizeof b, "%s build was made from other source code (inputs key %s; this one's is %s).\n",
			              whose, other.inputs_key.c_str(), mine.inputs_key.c_str());
		else
			std::snprintf(b, sizeof b,
			              "%s build %s the source code it was made from, and this one %s, so they can't be compared "
			              "(the inputs key is taken with bash and git as the build is made).\n",
			              whose, other.comparable() ? "knows" : "doesn't know", mine.comparable() ? "does" : "doesn't");
		out += b;
	}
	if (other.exe_md5 != mine.exe_md5) {
		std::snprintf(b, sizeof b, "%s build was made from another Civ3Conquests.exe (MD5 %s; this one's is %s).\n",
		              whose, other.exe_md5.c_str(), mine.exe_md5.c_str());
		out += b;
	}
	if (other.jgl_md5 != mine.jgl_md5) {
		std::snprintf(b, sizeof b, "%s build was made from another jgl.dll (MD5 %s; this one's is %s).\n", whose,
		              other.jgl_md5.c_str(), mine.jgl_md5.c_str());
		out += b;
	}
	return out;
}

} // namespace platform::host::net

namespace platform::net {

// ------------------------------------------------------------ the game's side

Node::Node(NodeOptions options) : options_(std::move(options)) {}

Node::~Node() { stop(); }

Transport& Node::transport() {
	if (!transport_) transport_ = std::make_unique<Transport>(*this, options_);
	return *transport_;
}

void Node::arrived(Arrival a) {
	std::lock_guard lk(inbox_lock_);
	inbox_.push_back(std::move(a));
}

uint16_t Node::port() { return transport_ ? transport_->port.load() : 0; }

Node::Member* Node::find(Player id) {
	for (auto& m : members_)
		if (m.id == id) return &m;
	return nullptr;
}

void Node::deliver(const Event& e) {
	if (listener_) listener_->event(e);
}

Result Node::start(Listener* listener) {
	std::lock_guard lk(lock_);
	if (listener_) return Result::already_started;
	listener_ = listener;
	// Ids count from 1 for each start, so that one session's do not depend on
	// the sessions before it.
	next_ = 1;
	return Result::ok;
}

void Node::reset_session() {
	register_lan(false);
	role_ = Role::none;
	members_.clear();
	local_ = host_ = 0;
	description_ = {};
}

void Node::stop() {
	std::unique_lock lk(lock_);
	if (role_ == Role::hosting || role_ == Role::member) {
		lk.unlock();
		leave_quietly();
		lk.lock();
	}
	reset_session();
	finding_.reset();
	queue_.clear();
	local_info_ = {};
	listener_ = nullptr;
	lk.unlock();
	transport_.reset();
	std::lock_guard ilk(inbox_lock_);
	inbox_.clear();
}

void Node::register_lan(bool on) {
	if (!registered_.empty()) {
		std::error_code ec;
		std::filesystem::remove(registered_, ec);
		registered_.clear();
	}
	if (!on || options_.lan_dir.empty()) return;
	const uint16_t p = port();
	if (!p) return;
	std::error_code ec;
	std::filesystem::create_directories(options_.lan_dir, ec);
	registered_ = (std::filesystem::path(options_.lan_dir) / std::to_string(p)).string();
	std::ofstream(registered_).put('\n');
}

Result Node::host(const Description& description, const PlayerInfo& local) {
	platform::host::rounds::effect("net::host");
	std::unique_lock lk(lock_);
	if (!listener_) return Result::not_started;
	if (role_ != Role::none) return Result::in_session;
	if (!wire::fits(description) || !wire::fits(local)) return Result::not_allowed;
	description_ = description;
	if (description_.instance == Guid{}) description_.instance = make_instance();
	local_info_ = local;
	local_info_.local = local_info_.host = true;
	local_ = host_ = next_++;
	role_ = Role::hosting;
	Transport& t = transport();
	const Player self = local_;
	const bool migrate = description_.flags & Description::migrate_host;
	const PlayerInfo info = local_info_;
	const bool listening = t.call([&] {
		const bool ok = t.open_host(options_.port_base, false);
		t.mode = Transport::Mode::hosting;
		t.self = t.host_id = self;
		t.migrate = migrate;
		t.roster = {{self, info, {}}};
		t.members_known = 1;
		return ok;
	});
	if (!listening) RC_WARN("net: hosting without a network: no other machine can join");
	else RC_INFO("net: hosting at port %u", port());
	members_ = {{local_, local_info_, {}}};
	register_lan(listening);
	Event created{Event::Kind::player_created};
	created.player = local_;
	deliver(created);
	return Result::ok;
}

void Node::query_round(uint64_t now) {
	Finding& f = *finding_;
	const uint32_t nonce = next_nonce_++;
	f.sent_us[nonce] = now;
	f.next_us = now + kEnumIntervalUs;
	// Only the rounds that can still be answered: three intervals, as long
	// as the game keeps a host.
	std::erase_if(f.sent_us, [&](const auto& s) { return now - s.second > 3 * kEnumIntervalUs; });
	Transport& t = transport();
	t.post([&t, at = f.at, nonce, app = f.application, q = f.query] { t.query(at, nonce, app, q); });
}

Result Node::find_hosts(const Guid& application, const std::optional<Address>& at, std::span<const uint8_t> query) {
	std::lock_guard lk(lock_);
	if (!listener_) return Result::not_started;
	Finding f;
	f.application = application;
	f.at = at;
	f.query.assign(query.begin(), query.end());
	finding_ = std::move(f);
	Transport& t = transport();
	t.call([&t] {
		if (!t.host && !t.open_host(0, true)) return false;
		t.finding = true;
		return true;
	});
	query_round(platform::clock::now_us());
	return Result::pending;
}

void Node::stop_finding() {
	std::lock_guard lk(lock_);
	finding_.reset();
	if (transport_) {
		Transport& t = *transport_;
		t.post([&t] { t.finding = false; });
	}
}

Result Node::join(const Address& at, const PlayerInfo& local, std::span<const uint8_t> data, bool wait) {
	platform::host::rounds::effect("net::join");
	std::unique_lock lk(lock_);
	if (!listener_) return Result::not_started;
	if (role_ != Role::none) return Result::in_session;
	if (!wire::fits(local) || data.size() > wire::kMaxMessage) return Result::not_allowed;
	role_ = Role::joining;
	local_info_ = local;
	local_info_.local = true;
	local_info_.host = false;
	join_started_us_ = platform::clock::now_us();
	Address to = at;
	if (to.port >= 2302 && to.port < 2302 + kPorts) to.port = static_cast<uint16_t>(options_.port_base + (to.port - 2302));
	else if (!to.port) to.port = options_.port_base;
	const auto message = wire::Writer{}
	                         .u8(uint8_t(wire::Kind::join))
	                         .identity(options_.identity)
	                         .u8(options_.allow_uncompared)
	                         .info(local_info_)
	                         .bytes(data)
	                         .b;
	Transport& t = transport();
	const bool started = t.call([&] {
		if (!t.host && !t.open_host(0, true)) return false;
		Transport::Link* l = t.connect(to);
		if (!l) return false;
		l->joining = true;
		l->to_host = true;
		t.mode = Transport::Mode::joining;
		t.send(l, message);
		return true;
	});
	if (!started) {
		Arrival a{Arrival::Kind::join_failed};
		a.result = Result::no_response;
		arrived(std::move(a));
	}
	if (!wait) return Result::pending;
	// A join that waits: until the host answers or DirectPlay would give up.
	// Nothing of the game runs meanwhile.
	for (const uint32_t until = now_ms() + kLeaveMs + 2000; int32_t(now_ms() - until) < 0;) {
		{
			std::lock_guard ilk(inbox_lock_);
			const bool answered = std::any_of(inbox_.begin(), inbox_.end(), [](const Arrival& a) {
				return a.kind == Arrival::Kind::welcome || a.kind == Arrival::Kind::refused ||
				       a.kind == Arrival::Kind::join_failed;
			});
			if (answered) break;
		}
		std::this_thread::sleep_for(std::chrono::milliseconds(2));
	}
	join_started_us_.reset(); // no wait for DirectPlay's time: the caller waited
	lk.unlock();
	take();
	lk.lock();
	// The answer's events now, the join_result's result returned.
	struct Catch : Listener {
		Listener* inner = nullptr;
		Result result = Result::no_response;
		bool got = false;
		void event(const Event& e) override {
			if (e.kind == Event::Kind::join_result) result = e.result, got = true;
			inner->event(e);
		}
		Answer join_query(std::span<const uint8_t> d) override { return inner->join_query(d); }
		Answer find_query(std::span<const uint8_t> d) override { return inner->find_query(d); }
	} c;
	c.inner = listener_;
	listener_ = &c;
	std::deque<Queued> queued;
	queued.swap(queue_);
	for (auto& q : queued) {
		if (q.event) deliver(*q.event);
		else act(*q.arrival);
	}
	listener_ = c.inner;
	if (!c.got) {
		reset_session();
		Event e{Event::Kind::join_result};
		e.result = Result::no_response;
		deliver(e);
	}
	return c.result;
}

void Node::stop_joining() {
	std::lock_guard lk(lock_);
	if (role_ != Role::joining) {
		// A failure due later is due now, cancelled.
		for (auto& q : queue_)
			if (q.event && q.event->kind == Event::Kind::join_result && q.due_us) {
				q.due_us = 0;
				q.event->result = Result::cancelled;
			}
		return;
	}
	role_ = Role::none;
	if (transport_) {
		Transport& t = *transport_;
		t.call([&t] {
			for (auto& [id, l] : t.links)
				if (l->joining) {
					l->joining = false;
					t.drop(l.get(), true);
					break;
				}
			if (t.mode == Transport::Mode::joining) t.mode = Transport::Mode::idle;
			return true;
		});
	}
	Queued q{0, Event{Event::Kind::join_result}, std::nullopt};
	q.event->result = Result::cancelled;
	queue_.push_back(std::move(q));
}

void Node::leave_quietly() {
	if (!transport_ || rc::in_shadow_copy()) return;
	Transport& t = *transport_;
	// Goodbye to the host, or the host's to every member; done once their
	// transports have it.
	t.call([&t] {
		const bool hosting = t.mode == Transport::Mode::hosting;
		const auto bye = wire::Writer{}.u8(uint8_t(wire::Kind::bye)).b;
		const auto end = wire::Writer{}.u8(uint8_t(wire::Kind::end)).u32(reason_session_terminated).b;
		std::vector<uint32_t> going;
		for (auto& [id, l] : t.links) {
			if (l->state == Transport::Link::State::closing) continue;
			if (hosting && l->accepted) t.send(l.get(), t.migrate ? bye : end);
			else if (!hosting && l->to_host) t.send(l.get(), bye);
			else continue;
			going.push_back(id);
		}
		for (uint32_t id : going) t.drop(t.link(id), false);
		if (!going.empty()) RC_INFO("net%s: leaving the session", t.tag().c_str());
		t.mode = Transport::Mode::idle;
		t.roster.clear();
		t.routes.clear();
		t.awaiting.clear();
		t.held.clear();
		t.members_known = 0;
		return true;
	});
	// The count of closing links is the transport loop's, taken after the call.
	t.call([] { return true; });
	t.await([&t] { return t.closing == 0; }, kLeaveMs);
}

Result Node::leave() {
	platform::host::rounds::effect("net::leave");
	std::unique_lock lk(lock_);
	if (!listener_) return Result::not_started;
	if (role_ == Role::joining) {
		lk.unlock();
		stop_joining();
		return Result::ok;
	}
	if (role_ == Role::none) return Result::no_session;
	// What was not delivered is of the session that ends.
	queue_.clear();
	{
		std::lock_guard ilk(inbox_lock_);
		inbox_.clear();
	}
	lk.unlock();
	leave_quietly();
	lk.lock();
	end_session(reason_normal, true);
	{
		std::lock_guard ilk(inbox_lock_);
		inbox_.clear();
	}
	return Result::ok;
}

// Destroys every player, the local one among them, each while its
// information can still be asked for.
void Node::end_session(uint32_t reason, bool with_events) {
	while (with_events && !members_.empty()) {
		Event destroyed{Event::Kind::player_destroyed};
		destroyed.player = members_.back().id;
		destroyed.reason = reason;
		deliver(destroyed);
		if (auto* m = find(destroyed.player)) members_.erase(members_.begin() + (m - members_.data()));
	}
	reset_session();
}

Result Node::send(Player to, std::span<const uint8_t> data, bool loopback) {
	platform::host::rounds::effect("net::send");
	std::lock_guard lk(lock_);
	if (!listener_) return Result::not_started;
	if (role_ != Role::hosting && role_ != Role::member) return Result::no_session;
	if (to != everyone && !find(to)) return Result::no_player;
	if (data.size() > wire::kMaxMessage) {
		// No game's message comes near it (net_wire.h): the others would refuse it.
		RC_WARN("net: a message of %zu bytes is past the ceiling of %u: not sent", data.size(), wire::kMaxMessage);
		return Result::not_allowed;
	}
	const auto received = [&] {
		Event e{Event::Kind::received};
		e.player = local_;
		e.data.assign(data.begin(), data.end());
		return Queued{0, std::move(e), std::nullopt};
	};
	if (to == local_ || (to == everyone && loopback)) queue_.push_back(received());
	if (to == local_ || members_.size() < 2) return Result::ok;
	Transport& t = transport();
	auto bytes = wire::Writer{}.u8(uint8_t(wire::Kind::send)).u32(to).bytes(data).b;
	t.post([&t, bytes = std::move(bytes), from = local_] {
		if (t.mode == Transport::Mode::hosting) t.relay_up(from, bytes);
		else if (Transport::Link* l = t.link(t.host_link)) t.send(l, bytes);
		else t.pending_up.push_back(bytes);
	});
	return Result::ok;
}

std::vector<Player> Node::players() {
	std::lock_guard lk(lock_);
	std::vector<Player> ids;
	for (const auto& m : members_) ids.push_back(m.id);
	return ids;
}

std::optional<PlayerInfo> Node::player_info(Player player) {
	std::lock_guard lk(lock_);
	if (const auto* m = find(player)) return m->info;
	return std::nullopt;
}

Result Node::set_local_info(const PlayerInfo& info) {
	platform::host::rounds::effect("net::set_local_info");
	std::lock_guard lk(lock_);
	if (!listener_) return Result::not_started;
	if (!wire::fits(info)) return Result::not_allowed;
	const bool in = role_ == Role::hosting || role_ == Role::member;
	local_info_ = info;
	local_info_.local = in || role_ == Role::joining;
	local_info_.host = in && local_ == host_;
	if (auto* m = find(local_)) m->info = local_info_;
	if (in && members_.size() > 1) {
		Transport& t = transport();
		const bool hosting = role_ == Role::hosting;
		t.post([&t, hosting, self = local_, info = local_info_] {
			if (hosting) t.to_members(wire::Writer{}.u8(uint8_t(wire::Kind::info)).u32(self).info(info).b, self);
			else if (Transport::Link* l = t.link(t.host_link)) t.send(l, wire::Writer{}.u8(uint8_t(wire::Kind::info)).info(info).b);
		});
	}
	return Result::ok;
}

std::optional<Description> Node::description() {
	std::lock_guard lk(lock_);
	if (role_ != Role::hosting && role_ != Role::member) return std::nullopt;
	Description d = description_;
	d.players = static_cast<uint32_t>(members_.size());
	return d;
}

Result Node::set_description(const Description& description) {
	platform::host::rounds::effect("net::set_description");
	std::lock_guard lk(lock_);
	if (!listener_) return Result::not_started;
	if (role_ != Role::hosting && role_ != Role::member) return Result::no_session;
	if (local_ != host_) return Result::not_host;
	if (!wire::fits(description)) return Result::not_allowed;
	const Guid instance = description_.instance;
	description_ = description;
	description_.instance = instance;
	queue_.push_back({0, Event{Event::Kind::description_changed}, std::nullopt});
	if (members_.size() > 1) {
		Transport& t = transport();
		t.post([&t, d = description_] {
			t.migrate = d.flags & Description::migrate_host;
			t.to_members(wire::Writer{}.u8(uint8_t(wire::Kind::description)).description(d).b, t.self);
		});
	}
	return Result::ok;
}

std::vector<Address> Node::host_addresses() {
	const uint16_t p = port();
	std::lock_guard lk(lock_);
	if (role_ != Role::hosting || !p) return {};
	std::vector<Address> out;
	for (const auto& ip : own_addresses()) out.push_back({ip, p});
	return out;
}

uint64_t Node::next_due_us() {
	std::lock_guard lk(lock_);
	uint64_t due = UINT64_MAX;
	for (const auto& q : queue_) due = std::min(due, q.due_us);
	if (finding_) due = std::min(due, finding_->next_us);
	if (!options_.gated) {
		std::lock_guard ilk(inbox_lock_);
		if (!inbox_.empty()) due = std::min(due, platform::clock::now_us());
	}
	return due;
}

void Node::take() {
	// What the transport has read it has handed over by the end of its
	// round: a link's goodbye, for one, which the leaver waits to be acked.
	if (transport_) transport_->call([] { return true; });
	std::lock_guard lk(lock_);
	std::deque<Arrival> in;
	{
		std::lock_guard ilk(inbox_lock_);
		in.swap(inbox_);
	}
	for (auto& a : in) queue_.push_back({0, std::nullopt, std::move(a)});
}

void Node::dispatch() {
	std::lock_guard lk(lock_);
	if (!options_.gated) take();
	const uint64_t now = platform::clock::now_us();
	if (finding_ && finding_->next_us <= now) query_round(now);
	// Only what was queued before the call, in order, when due: what the
	// listener queues in turn waits for the next, so that a reply to each
	// message ends.
	std::vector<Queued> due;
	for (auto it = queue_.begin(); it != queue_.end();) {
		if (it->due_us <= now) {
			due.push_back(std::move(*it));
			it = queue_.erase(it);
		} else {
			++it;
		}
	}
	for (auto& q : due) {
		if (!listener_) break;
		if (q.event) deliver(*q.event);
		else act(*q.arrival);
	}
}

std::vector<std::string> Node::told() {
	std::lock_guard lk(lock_);
	return told_text_;
}

void Node::sever() {
	if (transport_) {
		Transport& t = *transport_;
		t.call([&t] {
			for (auto& [id, l] : t.links) {
				l->peer->data = nullptr;
				enet_peer_reset(l->peer);
			}
			t.links.clear();
			t.mode = Transport::Mode::idle;
			return true;
		});
	}
	{
		std::lock_guard lk(lock_);
		reset_session();
	}
	stop();
}

void Node::tell_player(const std::string& title, const std::string& message) {
	RC_WARN("net: %s: %s", title.c_str(), message.c_str());
	told_text_.push_back(message);
	// A scripted or headless run shows nothing; the log says it.
	if (options_.gated) return;
	if (const char* v = std::getenv("CIV3R_HEADLESS"); v && *v && std::string(v) != "0") return;
	SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_WARNING, title.c_str(), message.c_str(), nullptr);
}

// What the transport handed over, now the game's: the session's state
// changes as its events are delivered, so that what the game asks during
// each is what it was told.
void Node::act(Arrival& a) {
	using K = Arrival::Kind;
	switch (a.kind) {
	case K::join_request:
	case K::find_query:
	case K::refused_peer: act_as_host(a); return;
	case K::welcome: {
		if (role_ != Role::joining) return;
		role_ = Role::member;
		// The transport took only a welcome that names this machine and its
		// host among its members, each once.
		local_ = a.you;
		host_ = a.host;
		description_ = a.description;
		members_.clear();
		for (auto& m : a.members) {
			Member mm{m.id, m.info, m.address};
			mm.info.local = m.id == local_;
			mm.info.host = m.id == host_;
			if (m.id == local_) mm.info = local_info_;
			members_.push_back(std::move(mm));
		}
		for (auto& m : members_) next_ = std::max(next_, m.id + 1);
		local_info_.host = false;
		RC_INFO("net: joined as player %u, of %zu players", local_, members_.size());
		const std::vector<Member> created = members_;
		for (const auto& m : created) {
			Event e{Event::Kind::player_created};
			e.player = m.id;
			deliver(e);
		}
		Event done{Event::Kind::join_result};
		done.result = Result::ok;
		done.player = local_;
		done.data = std::move(a.data);
		deliver(done);
		return;
	}
	case K::refused: {
		if (role_ != Role::joining) return;
		role_ = Role::none;
		if (a.result == Result::other_build || a.result == Result::uncompared_build) {
			const std::string why = host::net::identity_differences(options_.identity, a.identity, true);
			if (std::find(told_.begin(), told_.end(), a.identity) == told_.end()) {
				told_.push_back(a.identity);
				if (a.result == Result::uncompared_build)
					tell_player("Civ3 Remaster: builds that can't be compared",
					            "This game's host turned this player away: neither build knows the source code it was "
					            "made from, so they may be different builds.\n\n" +
					                why + kUncomparedAdvice);
				else
					tell_player("Civ3 Remaster: another build",
					            "This game's host runs another build of Civ3 Remaster, so this one can't join it.\n\n" +
					                why + "\nBoth players need the same build, made from the same source code and game files.");
			}
		}
		Event e{Event::Kind::join_result};
		e.result = a.result;
		e.data = std::move(a.data);
		deliver(e);
		return;
	}
	case K::join_failed: {
		if (role_ != Role::joining) return;
		role_ = Role::none;
		Event e{Event::Kind::join_result};
		e.result = a.result;
		// No sooner than DirectPlay would have given up.
		const uint64_t due = join_started_us_ ? *join_started_us_ + kJoinTimeoutUs : 0;
		if (due > platform::clock::now_us()) queue_.push_back({due, std::move(e), std::nullopt});
		else deliver(e);
		return;
	}
	case K::joined: {
		if (role_ != Role::member || find(a.member.id)) return;
		Member m{a.member.id, a.member.info, a.member.address};
		m.info.local = m.info.host = false;
		members_.push_back(std::move(m));
		next_ = std::max(next_, a.member.id + 1);
		Event e{Event::Kind::player_created};
		e.player = a.member.id;
		deliver(e);
		return;
	}
	case K::left: {
		if (!find(a.player) || a.player == local_) return;
		Event e{Event::Kind::player_destroyed};
		e.player = a.player;
		e.reason = a.reason;
		deliver(e);
		if (auto* m = find(a.player)) members_.erase(members_.begin() + (m - members_.data()));
		return;
	}
	case K::migrated: {
		if (role_ != Role::member && role_ != Role::hosting) return;
		host_ = a.player;
		for (auto& m : members_) m.info.host = m.id == host_;
		local_info_.host = local_ == host_;
		if (local_ == host_) {
			role_ = Role::hosting;
			register_lan(true);
		}
		RC_INFO("net: player %u hosts now", host_);
		Event e{Event::Kind::host_migrated};
		e.player = host_;
		deliver(e);
		return;
	}
	case K::ended: {
		if (role_ != Role::member) return;
		end_session(a.reason == reason_connection_lost ? reason_connection_lost : reason_session_terminated, true);
		Event e{Event::Kind::session_ended};
		e.reason = a.reason;
		deliver(e);
		return;
	}
	case K::received: {
		if ((role_ != Role::hosting && role_ != Role::member) || !find(a.player)) return;
		Event e{Event::Kind::received};
		e.player = a.player;
		e.data = std::move(a.data);
		deliver(e);
		return;
	}
	case K::info:
		if (auto* m = find(a.player); m && a.player != local_) {
			const bool host = m->info.host;
			m->info = a.info;
			m->info.host = host;
			m->info.local = false;
		}
		return;
	case K::description: {
		if (role_ != Role::member) return;
		description_ = a.description;
		deliver(Event{Event::Kind::description_changed});
		return;
	}
	case K::find_answer: {
		if (!finding_) return;
		const auto sent = finding_->sent_us.find(a.nonce);
		if (sent == finding_->sent_us.end()) return;
		if (finding_->application != Guid{} && a.description.application != finding_->application) return;
		Event e{Event::Kind::host_found};
		e.found.description = std::move(a.description);
		e.found.host = a.address;
		e.found.round_trip_ms = static_cast<uint32_t>((platform::clock::now_us() - sent->second) / 1000);
		e.data = std::move(a.data);
		deliver(e);
		return;
	}
	}
}

void Node::act_as_host(Arrival& a) {
	using K = Arrival::Kind;
	Transport& t = transport();
	if (a.kind == K::refused_peer) {
		if (std::find(told_.begin(), told_.end(), a.identity) != told_.end()) {
			RC_WARN("net: refused a machine with another build again");
			return;
		}
		told_.push_back(a.identity);
		const std::string why = host::net::identity_differences(options_.identity, a.identity, false);
		if (a.result == Result::uncompared_build)
			tell_player("Civ3 Remaster: builds that can't be compared",
			            "A player tried to join this game and was turned away: neither build knows the source code it "
			            "was made from, so they may be different builds.\n\n" +
			                why + kUncomparedAdvice);
		else
			tell_player("Civ3 Remaster: another build",
			            "A player with another build of Civ3 Remaster tried to join this game and was turned away.\n\n" +
			                why + "\nBoth players need the same build, made from the same source code and game files.");
		return;
	}
	if (a.kind == K::find_query) {
		if (role_ != Role::hosting) return;
		if (a.description.application != Guid{} && a.description.application != description_.application) return;
		const Listener::Answer answer = listener_->find_query(a.data);
		if (!answer.accept) return;
		Description d = description_;
		d.players = static_cast<uint32_t>(members_.size());
		t.post([&t, to = a.address, nonce = a.nonce, d, reply = answer.reply] { t.answer(to, nonce, d, reply); });
		return;
	}
	// A join: the game's handler decides, as DirectPlay's INDICATE_CONNECT
	// asks it to (0x0049b9c0).
	const uint32_t link = a.link;
	const auto refuse = [&](Result r, const std::vector<uint8_t>& reply) {
		auto bytes = wire::Writer{}.u8(uint8_t(wire::Kind::refuse)).u32(uint32_t(r)).bytes(reply).identity(options_.identity).b;
		t.post([&t, link, bytes = std::move(bytes)] {
			if (Transport::Link* l = t.link(link)) {
				t.send(l, bytes);
				t.drop(l, false);
			}
		});
	};
	if (role_ != Role::hosting) return refuse(Result::no_session, {});
	if (description_.max_players && members_.size() >= description_.max_players) return refuse(Result::session_full, {});
	const Listener::Answer answer = listener_->join_query(a.data);
	if (!answer.accept) return refuse(Result::not_allowed, answer.reply);
	const Player id = next_++;
	Member m{id, a.info, a.address};
	m.info.local = m.info.host = false;
	members_.push_back(m);
	Description d = description_;
	d.players = static_cast<uint32_t>(members_.size());
	wire::Writer w;
	w.u8(uint8_t(wire::Kind::welcome)).u32(id).u32(local_).description(d).u32(static_cast<uint32_t>(members_.size()));
	for (const auto& mm : members_) w.u32(mm.id).info(mm.info).address(mm.address);
	w.bytes(answer.reply);
	const auto joined =
		wire::Writer{}.u8(uint8_t(wire::Kind::joined)).u32(id).info(m.info).address(m.address).b;
	const Arrival::Member entry{id, m.info, m.address};
	t.post([&t, link, id, entry, welcome = std::move(w.b), joined] {
		Transport::Link* l = t.link(link);
		t.to_members(joined, 0);
		t.roster.push_back(entry);
		t.members_known = static_cast<uint32_t>(t.roster.size());
		if (!l) {
			// Gone before its welcome: as if it left at once.
			t.departed(id, reason_connection_lost);
			return;
		}
		l->accepted = true;
		l->player = id;
		t.routes[id] = link;
		t.send(l, welcome);
	});
	RC_INFO("net: player %u joined", id);
	Event e{Event::Kind::player_created};
	e.player = id;
	deliver(e);
}

bool Node::flush(uint64_t timeout_ms, std::string& error) {
	if (!transport_ || rc::in_shadow_copy()) return true;
	Transport& t = *transport_;
	const uint32_t token = t.call([&t] { return t.start_flush(); });
	const bool ok = t.await([&] { return t.finished.count(token) > 0; }, static_cast<uint32_t>(timeout_ms));
	t.post([&t, token] {
		t.waits.erase(token);
		std::lock_guard lk(t.lock);
		t.finished.erase(token);
	});
	if (!ok) error = "what this machine sent did not reach the others within " + std::to_string(timeout_ms) + " ms";
	return ok;
}

bool Node::wait_players(uint32_t players, uint64_t timeout_ms, std::string& error) {
	if (rc::in_shadow_copy()) return true;
	if (!transport_) {
		if (players == 0) return true;
		error = "no session";
		return false;
	}
	Transport& t = *transport_;
	const bool ok = t.await([&] { return t.members_known == players; }, static_cast<uint32_t>(timeout_ms));
	if (!ok)
		error = "the session has " + std::to_string(t.members_known.load()) + " players, not " + std::to_string(players) +
		        ", after " + std::to_string(timeout_ms) + " ms";
	return ok;
}

} // namespace platform::net
