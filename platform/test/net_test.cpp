// Standalone checks of the network session's local backend (platform/net.h):
// what each call returns and which events reach the listener, and when. Run
// with `ctest --test-dir build`, which sets CIV3R_DETERMINISTIC=1 so that the
// clock moves only when the test moves it.

#include "platform/clock.h"
#include "platform/net.h"

#include <cstdio>
#include <string>
#include <vector>

using namespace platform::net;

static int g_fail = 0;
#define CHECK(cond)                                                     \
	do {                                                                \
		if (!(cond)) {                                                  \
			++g_fail;                                                   \
			std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
		}                                                               \
	} while (0)

// Records what it hears, and what the session told it at the time.
struct Recorder : Listener {
	std::vector<Event> events;
	std::vector<bool> info_then; // player_info(e.player) answered during the event
	std::vector<uint8_t> reply;  // sent back to everyone on each message, if not empty
	void event(const Event& e) override {
		events.push_back(e);
		info_then.push_back(player_info(e.player).has_value());
		if (e.kind == Event::Kind::received && !reply.empty()) send(everyone, reply, true);
	}
	Answer join_query(std::span<const uint8_t>) override { return {}; }
	Answer find_query(std::span<const uint8_t>) override { return {}; }
};

static std::vector<uint8_t> bytes(const char* s) { return {s, s + std::string(s).size()}; }

static void not_started() {
	CHECK(host({}, {}) == Result::not_started);
	CHECK(send(everyone, bytes("x"), true) == Result::not_started);
	CHECK(players().empty());
	CHECK(!description());
}

static void hosting() {
	Recorder r;
	CHECK(start(&r) == Result::ok);
	CHECK(start(&r) == Result::already_started);
	CHECK(send(everyone, bytes("x"), true) == Result::no_session);

	PlayerInfo me;
	me.name = u"Player";
	CHECK(set_local_info(me) == Result::ok);
	Description d;
	d.flags = 4;
	d.max_players = 8;
	d.name = u"Player's_Game";
	d.players = 99; // ignored
	CHECK(host(d, me) == Result::ok);
	// The local player's creation reached the listener before host() returned,
	// with its information already there to ask for.
	CHECK(r.events.size() == 1 && r.events[0].kind == Event::Kind::player_created);
	CHECK(r.info_then.size() == 1 && r.info_then[0]);
	const Player local = r.events[0].player;
	CHECK(local != everyone);
	CHECK(players() == std::vector<Player>{local});
	const auto info = player_info(local);
	CHECK(info && info->name == u"Player" && info->local && info->host);
	CHECK(!player_info(local + 1));
	CHECK(host(d, me) == Result::in_session);

	const auto got = description();
	CHECK(got && got->name == u"Player's_Game" && got->flags == 4 && got->max_players == 8 && got->players == 1);
	CHECK(got && got->instance != Guid{});

	// Renaming the local player in the session.
	me.name = u"Renamed";
	CHECK(set_local_info(me) == Result::ok);
	CHECK(player_info(local)->name == u"Renamed" && player_info(local)->host);

	// Finding hosts and joining from a session's own machine: nothing found,
	// and no joining while hosting.
	CHECK(find_hosts(Guid{}, std::nullopt, {}) == Result::pending);
	CHECK(join({"10.0.0.1", 0}, me, {}, false) == Result::in_session);

	// Messages wait for dispatch(), in order. One to everyone reaches the
	// local player unless it asks for no loopback; one to the local player
	// reaches it; one to a player not in the session is refused.
	r.events.clear();
	r.info_then.clear();
	CHECK(send(everyone, bytes("all"), true) == Result::ok);
	CHECK(send(everyone, bytes("quiet"), false) == Result::ok);
	CHECK(send(local, bytes("self"), true) == Result::ok);
	CHECK(send(local + 7, bytes("nobody"), true) == Result::no_player);
	CHECK(r.events.empty());
	dispatch();
	CHECK(r.events.size() == 2);
	if (r.events.size() == 2) {
		CHECK(r.events[0].kind == Event::Kind::received && r.events[0].player == local &&
		      r.events[0].data == bytes("all"));
		CHECK(r.events[1].data == bytes("self"));
	}

	// What the listener sends during dispatch() waits for the next one, so a
	// reply to every message ends.
	r.events.clear();
	r.reply = bytes("again");
	CHECK(send(everyone, bytes("ping"), true) == Result::ok);
	dispatch();
	CHECK(r.events.size() == 1);
	dispatch();
	CHECK(r.events.size() == 2 && r.events.back().data == bytes("again"));
	r.reply.clear();
	dispatch(); // the last reply's own reply
	r.events.clear();

	// The host's new description reaches the local player too.
	d.name = u"Other";
	CHECK(set_description(d) == Result::ok);
	CHECK(description()->name == u"Other" && description()->instance == got->instance);
	dispatch();
	CHECK(r.events.size() == 1 && r.events[0].kind == Event::Kind::description_changed);
	r.events.clear();
	r.info_then.clear();

	// Leaving destroys the local player before leave() returns, with its
	// information still there during the event, and drops what was queued.
	CHECK(send(everyone, bytes("late"), true) == Result::ok);
	CHECK(leave() == Result::ok);
	CHECK(r.events.size() == 1 && r.events[0].kind == Event::Kind::player_destroyed &&
	      r.events[0].player == local && r.events[0].reason == reason_normal);
	CHECK(r.info_then.size() == 1 && r.info_then[0]);
	dispatch();
	CHECK(r.events.size() == 1);
	CHECK(players().empty() && !description());
	CHECK(leave() == Result::no_session);
	stop();
}

static void joining() {
	Recorder r;
	CHECK(start(&r) == Result::ok);
	PlayerInfo me;
	me.name = u"Joiner";

	// Waiting: the failure reaches the listener before join() returns.
	CHECK(join({"10.0.0.1", 2302}, me, bytes("Firaxis"), true) == Result::no_response);
	CHECK(r.events.size() == 1 && r.events[0].kind == Event::Kind::join_result &&
	      r.events[0].result == Result::no_response);
	r.events.clear();

	// Not waiting: pending, and the failure is due when DirectPlay's connect
	// would give up, not before.
	CHECK(join({"10.0.0.1", 2302}, me, bytes("Firaxis"), false) == Result::pending);
	const uint64_t due = next_due_us();
	CHECK(due != UINT64_MAX && due > platform::clock::now_us());
	dispatch();
	CHECK(r.events.empty());
	platform::clock::advance_us(due - platform::clock::now_us());
	dispatch();
	CHECK(r.events.size() == 1 && r.events[0].result == Result::no_response);
	CHECK(next_due_us() == UINT64_MAX);
	r.events.clear();

	// Stopping the join: its result is due at once, cancelled.
	CHECK(join({"10.0.0.1", 2302}, me, {}, false) == Result::pending);
	stop_joining();
	dispatch();
	CHECK(r.events.size() == 1 && r.events[0].result == Result::cancelled);

	// Ids count from 1 again for each start.
	stop();
	CHECK(start(&r) == Result::ok);
	r.events.clear();
	CHECK(host({}, me) == Result::ok);
	CHECK(r.events.size() == 1 && r.events[0].player == 1);
	// Stopping leaves without events.
	stop();
	CHECK(r.events.size() == 1);
	CHECK(players().empty());
}

int main() {
	if (!platform::clock::deterministic()) {
		std::printf("net_test needs CIV3R_DETERMINISTIC=1\n");
		return 1;
	}
	not_started();
	hosting();
	joining();
	if (g_fail) std::printf("%d failure(s)\n", g_fail);
	else std::printf("net: all passed\n");
	return g_fail ? 1 : 0;
}
