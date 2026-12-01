// Standalone checks of the network session (platform/net.h) and its backend,
// several machines' nodes (platform/src/net_node.h) in one process over
// 127.0.0.1: what each call returns and which events reach each listener, and
// when. Run with `ctest --test-dir build`, which sets CIV3R_DETERMINISTIC=1,
// so that the clock moves only when the test moves it and what a node sends
// reaches another only through flush() and take(), as between the steps of a
// scripted session.

#include "net_node.h"
#include "net_wire.h"

#include "platform/clock.h"
#include "platform/host/net.h"
#include "platform/net.h"

#include <enet/enet.h>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#ifndef _WIN32
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#endif

using namespace platform::net;
namespace hn = platform::host::net;

static int g_fail = 0;
#define CHECK(cond)                                                     \
	do {                                                                \
		if (!(cond)) {                                                  \
			++g_fail;                                                   \
			std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
		}                                                               \
	} while (0)

// Records what it hears, and what its node told it at the time.
struct Recorder : Listener {
	Node* node = nullptr;
	std::vector<Event> events;
	std::vector<bool> info_then; // player_info(e.player) answered during the event
	std::vector<uint8_t> reply;  // sent back to everyone on each message, if not empty
	bool accept = true;
	std::vector<uint8_t> join_reply, find_reply;
	std::vector<std::vector<uint8_t>> join_data;
	int found_queries = 0;
	void event(const Event& e) override {
		events.push_back(e);
		info_then.push_back(node->player_info(e.player).has_value());
		if (e.kind == Event::Kind::received && !reply.empty()) node->send(everyone, reply, true);
	}
	Answer join_query(std::span<const uint8_t> data) override {
		join_data.emplace_back(data.begin(), data.end());
		return {accept, join_reply};
	}
	Answer find_query(std::span<const uint8_t>) override {
		++found_queries;
		return {true, find_reply};
	}
	size_t count(Event::Kind k) const {
		size_t n = 0;
		for (const auto& e : events) n += e.kind == k;
		return n;
	}
	const Event* last(Event::Kind k) const {
		for (auto it = events.rbegin(); it != events.rend(); ++it)
			if (it->kind == k) return &*it;
		return nullptr;
	}
	void clear() {
		events.clear();
		info_then.clear();
	}
};

static std::vector<uint8_t> bytes(const char* s) { return {s, s + std::string(s).size()}; }

static std::string g_lan;

// The tests' ports lie in a window of 1000 from 10000, shifted by this run's
// window: runs of the tests in several build trees at once each hold a window
// of their own, by an flock on its file, which the system lets go of however
// the run ends. The windows stay below the multiplayer sessions' ports
// (20000..32767) and below Linux/macOS/Windows ephemeral ports (32768..65535).
static constexpr uint16_t kTestPortOrigin = 47100;
static constexpr uint16_t kTestPortBase = 10000;
static uint16_t g_window = 0;

static uint16_t port(uint16_t p) {
	return static_cast<uint16_t>(kTestPortBase + (p - kTestPortOrigin) + g_window);
}

static void claim_window() {
#ifndef _WIN32
	constexpr int kWindows = 10;
	const auto dir = std::filesystem::temp_directory_path();
	for (int pass = 0; pass < 2; ++pass) {
		for (int k = 0; k < kWindows; ++k) {
			const auto file = dir / ("civ3r-net-test-" + std::to_string(getuid()) + "-" + std::to_string(k) + ".lock");
			const int fd = open(file.c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0600);
			if (fd < 0) continue;
			// The first pass takes a free window; the second waits for the first window.
			if (flock(fd, pass == 0 ? LOCK_EX | LOCK_NB : LOCK_EX) == 0) {
				g_window = static_cast<uint16_t>(k * 1000);
				return;
			}
			close(fd);
			if (pass == 1) break;
		}
	}
#endif
}

// A machine: its node, the listener its game would be, and a port base of
// its own (another run of these tests may hold the ports next to it).
struct Machine {
	Recorder r;
	Node node;
	Machine(const char* name, uint16_t base, hn::Identity id = hn::identity(), bool gated = true, bool allow = false)
		: node([&] {
			  NodeOptions o;
			  o.port_base = base;
			  o.lan_dir = g_lan;
			  o.timeout_ms = 500;
			  o.gated = gated;
			  o.identity = id;
			  o.allow_uncompared = allow;
			  o.name = name;
			  return o;
		  }()) {
		r.node = &node;
		node.start(&r);
	}
	// A step's end and the next one's start, as the harness steps machines.
	bool flush() {
		std::string error;
		const bool ok = node.flush(5000, error);
		if (!ok) std::printf("flush: %s\n", error.c_str());
		return ok;
	}
	void step() {
		node.take();
		node.dispatch();
	}
	Address at() { return {"127.0.0.1", node.port()}; }
};

static Description game(const char* name, uint32_t max = 8, bool migrate_host = true) {
	Description d;
	d.migrate_host = migrate_host;
	d.max_players = max;
	d.name = name;
	d.application[0] = 0x3c;
	return d;
}

static PlayerInfo named(const char* name) {
	PlayerInfo i;
	i.name = name;
	return i;
}

// The host accepts `j`: j's join reaches it, its answer reaches j.
static void admit(Machine& host, Machine& j, const char* name, std::vector<Machine*> others = {}) {
	CHECK(j.node.join(host.at(), named(name), bytes("Firaxis"), false) == Result::pending);
	CHECK(j.flush());
	host.step();
	CHECK(host.flush());
	j.step();
	for (Machine* o : others) o->step();
}

static void not_started() {
	Node n{NodeOptions{}};
	CHECK(n.host({}, {}) == Result::not_started);
	CHECK(n.send(everyone, bytes("x"), true) == Result::not_started);
	CHECK(n.players().empty());
	CHECK(!n.description());
}

static void hosting_alone() {
	Machine a("alone", port(47100));
	Recorder& r = a.r;
	Node& n = a.node;
	CHECK(n.start(&r) == Result::already_started);
	CHECK(n.send(everyone, bytes("x"), true) == Result::no_session);

	PlayerInfo me = named("Player");
	CHECK(n.set_local_info(me) == Result::ok);
	Description d = game("Player's_Game");
	d.players = 99; // ignored
	CHECK(n.host(d, me) == Result::ok);
	CHECK(n.port() >= port(47100) && n.port() < port(47116));
	// The local player's creation reached the listener before host() returned,
	// with its information already there to ask for.
	CHECK(r.events.size() == 1 && r.events[0].kind == Event::Kind::player_created);
	CHECK(r.info_then.size() == 1 && r.info_then[0]);
	const Player local = r.events[0].player;
	CHECK(local == 1);
	CHECK(n.players() == std::vector<Player>{local});
	const auto info = n.player_info(local);
	CHECK(info && info->name == "Player" && info->local && info->host);
	CHECK(!n.player_info(local + 1));
	CHECK(n.host(d, me) == Result::in_session);
	CHECK(!n.host_addresses().empty() && n.host_addresses()[0].port == n.port());

	const auto got = n.description();
	CHECK(got && got->name == "Player's_Game" && got->max_players == 8 && got->players == 1);
	CHECK(got && got->instance != Guid{});

	me.name = "Renamed";
	CHECK(n.set_local_info(me) == Result::ok);
	CHECK(n.player_info(local)->name == "Renamed" && n.player_info(local)->host);

	CHECK(n.find_hosts(Guid{}, std::nullopt, {}) == Result::pending);
	n.stop_finding();
	CHECK(n.join({"127.0.0.1", 1}, me, {}, false) == Result::in_session);

	// Messages wait for dispatch(), in order. One to everyone reaches the
	// local player unless it asks for no loopback; one to the local player
	// reaches it; one to a player not in the session is refused.
	r.clear();
	CHECK(n.send(everyone, bytes("all"), true) == Result::ok);
	CHECK(n.send(everyone, bytes("quiet"), false) == Result::ok);
	CHECK(n.send(local, bytes("self"), true) == Result::ok);
	CHECK(n.send(local + 7, bytes("nobody"), true) == Result::no_player);
	CHECK(r.events.empty());
	n.dispatch();
	CHECK(r.events.size() == 2);
	if (r.events.size() == 2) {
		CHECK(r.events[0].kind == Event::Kind::received && r.events[0].player == local &&
		      r.events[0].data == bytes("all"));
		CHECK(r.events[1].data == bytes("self"));
	}

	// What the listener sends during dispatch() waits for the next one, so a
	// reply to every message ends.
	r.clear();
	r.reply = bytes("again");
	CHECK(n.send(everyone, bytes("ping"), true) == Result::ok);
	n.dispatch();
	CHECK(r.events.size() == 1);
	n.dispatch();
	CHECK(r.events.size() == 2 && r.events.back().data == bytes("again"));
	r.reply.clear();
	n.dispatch();
	r.clear();

	d.name = "Other";
	CHECK(n.set_description(d) == Result::ok);
	CHECK(n.description()->name == "Other" && n.description()->instance == got->instance);
	n.dispatch();
	CHECK(r.events.size() == 1 && r.events[0].kind == Event::Kind::description_changed);
	r.clear();

	// Leaving destroys the local player before leave() returns, with its
	// information still there during the event, and drops what was queued.
	CHECK(n.send(everyone, bytes("late"), true) == Result::ok);
	CHECK(n.leave() == Result::ok);
	CHECK(r.events.size() == 1 && r.events[0].kind == Event::Kind::player_destroyed &&
	      r.events[0].player == local && r.events[0].reason == Reason::left);
	CHECK(r.info_then.size() == 1 && r.info_then[0]);
	n.dispatch();
	CHECK(r.events.size() == 1);
	CHECK(n.players().empty() && !n.description());
	CHECK(n.leave() == Result::no_session);

	// Ids count from 1 again for each start, and stopping leaves without events.
	n.stop();
	CHECK(n.start(&r) == Result::ok);
	r.clear();
	CHECK(n.host({}, me) == Result::ok);
	CHECK(r.events.size() == 1 && r.events[0].player == 1);
	n.stop();
	CHECK(r.events.size() == 1);
	CHECK(n.players().empty());
}

static void join_fails() {
	Machine j("nobody's", port(47140));
	PlayerInfo me = named("Joiner");
	// Nothing listens there: the link is lost at its timeout, and the failure
	// is due no sooner than DirectPlay would give up.
	CHECK(j.node.join({"127.0.0.1", port(47139)}, me, bytes("Firaxis"), false) == Result::pending);
	CHECK(j.flush());
	j.step();
	CHECK(j.r.events.empty());
	const uint64_t due = j.node.next_due_us();
	CHECK(due != UINT64_MAX && due > platform::clock::now_us());
	platform::clock::advance_us(due - platform::clock::now_us());
	j.node.dispatch();
	CHECK(j.r.events.size() == 1 && j.r.events[0].kind == Event::Kind::join_result &&
	      j.r.events[0].result == Result::no_response);
	CHECK(j.node.next_due_us() == UINT64_MAX);
	j.r.clear();

	// Stopping the join: its result is due at once, cancelled.
	CHECK(j.node.join({"127.0.0.1", port(47139)}, me, {}, false) == Result::pending);
	j.node.stop_joining();
	j.node.dispatch();
	CHECK(j.r.events.size() == 1 && j.r.events[0].result == Result::cancelled);
	CHECK(j.flush());
}

static void session() {
	Machine a("host", port(47160)), b("b", port(47180)), c("c", port(47200));
	a.r.join_reply = bytes("come in");
	CHECK(a.node.host(game("Game"), named("Alice")) == Result::ok);
	a.r.clear();

	// B joins: the host's game is asked, then B hears of every player, itself
	// last, before its join_result, and the host of B.
	admit(a, b, "Bob");
	CHECK(a.r.join_data.size() == 1 && a.r.join_data[0] == bytes("Firaxis"));
	CHECK(a.r.events.size() == 1 && a.r.events[0].kind == Event::Kind::player_created && a.r.events[0].player == 2);
	CHECK(a.r.info_then[0]);
	CHECK(b.r.events.size() == 3);
	if (b.r.events.size() == 3) {
		CHECK(b.r.events[0].kind == Event::Kind::player_created && b.r.events[0].player == 1);
		CHECK(b.r.events[1].kind == Event::Kind::player_created && b.r.events[1].player == 2);
		CHECK(b.r.events[2].kind == Event::Kind::join_result && b.r.events[2].result == Result::ok &&
		      b.r.events[2].data == bytes("come in"));
	}
	CHECK(b.node.players() == (std::vector<Player>{1, 2}));
	CHECK(b.node.player_info(1)->host && !b.node.player_info(1)->local && b.node.player_info(1)->name == "Alice");
	CHECK(b.node.player_info(2)->local && !b.node.player_info(2)->host && b.node.player_info(2)->name == "Bob");
	CHECK(a.node.player_info(2)->name == "Bob" && !a.node.player_info(2)->local);
	CHECK(b.node.description()->name == "Game" && b.node.description()->players == 2);

	// C joins: B hears of it from the host.
	admit(a, c, "Carol", {&b});
	CHECK(c.r.count(Event::Kind::player_created) == 3 && c.r.last(Event::Kind::join_result)->result == Result::ok);
	CHECK(b.r.last(Event::Kind::player_created)->player == 3);
	CHECK(a.node.players() == (std::vector<Player>{1, 2, 3}));
	a.r.clear(), b.r.clear(), c.r.clear();

	// Messages, in order, a large one among them, and to one player: B's to C
	// passes the host's transport while the host's game does not run.
	std::vector<uint8_t> big(3 << 20);
	for (size_t i = 0; i < big.size(); ++i) big[i] = static_cast<uint8_t>(i * 7);
	CHECK(b.node.send(everyone, bytes("one"), true) == Result::ok);
	CHECK(b.node.send(everyone, big, false) == Result::ok);
	CHECK(b.node.send(3, bytes("to c"), true) == Result::ok);
	CHECK(b.node.send(9, bytes("nobody"), true) == Result::no_player);
	CHECK(b.flush());
	c.step();
	CHECK(c.r.events.size() == 3);
	if (c.r.events.size() == 3) {
		CHECK(c.r.events[0].player == 2 && c.r.events[0].data == bytes("one"));
		CHECK(c.r.events[1].data == big);
		CHECK(c.r.events[2].data == bytes("to c"));
	}
	b.step();
	CHECK(b.r.events.size() == 1 && b.r.events[0].data == bytes("one"));
	a.step();
	CHECK(a.r.events.size() == 2 && a.r.events[1].data == big);
	a.r.clear(), b.r.clear(), c.r.clear();

	// What arrived after a step began waits for the next.
	CHECK(a.node.send(2, bytes("later"), true) == Result::ok);
	CHECK(a.flush());
	b.node.dispatch();
	CHECK(b.r.events.empty());
	b.step();
	CHECK(b.r.events.size() == 1 && b.r.events[0].player == 1);
	b.r.clear();

	// A renamed player is renamed on the others.
	CHECK(c.node.set_local_info(named("Caroline")) == Result::ok);
	CHECK(c.flush());
	a.step(), b.step();
	CHECK(a.node.player_info(3)->name == "Caroline" && b.node.player_info(3)->name == "Caroline");

	// C leaves: its players go before leave() returns; the others hear of it.
	c.r.clear();
	CHECK(c.node.leave() == Result::ok);
	CHECK(c.r.count(Event::Kind::player_destroyed) == 3 && c.node.players().empty());
	CHECK(c.flush());
	a.step();
	CHECK(a.r.last(Event::Kind::player_destroyed) && a.r.last(Event::Kind::player_destroyed)->player == 3 &&
	      a.r.last(Event::Kind::player_destroyed)->reason == Reason::left);
	CHECK(a.r.info_then.back());
	CHECK(a.flush());
	b.step();
	CHECK(b.r.last(Event::Kind::player_destroyed)->player == 3 && b.node.players() == (std::vector<Player>{1, 2}));

	// A machine that joins later takes the next id.
	Machine d("d", port(47220));
	admit(a, d, "Dave", {&b});
	CHECK(d.node.players() == (std::vector<Player>{1, 2, 4}));

	// D's network goes: the host notices at the link's timeout, and so do
	// the others, through it.
	d.node.sever();
	std::string error;
	CHECK(a.node.wait_players(2, 5000, error));
	a.step();
	CHECK(a.r.last(Event::Kind::player_destroyed)->player == 4 &&
	      a.r.last(Event::Kind::player_destroyed)->reason == Reason::connection_lost);
	CHECK(a.flush());
	b.step();
	CHECK(b.r.last(Event::Kind::player_destroyed)->player == 4 && b.node.players() == (std::vector<Player>{1, 2}));
}

static void refusals() {
	Machine a("host", port(47240)), b("b", port(47260));
	CHECK(a.node.host(game("Small", 2), named("Alice")) == Result::ok);
	// The game's handler refuses, with its reply.
	a.r.accept = false;
	a.r.join_reply = bytes("go away");
	admit(a, b, "Bob");
	CHECK(b.r.events.size() == 1 && b.r.events[0].kind == Event::Kind::join_result &&
	      b.r.events[0].result == Result::not_allowed && b.r.events[0].data == bytes("go away"));
	CHECK(a.node.players().size() == 1);
	// A full session: the handler isn't asked.
	a.r.accept = true;
	b.r.clear();
	admit(a, b, "Bob");
	CHECK(b.r.last(Event::Kind::join_result)->result == Result::ok);
	Machine c("c", port(47280));
	const size_t asked = a.r.join_data.size();
	admit(a, c, "Carol", {&b});
	CHECK(c.r.last(Event::Kind::join_result)->result == Result::session_full);
	CHECK(a.r.join_data.size() == asked);

	// Another build: refused by the host's transport, and both are told why.
	hn::Identity other = hn::identity();
	other.inputs_key = "0123456789abcdef0123456789abcdef01234567";
	Machine e("other build", port(47300), other);
	Machine f("host 2", port(47320));
	CHECK(f.node.host(game("Game"), named("Fran")) == Result::ok);
	admit(f, e, "Eve");
	CHECK(e.r.last(Event::Kind::join_result) && e.r.last(Event::Kind::join_result)->result == Result::other_build);
	CHECK(f.node.players().size() == 1 && f.r.join_data.empty());
	const auto said_e = e.node.told(), said_f = f.node.told();
	CHECK(said_e.size() == 1 && said_e[0].find("host runs another build") != std::string::npos &&
	      said_e[0].find(hn::identity().inputs_key) != std::string::npos &&
	      said_e[0].find("other source code") != std::string::npos);
	CHECK(said_f.size() == 1 && said_f[0].find("another build") != std::string::npos &&
	      said_f[0].find(other.inputs_key) != std::string::npos);
	// Told once: the game's join tries again and again.
	e.r.clear();
	admit(f, e, "Eve");
	CHECK(e.r.last(Event::Kind::join_result)->result == Result::other_build && e.node.told().size() == 1);
	CHECK(f.node.told().size() == 1);
	CHECK(hn::identity_differences(other, other, true).empty());
}

// Builds whose inputs key could not be taken (no bash or git where they were
// made) can't be told apart: a host refuses one unless both players allow it,
// and both are told why.
static void uncompared() {
	hn::Identity unknown = hn::identity();
	unknown.inputs_key = "unknown";
	CHECK(!unknown.comparable() && hn::identity().comparable());
	{
		Machine h("uncompared host", port(47740), unknown), j("uncompared joiner", port(47760), unknown);
		CHECK(h.node.host(game("Game"), named("Hana")) == Result::ok);
		admit(h, j, "Jo");
		CHECK(j.r.last(Event::Kind::join_result) &&
		      j.r.last(Event::Kind::join_result)->result == Result::uncompared_build);
		CHECK(h.node.players().size() == 1 && h.r.join_data.empty());
		const auto said_j = j.node.told(), said_h = h.node.told();
		CHECK(said_j.size() == 1 && said_j[0].find("can't be compared") != std::string::npos &&
		      said_j[0].find("AllowUncomparedBuilds=1") != std::string::npos);
		CHECK(said_h.size() == 1 && said_h[0].find("turned away") != std::string::npos &&
		      said_h[0].find("AllowUncomparedBuilds=1") != std::string::npos);
	}
	{
		// The host allows it, the joiner doesn't: refused all the same.
		Machine h("allowing host", port(47780), unknown, true, true), j("unwilling joiner", port(47800), unknown);
		CHECK(h.node.host(game("Game"), named("Hana")) == Result::ok);
		admit(h, j, "Jo");
		CHECK(j.r.last(Event::Kind::join_result) &&
		      j.r.last(Event::Kind::join_result)->result == Result::uncompared_build);
		CHECK(h.node.players().size() == 1);
	}
	{
		// Both allow it.
		Machine h("allowing host", port(47820), unknown, true, true), j("allowing joiner", port(47840), unknown, true, true);
		CHECK(h.node.host(game("Game"), named("Hana")) == Result::ok);
		admit(h, j, "Jo");
		CHECK(j.r.last(Event::Kind::join_result) && j.r.last(Event::Kind::join_result)->result == Result::ok);
		CHECK(h.node.players().size() == 2 && h.r.join_data.size() == 1);
	}
	{
		// A build with the key and one without are other builds, allowed or not.
		Machine h("keyed host", port(47860), hn::identity(), true, true), j("unkeyed joiner", port(47880), unknown, true, true);
		CHECK(h.node.host(game("Game"), named("Hana")) == Result::ok);
		admit(h, j, "Jo");
		CHECK(j.r.last(Event::Kind::join_result) && j.r.last(Event::Kind::join_result)->result == Result::other_build);
		const auto said = j.node.told();
		CHECK(said.size() == 1 && said[0].find("knows the source code it was made from, and this one doesn't") !=
		                              std::string::npos);
	}
}

// ------------------------------------------------------- malformed input

namespace w = platform::net::wire;

static std::vector<uint8_t> operator+(std::vector<uint8_t> a, const std::vector<uint8_t>& b) {
	a.insert(a.end(), b.begin(), b.end());
	return a;
}
static w::Writer kind(w::Kind k) { return std::move(w::Writer{}.u8(uint8_t(k))); }

// A machine that speaks the protocol by hand, on ENet's link: whatever it is
// told to send, to a node that listens at `port`; or, as a host of its own at
// `port`, to the node that joins it. Its ENet host runs on a thread of its
// own, so that its link stays up while the test waits on a node, and it
// answers a flush as a transport does.
struct Raw {
	ENetHost* h = nullptr;
	ENetPeer* p = nullptr;
	std::thread thread;
	std::mutex lock;
	std::condition_variable changed;
	std::vector<std::vector<uint8_t>> out, got;
	bool quit = false;
	uint32_t token = 7000;
	explicit Raw(uint16_t port, bool listen = false) {
		enet_initialize();
		ENetAddress a{};
		enet_address_set_host_ip(&a, "127.0.0.1");
		a.port = port;
		h = listen ? enet_host_create(&a, 4, w::kChannels, 0, 0) : enet_host_create(nullptr, 1, w::kChannels, 0, 0);
		CHECK(h != nullptr);
		if (!h) return;
		if (!listen) p = enet_host_connect(h, &a, w::kChannels, 0);
		thread = std::thread([this] { run(); });
		if (!listen) CHECK(await([&] { return connected; }));
	}
	~Raw() {
		{
			std::lock_guard lk(lock);
			quit = true;
		}
		if (thread.joinable()) thread.join();
		if (p) enet_peer_reset(p);
		if (h) enet_host_destroy(h);
	}
	bool connected = false;
	void run() {
		for (;;) {
			std::vector<std::vector<uint8_t>> todo;
			{
				std::lock_guard lk(lock);
				if (quit) return;
				todo.swap(out);
			}
			for (const auto& b : todo) {
				ENetPacket* pk = enet_packet_create(b.data(), b.size(), ENET_PACKET_FLAG_RELIABLE);
				if (!p || enet_peer_send(p, 0, pk) != 0) enet_packet_destroy(pk);
			}
			ENetEvent ev;
			while (enet_host_service(h, &ev, 2) > 0) {
				std::lock_guard lk(lock);
				if (ev.type == ENET_EVENT_TYPE_CONNECT) {
					p = ev.peer;
					connected = true;
				} else if (ev.type == ENET_EVENT_TYPE_RECEIVE) {
					std::vector<uint8_t> b(ev.packet->data, ev.packet->data + ev.packet->dataLength);
					enet_packet_destroy(ev.packet);
					w::Reader r(b);
					if (r.u8() == uint8_t(w::Kind::flush)) {
						const uint32_t t = r.u32();
						if (r.done()) out.push_back(w::Writer{}.u8(uint8_t(w::Kind::flushed)).u32(t).b);
					}
					got.push_back(std::move(b));
				}
				changed.notify_all();
			}
		}
	}
	template <class F> bool await(F done) {
		std::unique_lock lk(lock);
		return changed.wait_for(lk, std::chrono::seconds(3), done);
	}
	void send(const std::vector<uint8_t>& b) {
		std::lock_guard lk(lock);
		out.push_back(b);
	}
	bool has(uint8_t kind_byte) {
		std::lock_guard lk(lock);
		return std::any_of(got.begin(), got.end(), [&](const auto& b) { return !b.empty() && b[0] == kind_byte; });
	}
	// A host's: until a node has joined and its join has come.
	bool accept() { return await([&] { return std::any_of(got.begin(), got.end(), [](const auto& b) {
		return !b.empty() && b[0] == uint8_t(w::Kind::join);
	}); }); }
	// Until the node's transport has read all that was sent before: its
	// answer to a flush follows it on the link.
	bool sync() {
		const uint32_t t = ++token;
		const auto want = w::Writer{}.u8(uint8_t(w::Kind::flushed)).u32(t).b;
		send(w::Writer{}.u8(uint8_t(w::Kind::flush)).u32(t).b);
		return await([&] { return std::find(got.begin(), got.end(), want) != got.end(); });
	}
};

static w::Writer identity_of(const hn::Identity& id) { return std::move(w::Writer{}.identity(id)); }

// What a reader takes: nothing past the end, no length past its ceiling, and
// no allocation from a length alone.
static void reader_bounds() {
	{
		w::Reader r({});
		CHECK(r.u8() == 0 && !r.ok && !r.done());
	}
	{
		const auto b = w::Writer{}.u32(5).u8(1).u8(2).b; // a length of 5 with 2 bytes
		w::Reader r(b);
		CHECK(r.bytes().empty() && !r.ok);
	}
	{
		const auto b = w::Writer{}.u32(0xffffffffu).b;
		w::Reader r(b);
		CHECK(r.bytes().empty() && !r.ok);
		w::Reader s(b);
		CHECK(s.str(w::kMaxText).empty() && !s.ok);
	}
	{
		// Within the packet but past the ceiling.
		std::vector<uint8_t> big(w::kMaxShort + 1, 'k');
		const auto b = w::Writer{}.bytes(big).b;
		w::Reader r(b);
		CHECK(r.str().empty() && !r.ok);
		w::Reader s(b);
		CHECK(s.bytes().size() == big.size() && s.done());
	}
	{
		// A name's bytes go as they are, NULs and bytes past 0x7f included.
		const std::string name("N\xe9\x80\0\xff", 5);
		const auto a = w::Writer{}.info(PlayerInfo{name, {}}).b;
		w::Reader q(a);
		CHECK(q.info().name == name && q.done());
		const auto b = w::Writer{}.str(std::string(w::kMaxText + 1, 'n')).b;
		w::Reader r(b);
		CHECK(r.str(w::kMaxText).empty() && !r.ok);
	}
	{
		PlayerInfo i = named("Bob");
		i.data.assign(w::kMaxBlob + 1, 0);
		const auto b = w::Writer{}.info(i).b;
		w::Reader r(b);
		r.info();
		CHECK(!r.ok && !w::fits(i));
		Description d = game("Game");
		CHECK(w::fits(d));
		d.password = std::string(w::kMaxText + 1, 'p');
		CHECK(!w::fits(d));
	}
	{
		const auto b = w::Writer{}.u8(1).u8(2).b;
		w::Reader r(b);
		r.u8();
		CHECK(r.ok && !r.done());
	}
	{
		auto b = w::Writer{}.description(game("Game")).b;
		b[0] = 2; // migrate_host's byte
		w::Reader r(b);
		r.description();
		CHECK(!r.ok);
		const auto c = w::Writer{}.u8(3).b;
		w::Reader s(c);
		s.reason();
		CHECK(!s.ok);
	}
	// What this machine would send that others would refuse, it refuses.
	Machine a("ceilings", port(47600));
	PlayerInfo long_name = named("");
	long_name.name.assign(w::kMaxText + 1, 'x');
	CHECK(a.node.set_local_info(long_name) == Result::not_allowed);
	CHECK(a.node.host(game("Game"), long_name) == Result::not_allowed);
	CHECK(a.node.host(game("Game"), named("Alice")) == Result::ok);
	std::vector<uint8_t> huge(size_t{w::kMaxMessage} + 1);
	CHECK(a.node.send(everyone, huge, true) == Result::not_allowed);
}

// A host's transport, sent nonsense on a link: what is malformed, of a kind
// it does not expect from a stranger, or names no member, changes nothing,
// and the session goes on.
static void malformed_to_host() {
	Machine a("host", port(47620)), b("b", port(47640));
	CHECK(a.node.host(game("Game"), named("Alice")) == Result::ok);
	const Player alice = a.node.players()[0];
	a.r.clear();
	Raw x(a.node.port());
	const hn::Identity me = hn::identity();
	PlayerInfo long_name = named("");
	long_name.name.assign(w::kMaxText + 1, 'x');
	const std::vector<std::vector<uint8_t>> nonsense = {
		{},
		{200},
		kind(w::Kind::join).b,
		kind(w::Kind::join).u32(me.protocol).u32(40).b, // the identity cut short
		kind(w::Kind::join).b + identity_of(me).b,      // no flag, info or data
		kind(w::Kind::join).b + identity_of(me).u8(0).info(named("Mallory")).u32(0xffffffffu).b,
		kind(w::Kind::join).b + identity_of(me).u8(0).info(long_name).bytes({}).b,
		kind(w::Kind::join).b + identity_of(me).u8(0).info(named("Mallory")).bytes({}).u8(0).b, // a byte too many
		kind(w::Kind::welcome).u32(9).u32(alice).b,
		kind(w::Kind::refuse).u32(1).bytes({}).b + identity_of(me).b,
		kind(w::Kind::joined).u32(9).info(named("Mallory")).address({"1.2.3.4", 1}).b,
		kind(w::Kind::left).u32(alice).reason(Reason::left).b,
		kind(w::Kind::send).u32(everyone).bytes(bytes("before joining")).b,
		kind(w::Kind::deliver).u32(alice).bytes(bytes("forged")).b,
		kind(w::Kind::info).info(named("Mallory")).b,
		kind(w::Kind::description).description(game("Mallory's")).b,
		kind(w::Kind::end).reason(Reason::session_ended).b,
		kind(w::Kind::rejoin).u32(alice).b,
		kind(w::Kind::rejoin).u32(77).b,
		kind(w::Kind::flushed).u32(12345).b,
		kind(w::Kind::flush).b,
	};
	for (const auto& n : nonsense) x.send(n);
	CHECK(x.sync());
	a.step();
	CHECK(a.r.events.empty() && a.r.join_data.empty() && a.node.players().size() == 1);

	// Two joins on one link: the game is asked once, and one player joins.
	const auto join = kind(w::Kind::join).b + identity_of(me).u8(0).info(named("Xavier")).bytes(bytes("Firaxis")).b;
	x.send(join);
	x.send(join);
	CHECK(x.sync());
	a.step();
	CHECK(a.r.join_data.size() == 1 && a.node.players().size() == 2);
	CHECK(a.flush());
	CHECK(x.has(uint8_t(w::Kind::welcome)));
	const Player xavier = a.node.players()[1];
	admit(a, b, "Bob");
	CHECK(a.node.players().size() == 3);
	a.r.clear(), b.r.clear();

	// A member's sends to no member, cut short, or of a kind only a host
	// sends: nothing reaches anyone.
	x.send(kind(w::Kind::send).u32(99).bytes(bytes("to nobody")).b);
	x.send(kind(w::Kind::send).u32(everyone).u32(100).u8(1).b);
	x.send(kind(w::Kind::send).u32(everyone).bytes(bytes("x")).u8(0).b);
	x.send(kind(w::Kind::info).info(long_name).b);
	x.send(kind(w::Kind::left).u32(alice).reason(Reason::left).b);
	x.send(kind(w::Kind::joined).u32(50).info(named("Ghost")).address({"1.2.3.4", 1}).b);
	x.send(kind(w::Kind::end).reason(Reason::session_ended).b);
	x.send(kind(w::Kind::rejoin).u32(xavier).b);
	CHECK(x.sync());
	CHECK(a.flush());
	a.step();
	b.step();
	CHECK(a.r.events.empty() && b.r.events.empty());
	CHECK(a.node.players().size() == 3 && b.node.players().size() == 3);

	// The session goes on.
	x.send(kind(w::Kind::send).u32(everyone).bytes(bytes("fine")).b);
	CHECK(x.sync());
	a.step();
	CHECK(a.flush());
	b.step();
	const Event* got_a = a.r.last(Event::Kind::received);
	const Event* got_b = b.r.last(Event::Kind::received);
	CHECK(got_a && got_a->player == xavier && got_a->data == bytes("fine"));
	CHECK(got_b && got_b->player == xavier && got_b->data == bytes("fine"));
	CHECK(b.node.send(everyone, bytes("still here"), false) == Result::ok);
	CHECK(b.flush());
	a.step();
	CHECK(a.r.last(Event::Kind::received)->data == bytes("still here"));
}

// A member's transport, sent what only its host may tell it, by another
// machine that reaches its port: nothing changes.
static void malformed_to_member() {
	Machine a("host", port(47660)), b("b", port(47680));
	CHECK(a.node.host(game("Game"), named("Alice")) == Result::ok);
	admit(a, b, "Bob");
	const Player alice = a.node.players()[0], bob = a.node.players()[1];
	b.r.clear();
	Raw s(b.node.port());
	s.send(kind(w::Kind::deliver).u32(alice).bytes(bytes("forged")).b);
	s.send(kind(w::Kind::joined).u32(50).info(named("Ghost")).address({"1.2.3.4", 1}).b);
	s.send(kind(w::Kind::left).u32(alice).reason(Reason::left).b);
	s.send(kind(w::Kind::info).u32(alice).info(named("Mallory")).b);
	s.send(kind(w::Kind::description).description(game("Mallory's")).b);
	s.send(kind(w::Kind::welcome).u32(bob).u32(alice).b);
	s.send(kind(w::Kind::end).reason(Reason::session_ended).b);
	CHECK(s.sync());
	b.step();
	CHECK(b.r.events.empty() && b.node.players().size() == 2 && b.node.player_info(alice)->name == "Alice");
	CHECK(b.node.description()->name == "Game");
	// Its host's own, but naming no member, itself, or its host.
	CHECK(a.node.send(everyone, bytes("real"), false) == Result::ok);
	CHECK(a.flush());
	b.step();
	CHECK(b.r.events.size() == 1 && b.r.events[0].data == bytes("real") && b.r.events[0].player == alice);
}

// A joiner, answered with nonsense by what it took for a host: no player is
// created, and its join fails.
static void malformed_welcome() {
	Raw fake(port(47700), true);
	Machine j("joiner", port(47720));
	CHECK(j.node.join({"127.0.0.1", port(47700)}, named("Jo"), bytes("Firaxis"), false) == Result::pending);
	CHECK(fake.accept());
	const auto welcome = [](Player you, Player host, std::vector<Player> ids, uint32_t count) {
		w::Writer m = kind(w::Kind::welcome);
		m.u32(you).u32(host).description(game("Fake")).u32(count);
		for (Player id : ids) m.u32(id).info(named("P")).address({"127.0.0.1", port(47700)});
		return m.bytes({}).b;
	};
	fake.send(welcome(2, 1, {1}, 1));                      // this machine isn't a member
	fake.send(welcome(2, 1, {2}, 1));                      // nor is the host
	fake.send(welcome(1, 1, {1}, 1));                      // this machine is the host
	fake.send(welcome(2, 1, {1, 2, 2}, 3));                // an id twice
	fake.send(welcome(2, 1, {0, 1, 2}, 3));                // 0, which addresses everyone
	fake.send(welcome(2, 1, {1, 2}, 0xffffffffu));         // a count past any session's
	fake.send(welcome(2, 1, {1, 2}, 3));                   // a count past what follows
	CHECK(fake.sync());
	j.step();
	CHECK(j.r.events.empty());
	// A refusal for a reason no host gives, which ends the link: a refusal all
	// the same.
	fake.send(kind(w::Kind::refuse).u32(0x7fffffff).bytes(bytes("no")).b + identity_of(hn::identity()).b);
	for (const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(2);
	     j.r.events.empty() && std::chrono::steady_clock::now() < until;) {
		std::this_thread::sleep_for(std::chrono::milliseconds(5));
		j.step();
	}
	CHECK(j.r.events.size() == 1 && j.r.events[0].kind == Event::Kind::join_result &&
	      j.r.events[0].result == Result::not_allowed && j.r.events[0].data == bytes("no"));
	CHECK(j.node.players().empty());
}

// Machines of the previous protocol version, which sent names as UTF-16 and
// described sessions with DirectPlay's flags, and this one refuse each other
// as other builds, on either side of the join, and each says why.
static void other_protocol() {
	hn::Identity old = hn::identity();
	old.protocol = w::kProtocol - 1;
	const auto old_info = [](const char* name) {
		w::Writer m;
		m.u32(static_cast<uint32_t>(std::string(name).size()));
		for (const char* c = name; *c; ++c) m.u16(uint8_t(*c));
		return m.bytes({});
	};
	{
		Machine h("host", port(47960));
		CHECK(h.node.host(game("Game"), named("Alice")) == Result::ok);
		Raw j(h.node.port());
		j.send(kind(w::Kind::join).b + identity_of(old).u8(0).b + old_info("Old").bytes(bytes("Firaxis")).b);
		CHECK(j.await([&] {
			return std::any_of(j.got.begin(), j.got.end(), [](const auto& b) {
				w::Reader r(b);
				return r.u8() == uint8_t(w::Kind::refuse) && r.u32() == uint32_t(Result::other_build);
			});
		}));
		for (const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(2);
		     h.node.told().empty() && std::chrono::steady_clock::now() < until;) {
			std::this_thread::sleep_for(std::chrono::milliseconds(5));
			h.step();
		}
		CHECK(h.node.players().size() == 1 && h.r.join_data.empty());
		const auto said = h.node.told();
		CHECK(said.size() == 1 && said[0].find("version " + std::to_string(old.protocol)) != std::string::npos);
	}
	{
		Raw fake(port(47980), true);
		Machine j("joiner", port(47900));
		CHECK(j.node.join({"127.0.0.1", port(47980)}, named("Jo"), bytes("Firaxis"), false) == Result::pending);
		CHECK(fake.accept());
		fake.send(kind(w::Kind::refuse).u32(uint32_t(Result::other_build)).bytes({}).b + identity_of(old).b);
		for (const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(2);
		     j.r.events.empty() && std::chrono::steady_clock::now() < until;) {
			std::this_thread::sleep_for(std::chrono::milliseconds(5));
			j.step();
		}
		CHECK(j.r.events.size() == 1 && j.r.events[0].kind == Event::Kind::join_result &&
		      j.r.events[0].result == Result::other_build);
		const auto said = j.node.told();
		CHECK(said.size() == 1 && said[0].find("version " + std::to_string(old.protocol)) != std::string::npos);
	}
}

// Datagrams from anywhere on the network: a host answers only a well-formed search.
static void malformed_datagrams() {
	Machine a("host", port(47740) + 200);
	CHECK(a.node.host(game("Game"), named("Alice")) == Result::ok);
	enet_initialize();
	ENetSocket s = enet_socket_create(ENET_SOCKET_TYPE_DATAGRAM);
	CHECK(s != ENET_SOCKET_NULL);
	ENetAddress to{};
	enet_address_set_host_ip(&to, "127.0.0.1");
	to.port = a.node.port();
	const auto dgram = [&](std::vector<uint8_t> d) {
		ENetBuffer b;
		b.data = d.data();
		b.dataLength = d.size();
		enet_socket_send(s, &to, &b, 1);
	};
	const std::vector<uint8_t> magic(w::kMagic, w::kMagic + 4);
	const auto of = [](w::Datagram k) { return w::datagram(k, {}); };
	dgram({'C', '3', 'R'});
	dgram(magic);
	dgram(magic + w::Writer{}.u32(w::kProtocol).b);
	dgram(of(w::Datagram::query));
	dgram(of(w::Datagram::query) + w::Writer{}.u32(1).u8(0).guid({}).u32(0xffffffffu).b);
	dgram(of(w::Datagram::query) + w::Writer{}.u32(2).u8(0).guid({}).bytes({}).u8(9).b);
	dgram(of(w::Datagram::answer) + w::Writer{}.u32(3).u8(0).b);
	dgram(of(w::Datagram::ack) + w::Writer{}.u32(4).b);
	dgram(of(w::Datagram(99)) + std::vector<uint8_t>{1, 2, 3});
	// Searches of the previous version, which put the kind straight after the
	// magic, and a well-formed search of another version: each asks for an
	// ack, and neither is answered.
	dgram(magic + w::Writer{}.u8(uint8_t(w::Datagram::query)).u32(6).u8(1).guid({}).bytes(bytes("q")).b);
	auto other = w::datagram(w::Datagram::query, w::Writer{}.u32(7).u8(1).guid({}).bytes(bytes("q")).b);
	other[4] = uint8_t(w::kProtocol + 1);
	dgram(other);
	// A well-formed one that asks for an ack, which comes after the rest
	// were read.
	const auto query5 = of(w::Datagram::query) + w::Writer{}.u32(5).u8(1).guid({}).bytes(bytes("q")).b;
	const auto wait_ack5 = [&] {
		for (const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(2);
		     std::chrono::steady_clock::now() < until;) {
			enet_uint32 cond = ENET_SOCKET_WAIT_RECEIVE;
			if (enet_socket_wait(s, &cond, 10) != 0 || !(cond & ENET_SOCKET_WAIT_RECEIVE)) continue;
			uint8_t buf[256];
			ENetBuffer b;
			b.data = buf;
			b.dataLength = sizeof buf;
			ENetAddress from{};
			const int n = enet_socket_receive(s, &from, &b, 1);
			w::Reader r({buf, n > 0 ? size_t(n) : 0});
			for (int k = 0; k < 4; ++k) r.u8();
			CHECK(r.u32() == w::kProtocol);
			if (r.u8() == uint8_t(w::Datagram::ack) && r.u32() == 5 && r.u8() == 0 && r.done()) return true;
		}
		return false;
	};
	dgram(query5);
	CHECK(wait_ack5());
	a.step();
	CHECK(a.r.found_queries == 1);
	// A resent copy of the same acked query is acked again without delivering a second query.
	dgram(query5);
	CHECK(wait_ack5());
	a.step();
	CHECK(a.r.found_queries == 1);
	enet_socket_destroy(s);
}

static void migration() {
	Machine a("host", port(47340)), b("b", port(47360)), c("c", port(47380));
	CHECK(a.node.host(game("Game"), named("Alice")) == Result::ok);
	admit(a, b, "Bob");
	admit(a, c, "Carol", {&b});
	b.r.clear(), c.r.clear();
	// The host leaves: B joined first, so B hosts, and C goes to it.
	CHECK(a.node.leave() == Result::ok);
	b.step();
	CHECK(b.r.events.size() == 2);
	if (b.r.events.size() == 2) {
		CHECK(b.r.events[0].kind == Event::Kind::player_destroyed && b.r.events[0].player == 1 &&
		      b.r.events[0].reason == Reason::left);
		CHECK(b.r.events[1].kind == Event::Kind::host_migrated && b.r.events[1].player == 2);
	}
	CHECK(b.node.player_info(2)->host && b.node.players() == (std::vector<Player>{2, 3}));
	c.step();
	CHECK(c.r.last(Event::Kind::host_migrated) && c.r.last(Event::Kind::host_migrated)->player == 2);
	CHECK(c.node.player_info(2)->host && !c.node.player_info(3)->host);
	b.r.clear(), c.r.clear();
	// The session goes on around its new host.
	CHECK(c.node.send(everyone, bytes("still here"), false) == Result::ok);
	CHECK(c.flush());
	b.step();
	CHECK(b.r.events.size() == 1 && b.r.events[0].player == 3 && b.r.events[0].data == bytes("still here"));
	CHECK(b.node.send(3, bytes("hello"), false) == Result::ok);
	CHECK(b.flush());
	c.step();
	CHECK(c.r.events.size() == 1 && c.r.events[0].player == 2);
	// A new machine joins the new host.
	Machine d("d", port(47400));
	admit(b, d, "Dave", {&c});
	CHECK(d.node.players() == (std::vector<Player>{2, 3, 4}) && c.node.players().size() == 3);

	// Without migrate_host the host's departure ends the session.
	Machine e("host 2", port(47420)), f("f", port(47440));
	CHECK(e.node.host(game("Game", 8, false), named("Eve")) == Result::ok);
	admit(e, f, "Fran");
	f.r.clear();
	CHECK(e.node.leave() == Result::ok);
	f.step();
	CHECK(f.r.count(Event::Kind::player_destroyed) == 2 && f.r.events.back().kind == Event::Kind::session_ended &&
	      f.r.events.back().reason == Reason::session_ended);
	CHECK(f.node.players().empty() && !f.node.description());
}

static void finding() {
	Machine a("host", port(47460)), d("finder", port(47480));
	Description g = game("Lan game");
	CHECK(a.node.host(g, named("Alice")) == Result::ok);
	a.r.find_reply = bytes("setup");
	// On the local network: deterministic mode asks the hosts in the LAN
	// directory; the host's game answers in its step, the finder hears it in
	// its next, with the round trip in the game's time.
	CHECK(d.node.find_hosts(g.application, std::nullopt, bytes("q")) == Result::pending);
	CHECK(d.flush());
	platform::clock::advance_us(20000);
	a.step();
	CHECK(a.r.found_queries == 1);
	CHECK(a.flush());
	d.step();
	const Event* found = d.r.last(Event::Kind::host_found);
	CHECK(found && found->found.description.name == "Lan game" && found->found.host.port == a.node.port() &&
	      found->data == bytes("setup") && found->found.description.players == 1 && found->found.round_trip_ms == 20);
	// Asked again at DirectPlay's interval while the search goes on.
	const uint64_t next = d.node.next_due_us();
	CHECK(next != UINT64_MAX);
	platform::clock::advance_us(next - platform::clock::now_us());
	d.r.clear();
	d.node.dispatch();
	CHECK(d.flush());
	a.step();
	CHECK(a.r.found_queries == 2);
	CHECK(a.flush());
	d.step();
	CHECK(d.r.count(Event::Kind::host_found) == 1);
	d.node.stop_finding();
	CHECK(d.node.next_due_us() == UINT64_MAX);
	// Another application's search is not answered.
	Guid other{};
	other[0] = 0x99;
	d.r.clear();
	CHECK(d.node.find_hosts(other, std::nullopt, {}) == Result::pending);
	CHECK(d.flush());
	a.step();
	CHECK(a.flush());
	d.step();
	CHECK(d.r.count(Event::Kind::host_found) == 0);
	d.node.stop_finding();
	// At an address, Direct IP's search.
	d.r.clear();
	CHECK(d.node.find_hosts(g.application, a.at(), {}) == Result::pending);
	CHECK(d.flush());
	a.step();
	CHECK(a.flush());
	d.step();
	CHECK(d.r.count(Event::Kind::host_found) == 1);
	d.node.stop_finding();
	// The found host is joined at its address.
	admit(a, d, "Dave");
	CHECK(d.r.last(Event::Kind::join_result)->result == Result::ok);
}

// Without deterministic mode's gate: what arrives is dispatched at once, and
// a search on the local network reaches a host on this machine.
static void ungated() {
	Machine a("host", port(47500), hn::identity(), false), b("b", port(47520), hn::identity(), false);
	CHECK(a.node.host(game("Live"), named("Alice")) == Result::ok);
	const auto until = [](auto done) {
		for (int i = 0; i < 300 && !done(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(10));
		return done();
	};
	// The search asks at the ports from the base: give B the host's base.
	Machine f("finder", port(47500), hn::identity(), false);
	CHECK(f.node.find_hosts(Guid{}, std::nullopt, {}) == Result::pending);
	CHECK(until([&] {
		a.node.dispatch();
		f.node.dispatch();
		return f.r.count(Event::Kind::host_found) > 0;
	}));
	f.node.stop_finding();
	CHECK(b.node.join(a.at(), named("Bob"), {}, false) == Result::pending);
	CHECK(until([&] {
		a.node.dispatch();
		b.node.dispatch();
		return b.r.last(Event::Kind::join_result) != nullptr;
	}));
	CHECK(b.r.last(Event::Kind::join_result) && b.r.last(Event::Kind::join_result)->result == Result::ok);
	CHECK(b.node.send(everyone, bytes("live"), false) == Result::ok);
	CHECK(until([&] {
		a.node.dispatch();
		return a.r.last(Event::Kind::received) != nullptr;
	}));
}

int main() {
	if (!platform::clock::deterministic()) {
		std::printf("net_test needs CIV3R_DETERMINISTIC=1\n");
		return 1;
	}
	const auto lan = std::filesystem::temp_directory_path() / ("civ3-net-test-" + std::to_string(std::rand()) + "-" +
	                                                           std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
	g_lan = lan.string();
	claim_window();
	not_started();
	hosting_alone();
	join_fails();
	session();
	refusals();
	uncompared();
	reader_bounds();
	malformed_to_host();
	malformed_to_member();
	malformed_welcome();
	other_protocol();
	malformed_datagrams();
	migration();
	finding();
	ungated();
	std::error_code ec;
	std::filesystem::remove_all(lan, ec);
	if (g_fail) std::printf("%d failure(s)\n", g_fail);
	else std::printf("net: all passed\n");
	return g_fail ? 1 : 0;
}
