// Standalone checks of the network session (platform/net.h) and its backend,
// several machines' nodes (platform/src/net/net_node.h) in one process over
// 127.0.0.1: what each call returns and which events reach each listener, and
// when. Run with `ctest --test-dir build`, which sets CIV3R_DETERMINISTIC=1,
// so that the clock moves only when the test moves it and what a node sends
// reaches another only through flush() and take(), as between the steps of a
// scripted session.

#include "net_node.h"

#include "platform/clock.h"
#include "platform/host/net.h"
#include "platform/net.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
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

// A host can have accepted a join while the game is still showing Cancel.
// Retrying before dispatch must never install the first host's welcome.
static void cancel_accepted_join() {
	Machine first("first", port(47140)), other("other", port(47160)), guest("guest", port(47180));
	CHECK(first.node.host(game("First"), named("Alice")) == Result::ok);
	CHECK(other.node.host(game("Second"), named("Carol")) == Result::ok);
	CHECK(guest.node.join(first.at(), named("Bob"), {}, false) == Result::pending);
	CHECK(guest.flush());
	first.step();
	// The host has accepted the guest. Even an immediate count must observe
	// that decision before a later disconnect can return it to one player.
	std::string error;
	CHECK(first.node.wait_players(2, 0, error));
	CHECK(first.flush());
	guest.node.take();
	guest.node.stop_joining();
	CHECK(guest.node.join(other.at(), named("Bob"), {}, false) == Result::pending);
	CHECK(guest.flush());
	other.step();
	CHECK(other.flush());
	guest.step();
	const auto d = guest.node.description();
	CHECK(d && d->name == "Second");
	CHECK(guest.r.count(Event::Kind::join_result) == 2);
	CHECK(!guest.r.events.empty() && guest.r.events.front().result == Result::cancelled);
	CHECK(first.node.wait_players(1, 2000, error));
}

// Synchronous join pumps the host on its own game thread. The joiner's
// listener must have seen the whole roster and result when join returns.
static void blocking_join() {
	Machine host("host", port(47140)), guest("guest", port(47160));
	CHECK(host.node.host(game("Sync"), named("Alice")) == Result::ok);
	const auto at = host.at();
	std::atomic<bool> stop = false;
	std::thread pump([&] {
		while (!stop) {
			host.step();
			std::this_thread::sleep_for(std::chrono::milliseconds(1));
		}
	});
	const Result joined = guest.node.join(at, named("Bob"), {}, true);
	stop = true;
	pump.join();
	CHECK(joined == Result::ok);
	CHECK(guest.r.events.size() == 3);
	CHECK(guest.r.count(Event::Kind::player_created) == 2);
	CHECK(guest.r.last(Event::Kind::join_result) && guest.r.events.back().kind == Event::Kind::join_result);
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
	const auto* lost = a.r.last(Event::Kind::player_destroyed);
	if (lost && (lost->player != 4 || lost->reason != Reason::connection_lost))
		std::printf("host reported player %u, reason %u after player 4 lost its connection\n",
		            lost->player, static_cast<unsigned>(lost->reason));
	CHECK(lost && lost->player == 4 && lost->reason == Reason::connection_lost);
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

static void outbound_limits() {
	// What this machine would send that others would refuse, it refuses.
	Machine a("ceilings", port(47600));
	PlayerInfo long_name = named("");
	long_name.name.assign(1025, 'x');
	CHECK(a.node.set_local_info(long_name) == Result::not_allowed);
	CHECK(a.node.host(game("Game"), long_name) == Result::not_allowed);
	CHECK(a.node.host(game("Game"), named("Alice")) == Result::ok);
	std::vector<uint8_t> huge((64u << 20) + 1);
	CHECK(a.node.send(everyone, huge, true) == Result::not_allowed);
}

// A protocol mismatch is reported to both players before the host's game
// handles a join. Protocol 3 and protocol 4 use different player records.
static void other_protocol() {
	auto old = hn::identity();
	--old.protocol;
	Machine host("host", port(47960)), guest("guest", port(47980), old);
	CHECK(host.node.host(game("Game"), named("Alice")) == Result::ok);
	admit(host, guest, "Jo");
	const auto* answer = guest.r.last(Event::Kind::join_result);
	CHECK(answer && answer->result == Result::other_build);
	CHECK(host.r.join_data.empty() && host.node.players().size() == 1 && guest.node.players().empty());
	const auto host_messages = host.node.told(), guest_messages = guest.node.told();
	for (const auto& messages : {host_messages, guest_messages}) {
		CHECK(messages.size() == 1 && messages[0].find("version " + std::to_string(old.protocol)) != std::string::npos);
	}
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
	cancel_accepted_join();
	blocking_join();
	session();
	refusals();
	uncompared();
	outbound_limits();
	other_protocol();
	migration();
	finding();
	ungated();
	std::error_code ec;
	std::filesystem::remove_all(lan, ec);
	if (g_fail) std::printf("%d failure(s)\n", g_fail);
	else std::printf("net: all passed\n");
	return g_fail ? 1 : 0;
}
