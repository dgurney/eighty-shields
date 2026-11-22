// A network session: the players of one game on one or more machines, the
// messages between them, and the description that its host gives it. Each
// process takes part in at most one session at a time.
//
// The game's network layer was written for DirectPlay 8's peer, which the
// HLE's COM objects adapt to this interface (hle/src/dplay8.cpp); its
// hand-written successor is to call it directly. What a call does follows
// that peer's rules, as far as the game can tell them apart:
//
// - Hosting creates the local player, and its player_created reaches the
//   listener before host() returns.
// - A message to everyone reaches the local player too, unless the sender
//   asks for no loopback; one to the local player reaches it.
// - Leaving destroys every player, each with its player_destroyed before
//   leave() returns. DirectPlay's documentation of Close does not say when
//   these come (or whether), so this is an assumption, untested on Windows.
// - Every other event waits in a queue until dispatch(), which the platform's
//   message pump calls on the game's thread (platform/src/window.cpp), so
//   that a scripted session replays the same in deterministic mode, as the
//   timers do. A failed join's result is due when DirectPlay would give up.
//
// The backend is the local one: a session on this machine alone, for hot
// seat and play by e-mail. Finding hosts finds none, and joining fails as it
// does on a machine without a network. A socket backend for LAN and Direct IP
// (#88) is to come behind the same calls.
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace platform::net {

// A player's id in its session: never 0, which addresses everyone.
using Player = uint32_t;
inline constexpr Player everyone = 0;

using Guid = std::array<uint8_t, 16>;

enum class Result {
	ok,
	pending,          // under way: its event follows
	not_started,      // start() has not been called
	already_started,
	in_session,       // already hosting or joined
	no_session,
	not_host,
	no_player,        // no such player in the session
	no_response,      // no host answered
	not_allowed,
	cancelled,        // stopped before it ended
};

// A session's description, as its host sets it. The game's fields are kept
// as it gives them.
struct Description {
	uint32_t flags = 0;
	Guid instance{};    // made by host() when all zero
	Guid application{};
	uint32_t max_players = 0; // 0: no limit
	uint32_t players = 0;     // ignored when set; the session's count when read
	std::u16string name, password;
	std::vector<uint8_t> reserved, application_reserved;
};

struct PlayerInfo {
	std::u16string name;
	std::vector<uint8_t> data;
	bool local = false, host = false; // ignored when set
};

// Where a session is: a host name or address and a port, 0 for the
// backend's default.
struct Address {
	std::string host;
	uint16_t port = 0;
};

struct Event {
	enum class Kind {
		player_created,      // player
		player_destroyed,    // player, reason
		received,            // player (the sender), data
		description_changed, // the host set a new description
		host_found,          // found, data (the host's reply to the query)
		join_result,         // result, data (the host's reply)
		session_ended,       // reason
	};
	explicit Event(Kind k) : kind(k) {}
	Kind kind;
	Player player = 0;
	uint32_t reason = 0;
	Result result = Result::ok;
	std::vector<uint8_t> data;
	struct Found {
		Description description;
		Address host;
		uint32_t round_trip_ms = 0;
	} found;
};

// Reasons of player_destroyed and session_ended, as DirectPlay numbers them.
enum : uint32_t { reason_normal = 1, reason_connection_lost = 2, reason_session_terminated = 3, reason_host_dropped = 4 };

// Who hears the session's events. It may call back into this interface. A
// backend that takes queries from other machines asks it for answers; the
// local backend never does.
class Listener {
public:
	virtual ~Listener() = default;
	virtual void event(const Event& e) = 0;
	// A host's: whether a machine may join with `data`, and what it is told.
	struct Answer {
		bool accept = false;
		std::vector<uint8_t> reply;
	};
	virtual Answer join_query(std::span<const uint8_t> data) = 0;
	// A host's: whether it answers a search with `data`, and with what.
	virtual Answer find_query(std::span<const uint8_t> data) = 0;
};

// Starts the network for `listener`, which stays the caller's until stop().
Result start(Listener* listener);
// Leaves any session without its events, drops the queue and stops.
void stop();

Result host(const Description& description, const PlayerInfo& local);
// Searches for sessions of `application` at `at`, or on the local network
// without it. Each host found is an event.
Result find_hosts(const Guid& application, const std::optional<Address>& at, std::span<const uint8_t> query);
void stop_finding();
// Joins the session at `at`. With `wait`, the join_result event reaches the
// listener before join() returns, and join() returns its result; otherwise
// join() returns pending and the event is queued.
Result join(const Address& at, const PlayerInfo& local, std::span<const uint8_t> data, bool wait);
// Ends a join under way: its join_result, cancelled, is due now.
void stop_joining();
Result leave();

// Sends `data` to `to` (a player, or everyone).
Result send(Player to, std::span<const uint8_t> data, bool loopback);

// The session's players in the order they were created.
std::vector<Player> players();
std::optional<PlayerInfo> player_info(Player player);
// The local player's information, before a session or in one.
Result set_local_info(const PlayerInfo& info);
std::optional<Description> description();
// The host's: the new description reaches every player as description_changed.
Result set_description(const Description& description);
// The addresses others reach this machine's session at.
std::vector<Address> host_addresses();

// The platform's message pump: delivers the events queued before the call
// that are due. The game's thread only.
void dispatch();
// When the next queued event is due (platform::clock::now_us()), or
// UINT64_MAX with none: deterministic mode's clock moves on to it.
uint64_t next_due_us();

} // namespace platform::net
