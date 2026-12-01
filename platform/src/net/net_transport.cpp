// ENet/UDP transport, LAN/Direct IP discovery datagrams, link management, and flush barriers.

#include "net_node.h"
#include "net_wire.h"

#include "platform/log.h"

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
#include <compare>
#include <condition_variable>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace platform::net {

namespace {

// ENet peer capacity: 8 players plus transient joiners and rejoining members.
constexpr size_t kPeers = 32;
// Deterministic search datagrams resend until acknowledged or expired.
constexpr uint32_t kResendMs = 100, kGiveUpMs = 5000;
// Time a new host waits for existing members to reconnect after migration.
constexpr uint32_t kRejoinMs = 15000;

uint32_t now_ms() {
	using namespace std::chrono;
	return static_cast<uint32_t>(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
}

bool enet_ready() {
	static const bool ok = [] {
		if (enet_initialize() != 0) {
			PLATFORM_WARN("net: ENet could not start: no network play");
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

// ENetBuffer field order differs between Unix and Win32, so assign by name.
ENetBuffer buffer(const std::vector<uint8_t>& d) {
	ENetBuffer b;
	b.data = const_cast<uint8_t*>(d.data());
	b.dataLength = d.size();
	return b;
}

struct EnetTransport final : Transport {
	struct Link {
		uint32_t id = 0;
		ENetPeer* peer = nullptr;
		enum class State { connecting, open, closing } state = State::connecting;
		std::vector<std::vector<uint8_t>> queued; // packets queued until open
		Player player = 0;
		bool to_host = false;
		bool bye = false;
		bool accepted = false;
		bool joining = false;
		bool asked = false;
		bool rejoin_asked = false;
		bool rejoining = false;
	};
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

	std::atomic<uint16_t> listen_port{0};
	std::set<uint32_t> finished;
	std::atomic<uint32_t> members_known{0}, closing{0};

	// Owned by the transport thread.
	ENetHost* host = nullptr;
	std::map<uint32_t, std::unique_ptr<Link>> links;
	uint32_t next_link = 1;
	Mode mode = Mode::idle;
	Player self = 0, host_id = 0;
	bool migrate = false;
	std::vector<Arrival::Member> roster;
	std::map<Player, uint32_t> routes;
	uint32_t host_link = 0;
	std::map<Player, uint32_t> awaiting; // members expected to rejoin after migration
	std::map<Player, std::vector<std::vector<uint8_t>>> held;
	std::vector<std::vector<uint8_t>> pending_up;
	std::vector<std::pair<uint32_t, Player>> early; // rejoins received before noticing old host left
	std::map<uint32_t, Wait> waits;
	uint32_t next_token = 1;
	std::map<uint64_t, Resend> resends;
	struct SeenDatagram {
		uint32_t host;
		uint16_t port;
		uint32_t nonce;
		uint8_t which;
		auto operator<=>(const SeenDatagram&) const = default;
	};
	std::set<SeenDatagram> seen_datagrams;
	std::deque<SeenDatagram> seen_order;
	bool finding = false;

	static thread_local EnetTransport* current;

	EnetTransport(Node& n, const NodeOptions& o) : node(n), opt(o) {
		waker = enet_socket_create(ENET_SOCKET_TYPE_DATAGRAM);
		thread = std::thread([this] { run(); });
	}

	~EnetTransport() override {
		{
			std::lock_guard lk(lock);
			quit = true;
		}
		wake();
		thread.join();
		if (waker != ENET_SOCKET_NULL) enet_socket_destroy(waker);
	}

	uint16_t port() const override { return listen_port.load(); }

	void wake() {
		const uint16_t p = listen_port;
		if (waker == ENET_SOCKET_NULL || !p) {
			changed.notify_all();
			return;
		}
		const auto d = wire::datagram(wire::Datagram::wake, {});
		ENetBuffer b = buffer(d);
		const ENetAddress to = loopback(p);
		enet_socket_send(waker, &to, &b, 1);
		changed.notify_all();
	}

	void post(std::function<void()> fn) {
		{
			std::lock_guard lk(lock);
			commands.push_back(std::move(fn));
		}
		wake();
	}

	template <class F> auto call(F fn) -> decltype(fn()) {
		using R = decltype(fn());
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

	template <class F> bool await(F done, uint32_t ms) {
		const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(ms);
		std::unique_lock lk(lock);
		while (!done()) {
			if (std::chrono::steady_clock::now() >= until) return false;
			changed.wait_for(lk, std::chrono::milliseconds(2));
		}
		return true;
	}

	void hand(Arrival a) { node.arrived(std::move(a)); }

	// -------------------------------------------------- Transport API

	bool start_hosting(Player id, bool can_migrate, const PlayerInfo& info) override {
		return call([&] {
			const bool ok = open_host(opt.port_base, false);
			mode = Mode::hosting;
			self = host_id = id;
			migrate = can_migrate;
			roster = {{id, info, {}}};
			members_known = 1;
			return ok;
		});
	}

	bool start_finding() override {
		return call([this] {
			if (!host && !open_host(0, true)) return false;
			finding = true;
			return true;
		});
	}

	void stop_finding() override {
		post([this] { finding = false; });
	}

	void send_query(std::optional<Address> at, uint32_t nonce, Guid app, std::vector<uint8_t> data) override {
		post([this, at = std::move(at), nonce, app, data = std::move(data)] { query(at, nonce, app, data); });
	}

	void send_answer(Address to, uint32_t nonce, Description d, std::vector<uint8_t> reply) override {
		post([this, to = std::move(to), nonce, d = std::move(d), reply = std::move(reply)] {
			answer(to, nonce, d, reply);
		});
	}

	bool start_join(Address to, std::vector<uint8_t> message) override {
		return call([&] {
			if (!host && !open_host(0, true)) return false;
			Link* l = connect(to);
			if (!l) return false;
			l->joining = true;
			l->to_host = true;
			mode = Mode::joining;
			send(l, message);
			return true;
		});
	}

	void cancel_join() override {
		call([this] {
			for (auto& [id, l] : links)
				if (l->joining) {
					l->joining = false;
					drop(l.get(), true);
					break;
				}
			if (mode == Mode::joining) mode = Mode::idle;
			return true;
		});
	}

	void leave_session(uint32_t wait_ms) override {
		call([this] {
			const bool hosting = mode == Mode::hosting;
			const auto bye = wire::Writer{}.u8(uint8_t(wire::Kind::bye)).b;
			const auto end = wire::Writer{}.u8(uint8_t(wire::Kind::end)).reason(Reason::session_ended).b;
			std::vector<uint32_t> going;
			for (auto& [id, l] : links) {
				if (l->state == Link::State::closing) continue;
				if (hosting && l->accepted) send(l.get(), migrate ? bye : end);
				else if (!hosting && l->to_host) send(l.get(), bye);
				else continue;
				going.push_back(id);
			}
			for (uint32_t id : going) drop(link(id), false);
			if (!going.empty()) PLATFORM_INFO("net%s: leaving the session", tag().c_str());
			mode = Mode::idle;
			roster.clear();
			routes.clear();
			awaiting.clear();
			held.clear();
			members_known = 0;
			return true;
		});
		// Let one loop pass update `closing` before waiting on it.
		call([] { return true; });
		await([this] { return closing == 0; }, wait_ms);
	}

	void send_message(Player from, std::vector<uint8_t> bytes) override {
		post([this, from, bytes = std::move(bytes)] {
			if (mode == Mode::hosting) relay_up(from, bytes);
			else if (Link* l = link(host_link)) send(l, bytes);
			else pending_up.push_back(bytes);
		});
	}

	void send_info(bool hosting, Player id, PlayerInfo info) override {
		post([this, hosting, id, info = std::move(info)] {
			if (hosting) to_members(wire::Writer{}.u8(uint8_t(wire::Kind::info)).u32(id).info(info).b, id);
			else if (Link* l = link(host_link)) send(l, wire::Writer{}.u8(uint8_t(wire::Kind::info)).info(info).b);
		});
	}

	void send_description(Description d) override {
		post([this, d = std::move(d)] {
			migrate = d.migrate_host;
			to_members(wire::Writer{}.u8(uint8_t(wire::Kind::description)).description(d).b, self);
		});
	}

	void refuse_link(uint32_t link_id, std::vector<uint8_t> bytes) override {
		post([this, link_id, bytes = std::move(bytes)] {
			if (Link* l = link(link_id)) {
				send(l, bytes);
				drop(l, false);
			}
		});
	}

	void accept_link(uint32_t link_id, Player id, Arrival::Member entry, std::vector<uint8_t> welcome,
	                 std::vector<uint8_t> joined) override {
		post([this, link_id, id, entry = std::move(entry), welcome = std::move(welcome),
		      joined = std::move(joined)] {
			Link* l = link(link_id);
			to_members(joined, 0);
			roster.push_back(entry);
			members_known = static_cast<uint32_t>(roster.size());
			if (!l) {
				departed(id, Reason::connection_lost);
				return;
			}
			l->accepted = true;
			l->player = id;
			routes[id] = link_id;
			send(l, welcome);
		});
	}

	void sync() override {
		call([] { return true; });
	}

	void sever() override {
		call([this] {
			for (auto& [id, l] : links) {
				l->peer->data = nullptr;
				enet_peer_reset(l->peer);
			}
			links.clear();
			mode = Mode::idle;
			return true;
		});
	}

	bool flush(uint64_t timeout_ms) override {
		const uint32_t token = call([this] { return start_flush(); });
		const bool ok = await([&] { return finished.count(token) > 0; }, static_cast<uint32_t>(timeout_ms));
		post([this, token] {
			waits.erase(token);
			std::lock_guard lk(lock);
			finished.erase(token);
		});
		return ok;
	}

	bool wait_players(uint32_t players, uint64_t timeout_ms, uint32_t& actual) override {
		const bool ok = await([this, players] { return members_known == players; }, static_cast<uint32_t>(timeout_ms));
		actual = members_known.load();
		return ok;
	}

	// ------------------------------------------------- event loop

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

	static int intercept_cb(ENetHost* h, ENetEvent*) { return current ? current->intercept(h) : 0; }

	bool open_host(uint16_t want_base, bool any_port) {
		if (!enet_ready()) return false;
		close_host();
		for (uint16_t k = 0; k < (any_port ? 1 : kPorts); ++k) {
			ENetAddress a{};
			a.host = ENET_HOST_ANY;
			a.port = any_port ? 0 : static_cast<uint16_t>(want_base + k);
			host = enet_host_create(&a, kPeers, wire::kChannels, 0, 0);
			if (host) break;
		}
		if (!host) {
			PLATFORM_WARN("net%s: no port to listen on from %u", tag().c_str(), want_base);
			return false;
		}
		host->intercept = intercept_cb;
		// Raise ENet's 32 MiB defaults to match wire::kMaxPacket.
		host->maximumPacketSize = wire::kMaxPacket;
		host->maximumWaitingData = wire::kMaxPacket;
		listen_port = host->address.port;
		return true;
	}

	void close_host() {
		for (auto& [id, l] : links) l->peer->data = nullptr;
		links.clear();
		seen_datagrams.clear();
		seen_order.clear();
		if (host) enet_host_destroy(host);
		host = nullptr;
		listen_port = 0;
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
		std::span<const uint8_t> payload = bytes;
		wire::Writer probe;
		if (l->joining && l->peer->channelCount == 1 && !bytes.empty() && bytes.front() == uint8_t(wire::Kind::join)) {
			// Protocol v2 hosts read two extra counted strings before checking protocol version.
			probe.u8(uint8_t(wire::Kind::join)).identity(opt.identity).u32(0).u32(0).u8(0);
			payload = probe.b;
		}
		ENetPacket* p = enet_packet_create(payload.data(), payload.size(), ENET_PACKET_FLAG_RELIABLE);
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
		ENetPeer* p = enet_host_connect(host, &a, wire::kChannels, 0);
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

	void gone(Link* l, bool bye) {
		const Reason reason = bye ? Reason::left : Reason::connection_lost;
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

	void departed(Player id, Reason reason) {
		routes.erase(id);
		awaiting.erase(id);
		held.erase(id);
		std::erase_if(roster, [&](const Arrival::Member& m) { return m.id == id; });
		members_known = static_cast<uint32_t>(roster.size());
		to_members(wire::Writer{}.u8(uint8_t(wire::Kind::left)).u32(id).reason(reason).b, 0);
		Arrival a{Arrival::Kind::left};
		a.player = id;
		a.reason = reason;
		hand(std::move(a));
	}

	void lost_host(Player old, Reason reason) {
		std::erase_if(roster, [&](const Arrival::Member& m) { return m.id == old; });
		members_known = static_cast<uint32_t>(roster.size());
		if (!migrate || roster.empty()) {
			mode = Mode::idle;
			roster.clear();
			members_known = 0;
			Arrival a{Arrival::Kind::ended};
			a.reason = reason == Reason::left ? Reason::session_ended : Reason::connection_lost;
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
			PLATFORM_INFO("net%s: the host left; this machine hosts now", tag().c_str());
			for (auto& p : pending_up) relay_up(self, p);
			pending_up.clear();
			for (auto [lid, id] : early) rejoined(link(lid), id);
			early.clear();
			return;
		}
		Address at = next.address;
		Link* nl = connect(at);
		if (!nl) {
			lost_host(next.id, Reason::connection_lost);
			return;
		}
		nl->to_host = true;
		nl->rejoining = true;
		nl->player = next.id;
		host_link = nl->id;
		send(nl, wire::Writer{}.u8(uint8_t(wire::Kind::rejoin)).u32(self).b);
		for (auto& p : pending_up) send(nl, p);
		pending_up.clear();
		PLATFORM_INFO("net%s: the host left; going to the new host at %s:%u", tag().c_str(), at.host.c_str(), at.port);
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

	static bool sound(const Arrival& a) {
		std::set<Player> ids;
		for (const auto& m : a.members)
			if (!m.id || !ids.insert(m.id).second) return false;
		return a.you && a.host && a.you != a.host && ids.count(a.you) && ids.count(a.host);
	}

	// Untrusted peer packets: drop anything malformed or unexpected for the current state.
	void packet(Link* l, std::span<const uint8_t> bytes) {
		wire::Reader r(bytes);
		const auto kind = static_cast<wire::Kind>(r.u8());
		if (!r.ok) return;
		const bool from_host = mode == Mode::member && l->id == host_link && !l->joining;
		switch (kind) {
		case wire::Kind::join: {
			Arrival a{Arrival::Kind::join_request};
			a.identity = r.identity();
			if (!r.ok || l->accepted || l->asked) return;
			const bool both_allow = r.u8() != 0 && opt.allow_uncompared;
			const Result why = a.identity != opt.identity                           ? Result::other_build
			                   : !a.identity.comparable() && !(r.ok && both_allow) ? Result::uncompared_build
			                                                                        : Result::ok;
			if (why != Result::ok) {
				wire::Writer refusal;
				refusal.u8(uint8_t(wire::Kind::refuse)).u32(uint32_t(why)).bytes({}).identity(opt.identity);
				if (a.identity.protocol == 2) refusal.u32(0).u32(0);
				send(l, refusal.b);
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
			migrate = a.description.migrate_host;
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
			const Reason reason = r.reason();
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
			const Reason reason = r.reason();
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
			if (!r.done() || l->accepted || l->rejoin_asked || l->to_host || id == self || !known(id)) return;
			l->rejoin_asked = true;
			if (mode == Mode::member) {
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

	bool record_datagram(const ENetAddress& from, uint32_t nonce, uint8_t which) {
		const SeenDatagram key{from.host, from.port, nonce, which};
		if (!seen_datagrams.insert(key).second) return false;
		seen_order.push_back(key);
		if (seen_order.size() > 1024) {
			seen_datagrams.erase(seen_order.front());
			seen_order.pop_front();
		}
		return true;
	}

	int intercept(ENetHost* h) {
		const uint8_t* d = h->receivedData;
		const size_t n = h->receivedDataLength;
		if (n < 4 || std::memcmp(d, wire::kMagic, 4) != 0) return 0;
		wire::Reader r({d + 4, n - 4});
		const uint32_t protocol = r.u32();
		const auto kind = static_cast<wire::Datagram>(r.u8());
		if (!r.ok || protocol != wire::kProtocol) return 1;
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
			if (ack && !record_datagram(from, a.nonce, 0)) break;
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
			if (ack && !record_datagram(from, a.nonce, 1)) break;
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
		raw(to, wire::datagram(wire::Datagram::ack, wire::Writer{}.u32(nonce).u8(which).b));
	}

	void raw(const ENetAddress& to, const std::vector<uint8_t>& d) {
		if (!host) return;
		ENetBuffer b = buffer(d);
		enet_socket_send(host->socket, &to, &b, 1);
	}

	void reliable_raw(const ENetAddress& to, const std::vector<uint8_t>& d, uint32_t nonce, uint8_t which) {
		raw(to, d);
		const uint32_t t = now_ms();
		resends[uint64_t{nonce} << 8 | which | uint64_t{to.port} << 40] = {to, d, t + kResendMs, t + kGiveUpMs};
	}

	void query(const std::optional<Address>& at, uint32_t nonce, const Guid& app, const std::vector<uint8_t>& data) {
		if (!host) return;
		const bool acked = opt.gated;
		const auto d = wire::datagram(wire::Datagram::query, wire::Writer{}.u32(nonce).u8(acked).guid(app).bytes(data).b);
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
			// Deterministic mode queries only hosts registered in lan_dir.
			if (opt.lan_dir.empty()) return;
			std::error_code ec;
			std::vector<uint16_t> ports;
			for (const auto& e : std::filesystem::directory_iterator(opt.lan_dir, ec)) {
				const std::string name = e.path().filename().string();
				const unsigned long p = std::strtoul(name.c_str(), nullptr, 10);
				if (p && p < 65536 && p != listen_port) ports.push_back(static_cast<uint16_t>(p));
			}
			std::sort(ports.begin(), ports.end());
			for (uint16_t p : ports) reliable_raw(loopback(p), d, nonce, 0);
			return;
		}
		for (ENetAddress a : search_addresses())
			for (uint16_t k = 0; k < kPorts; ++k) {
				a.port = static_cast<uint16_t>(opt.port_base + k);
				if (a.port == listen_port && a.host == loopback(0).host) continue;
				raw(a, d);
			}
	}

	void answer(const Address& to, uint32_t nonce, const Description& d, const std::vector<uint8_t>& data) {
		ENetAddress a{};
		if (enet_address_set_host_ip(&a, to.host.c_str()) != 0) return;
		a.port = to.port;
		const auto bytes =
		    wire::datagram(wire::Datagram::answer, wire::Writer{}.u32(nonce).u8(opt.gated).description(d).bytes(data).b);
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
		for (Player id : late) departed(id, Reason::connection_lost);
		std::vector<uint32_t> done;
		for (auto it = waits.begin(); it != waits.end();) {
			Wait& w = it->second;
			if (!w.links.empty() || (w.local && (!resends.empty() || !awaiting.empty()))) {
				++it;
				continue;
			}
			if (w.origin) {
				if (Link* o = link(w.origin))
					send(o, wire::Writer{}.u8(uint8_t(wire::Kind::flushed)).u32(w.origin_token).b);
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

	uint32_t start_flush() {
		const uint32_t token = next_token++;
		Wait w;
		w.local = true;
		for (auto& [id, l] : links) {
			// A closing link completes when ENet finishes its disconnect handshake.
			w.links.insert(id);
			if (l->state != Link::State::closing)
				send(l.get(), wire::Writer{}.u8(uint8_t(wire::Kind::flush)).u32(token).b);
		}
		waits[token] = std::move(w);
		return token;
	}
};

thread_local EnetTransport* EnetTransport::current = nullptr;

} // namespace

std::unique_ptr<Transport> make_transport(Node& node, const NodeOptions& options) {
	return std::make_unique<EnetTransport>(node, options);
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

} // namespace platform::net
