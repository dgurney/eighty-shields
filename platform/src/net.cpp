// The network session's local backend (platform/net.h): a session on this
// machine alone, whose only player is the local one.

#include "platform/net.h"

#include "platform/clock.h"
#include "platform/host/rounds.h"

#include <algorithm>
#include <deque>
#include <mutex>
#include <random>

namespace platform::net {

namespace {

// DirectPlay's connect gives up when its default dwConnectRetries (14) retries,
// dwConnectTimeout (200 ms) apart, go unanswered: the join's failure comes as
// late, which the game's join (0x0047afa0, which tries again on each failure
// until its own dialog's time is up) was written for.
constexpr uint64_t kJoinTimeoutUs = 15 * 200'000;

struct Queued {
	uint64_t due_us;
	Event event;
};

struct Member {
	Player id;
	PlayerInfo info;
};

struct State {
	std::mutex lock;
	Listener* listener = nullptr;
	bool hosting = false;
	Description description;
	std::vector<Member> members; // in the order they were created
	PlayerInfo local_info;
	Player local = 0;
	Player next = 1;
	std::deque<Queued> queue;
};

State& state() {
	static State s;
	return s;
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

Member* find(State& s, Player id) {
	for (auto& m : s.members)
		if (m.id == id) return &m;
	return nullptr;
}

// Delivers `e` now, on the calling thread, without the lock: the listener may
// call back in.
void deliver(Listener* listener, const Event& e) {
	if (listener) listener->event(e);
}

Event received(Player from, std::span<const uint8_t> data) {
	Event e{Event::Kind::received};
	e.player = from;
	e.data.assign(data.begin(), data.end());
	return e;
}

} // namespace

Result start(Listener* listener) {
	State& s = state();
	std::lock_guard lk(s.lock);
	if (s.listener) return Result::already_started;
	s.listener = listener;
	// Ids count from 1 for each start, so that one session's do not depend on
	// the sessions before it.
	s.next = 1;
	return Result::ok;
}

void stop() {
	State& s = state();
	std::lock_guard lk(s.lock);
	s.hosting = false;
	s.members.clear();
	s.local = 0;
	s.queue.clear();
	s.local_info = {};
	s.listener = nullptr;
}

Result host(const Description& description, const PlayerInfo& local) {
	platform::host::rounds::effect("net::host");
	State& s = state();
	Listener* listener;
	Event created{Event::Kind::player_created};
	{
		std::lock_guard lk(s.lock);
		if (!s.listener) return Result::not_started;
		if (s.hosting) return Result::in_session;
		s.description = description;
		if (s.description.instance == Guid{}) s.description.instance = make_instance();
		s.local_info = local;
		s.local_info.local = s.local_info.host = true;
		s.local = s.next++;
		s.members = {{s.local, s.local_info}};
		s.hosting = true;
		listener = s.listener;
		created.player = s.local;
	}
	deliver(listener, created);
	return Result::ok;
}

Result find_hosts(const Guid&, const std::optional<Address>&, std::span<const uint8_t>) {
	State& s = state();
	std::lock_guard lk(s.lock);
	if (!s.listener) return Result::not_started;
	// No other machine to ask: the search finds nothing, as one without a
	// network does.
	return Result::pending;
}

void stop_finding() {}

Result join(const Address&, const PlayerInfo&, std::span<const uint8_t>, bool wait) {
	platform::host::rounds::effect("net::join");
	State& s = state();
	Listener* listener;
	Event result{Event::Kind::join_result};
	result.result = Result::no_response;
	{
		std::lock_guard lk(s.lock);
		if (!s.listener) return Result::not_started;
		if (s.hosting) return Result::in_session;
		if (!wait) {
			s.queue.push_back({platform::clock::now_us() + kJoinTimeoutUs, std::move(result)});
			return Result::pending;
		}
		listener = s.listener;
	}
	deliver(listener, result);
	return Result::no_response;
}

void stop_joining() {
	State& s = state();
	std::lock_guard lk(s.lock);
	for (auto& q : s.queue)
		if (q.event.kind == Event::Kind::join_result && q.due_us) {
			q.due_us = 0;
			q.event.result = Result::cancelled;
		}
}

Result leave() {
	platform::host::rounds::effect("net::leave");
	State& s = state();
	std::unique_lock lk(s.lock);
	if (!s.listener) return Result::not_started;
	if (!s.hosting) return Result::no_session;
	// What was not delivered is of the session that ends.
	s.queue.clear();
	// Each player is destroyed while its information can still be asked for.
	while (!s.members.empty()) {
		Event destroyed{Event::Kind::player_destroyed};
		destroyed.player = s.members.back().id;
		destroyed.reason = reason_normal;
		Listener* listener = s.listener;
		lk.unlock();
		deliver(listener, destroyed);
		lk.lock();
		if (auto* m = find(s, destroyed.player)) s.members.erase(s.members.begin() + (m - s.members.data()));
	}
	s.hosting = false;
	s.local = 0;
	s.description = {};
	return Result::ok;
}

Result send(Player to, std::span<const uint8_t> data, bool loopback) {
	platform::host::rounds::effect("net::send");
	State& s = state();
	std::lock_guard lk(s.lock);
	if (!s.listener) return Result::not_started;
	if (!s.hosting) return Result::no_session;
	if (to == everyone) {
		if (loopback) s.queue.push_back({0, received(s.local, data)});
		return Result::ok;
	}
	if (!find(s, to)) return Result::no_player;
	// The local player is the only one.
	s.queue.push_back({0, received(s.local, data)});
	return Result::ok;
}

std::vector<Player> players() {
	State& s = state();
	std::lock_guard lk(s.lock);
	std::vector<Player> ids;
	for (const auto& m : s.members) ids.push_back(m.id);
	return ids;
}

std::optional<PlayerInfo> player_info(Player player) {
	State& s = state();
	std::lock_guard lk(s.lock);
	if (const auto* m = find(s, player)) return m->info;
	return std::nullopt;
}

Result set_local_info(const PlayerInfo& info) {
	platform::host::rounds::effect("net::set_local_info");
	State& s = state();
	std::lock_guard lk(s.lock);
	if (!s.listener) return Result::not_started;
	const bool host = s.hosting;
	s.local_info = info;
	s.local_info.local = s.local_info.host = host;
	if (auto* m = find(s, s.local)) m->info = s.local_info;
	return Result::ok;
}

std::optional<Description> description() {
	State& s = state();
	std::lock_guard lk(s.lock);
	if (!s.hosting) return std::nullopt;
	Description d = s.description;
	d.players = static_cast<uint32_t>(s.members.size());
	return d;
}

Result set_description(const Description& description) {
	platform::host::rounds::effect("net::set_description");
	State& s = state();
	std::lock_guard lk(s.lock);
	if (!s.listener) return Result::not_started;
	if (!s.hosting) return Result::no_session;
	const Guid instance = s.description.instance;
	s.description = description;
	s.description.instance = instance;
	s.queue.push_back({0, Event{Event::Kind::description_changed}});
	return Result::ok;
}

std::vector<Address> host_addresses() { return {}; }

uint64_t next_due_us() {
	State& s = state();
	std::lock_guard lk(s.lock);
	uint64_t due = UINT64_MAX;
	for (const auto& q : s.queue) due = std::min(due, q.due_us);
	return due;
}

void dispatch() {
	State& s = state();
	std::unique_lock lk(s.lock);
	// Only what was queued before the call, in order, when due: what the
	// listener queues in turn waits for the next, so that a reply to each
	// message ends.
	std::vector<Event> due;
	const uint64_t now = platform::clock::now_us();
	for (auto it = s.queue.begin(); it != s.queue.end();) {
		if (it->due_us <= now) {
			due.push_back(std::move(it->event));
			it = s.queue.erase(it);
		} else {
			++it;
		}
	}
	for (const auto& e : due) {
		Listener* listener = s.listener;
		if (!listener) break;
		lk.unlock();
		deliver(listener, e);
		lk.lock();
	}
}

} // namespace platform::net
