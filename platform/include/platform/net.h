// A network session: the players of one game on one or more machines, the
// messages between them, and the description that its host gives it. Each
// process takes part in at most one session at a time.
//
// The game's network layer was written for DirectPlay 8's peer, which the
// HLE's COM objects adapt to this interface (hle/src/dplay8.cpp) for the
// builds without hand-written code; the hand-written layer (civ3/net/layer.cpp)
// calls it directly. What a call does follows that peer's rules, as far as
// the game can tell them apart:
//
// - Hosting creates the local player, and its player_created reaches the
//   listener before host() returns.
// - Every message is delivered once, whole, and in the order its sender sent
//   it (DirectPlay's guaranteed, sequential sends, the only ones the game
//   makes: mp_message_send, 0x0047b490, always passes DPNSEND_GUARANTEED).
//   A message may be of any size: the game sends a saved game in one
//   (0x00493300).
// - A message to everyone reaches the local player too, unless the sender
//   asks for no loopback; one to the local player reaches it.
// - A machine that joins hears of every player before its join_result, its
//   own player last; the others hear of it before any message it sends.
// - A player's information can still be asked for during its
//   player_destroyed. Leaving destroys every player, each with its
//   player_destroyed before leave() returns, and so does the end of the
//   session on the machines left in it. DirectPlay's documentation of Close
//   does not say when these come (or whether), so this is an assumption,
//   untested on Windows.
// - Where the host's description has migrate_host (the game's always does,
//   0x00499d00), the host's departure makes the player that joined first
//   of those left the host, which host_migrated says; otherwise it ends the
//   session.
// - Every other event waits in a queue until dispatch(), which the platform's
//   message pump calls on the game's thread (platform/src/window.cpp). In
//   deterministic mode, what other machines send reaches the queue only
//   between the steps of the session's script (platform/host/net.h), so that
//   a scripted session replays the same, as the timers do. A failed join's
//   result is due when DirectPlay would give up.
//
// The backend (platform/src/net_node.cpp) serves a session on this machine
// alone, for hot seat and play by e-mail, and one with other machines that
// run the same build of the remaster, over UDP with ENet: on the local
// network, found by broadcast, or at an address (Direct IP). It speaks its own
// protocol, not DirectPlay's.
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
	not_allowed,      // the host refused
	session_full,     // the host has max_players already
	other_build,      // the host runs another build (platform/host/net.h's identity)
	uncompared_build, // both builds lack the inputs key, and a player doesn't allow that
	cancelled,        // stopped before it ended
};

// A session's description, as its host sets it. The game's fields are kept
// as it gives them.
struct Description {
	enum : uint32_t { migrate_host = 4 }; // DPNSESSION_MIGRATE_HOST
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
		host_migrated,       // player (the new host)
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

// Reasons of player_destroyed and session_ended, as DirectPlay numbers them:
// left, lost, with the session that ended, removed by the host. The game's
// handler reads none of them (0x0049b9c0).
enum : uint32_t { reason_normal = 1, reason_connection_lost = 2, reason_session_terminated = 3, reason_host_dropped = 4 };

// Who hears the session's events. It may call back into this interface. A
// host is asked for its answers to other machines' joins and searches, on the
// game's thread, in dispatch().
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
// without it, until stop_finding(): again at DirectPlay's enumeration
// interval, as its EnumHosts with no count does. Each answer is an event.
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
// The addresses at which other machines reach this machine's session.
std::vector<Address> host_addresses();

// The platform's message pump: delivers the events queued before the call
// that are due. The game's thread only.
void dispatch();
// When the next queued event is due (platform::clock::now_us()), or
// UINT64_MAX with none: deterministic mode's clock moves on to it.
uint64_t next_due_us();

} // namespace platform::net
