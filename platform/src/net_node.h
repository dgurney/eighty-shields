// The network session's backend (platform/net.h) as an object, so that the
// unit tests (platform/test/net_test.cpp) can run several machines' sessions
// in one process; platform/src/net.cpp holds the process's own.
//
// A node is one machine's part of a session. Its game's side (the calls of
// net.h, the queue and dispatch()) runs on the game's thread; its transport,
// ENet's host with its links to other machines, runs on a thread of its own
// (net_node.cpp's Transport), which only the commands that the game's side
// posts and the packets that arrive move.
//
// The session is a star around its host, as DirectPlay's peer-to-peer
// sessions are not: every other machine has one link, to the host, whose
// transport passes a message on to the machine it is for without waiting for
// its game (so that a host stopped between steps does not stop the others'),
// and decides the order in which every machine hears of joins, departures
// and messages. A machine's transport keeps its own list of the session's
// members, from which each picks the same new host when the host leaves.
#pragma once

#include "platform/host/net.h"
#include "platform/net.h"

#include <condition_variable>
#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace platform::net {

struct Transport;

// What a node is given; from the environment for the process's node.
struct NodeOptions {
	// The first of the ports a host listens on (DirectPlay's 2302): it takes
	// the first free one of kPorts from it. CIV3R_NET_PORT.
	uint16_t port_base = 2302;
	// Deterministic mode's search finds the hosts named in this directory, at
	// 127.0.0.1, rather than broadcast: each host writes a file there named
	// by its port. CIV3R_NET_LAN.
	std::string lan_dir;
	// How long a link may go unanswered before it counts as lost, in ms; 0
	// for ENet's (5 to 30 s). CIV3R_NET_TIMEOUT_MS.
	uint32_t timeout_ms = 0;
	// What arrives waits for take(): deterministic mode's.
	bool gated = false;
	host::net::Identity identity;
	// Whether this player allows a game between two builds that can't be
	// compared (platform/host/net.h's identity). [Network]
	// AllowUncomparedBuilds in civ3remaster.ini.
	bool allow_uncompared = false;
	// The node's name in the log, for the tests' several nodes.
	std::string name;
};

NodeOptions options_from_environment();

// What the transport hands the game's side.
struct Arrival {
	enum class Kind {
		welcome,      // the host took this machine in: you, host, members, description, data
		refused,      // result, data, identity (the host's)
		join_failed,  // result: no host answered, or the link went before an answer
		joined,       // member
		left,         // player, reason
		migrated,     // player: the new host
		ended,        // reason
		received,     // player (the sender), data
		info,         // player, info
		description,  // description
		join_request, // the host's: link, info, data, address
		refused_peer, // the host's: result, identity (the other machine's)
		find_query,   // the host's: from, nonce, data
		find_answer,  // nonce, description, data, address
	};
	struct Member {
		Player id = 0;
		PlayerInfo info;
		Address address;
	};
	explicit Arrival(Kind k) : kind(k) {}
	Kind kind;
	Player player = 0, you = 0, host = 0;
	uint32_t reason = 0;
	Result result = Result::ok;
	std::vector<uint8_t> data;
	Description description;
	PlayerInfo info;
	Address address;
	Member member;
	std::vector<Member> members;
	host::net::Identity identity;
	uint32_t link = 0, nonce = 0;
};

class Node {
public:
	explicit Node(NodeOptions options);
	~Node();
	Node(const Node&) = delete;
	Node& operator=(const Node&) = delete;

	Result start(Listener* listener);
	void stop();
	Result host(const Description& description, const PlayerInfo& local);
	Result find_hosts(const Guid& application, const std::optional<Address>& at, std::span<const uint8_t> query);
	void stop_finding();
	Result join(const Address& at, const PlayerInfo& local, std::span<const uint8_t> data, bool wait);
	void stop_joining();
	Result leave();
	Result send(Player to, std::span<const uint8_t> data, bool loopback);
	std::vector<Player> players();
	std::optional<PlayerInfo> player_info(Player player);
	Result set_local_info(const PlayerInfo& info);
	std::optional<Description> description();
	Result set_description(const Description& description);
	std::vector<Address> host_addresses();
	void dispatch();
	uint64_t next_due_us();

	void take();
	bool flush(uint64_t timeout_ms, std::string& error);
	bool wait_players(uint32_t players, uint64_t timeout_ms, std::string& error);
	// Leaves without events, as a process that exits does: the others hear
	// of a departure rather than a lost link.
	void leave_quietly();

	// For the tests: the port the node's host listens on, 0 for none; what
	// the node told its player; and the end of every link without a word, as
	// a machine whose network goes does, after which the node is stopped.
	uint16_t port();
	std::vector<std::string> told();
	void sever();

	// The transport's side.
	void arrived(Arrival a);

private:
	enum class Role { none, hosting, joining, member };
	struct Member {
		Player id;
		PlayerInfo info;
		Address address;
	};
	// An event to deliver, or an arrival to act on, when due.
	struct Queued {
		uint64_t due_us;
		std::optional<Event> event;
		std::optional<Arrival> arrival;
	};

	Transport& transport();
	void deliver(const Event& e);
	void act(Arrival& a);
	void act_as_host(Arrival& a);
	void end_session(uint32_t reason, bool with_events);
	void reset_session();
	Member* find(Player id);
	void query_round(uint64_t now);
	void register_lan(bool on);
	void tell_player(const std::string& title, const std::string& text);

	NodeOptions options_;
	std::recursive_mutex lock_; // the game's side; the listener's calls come back in
	Listener* listener_ = nullptr;
	Role role_ = Role::none;
	Description description_;
	std::vector<Member> members_; // in the order they were created
	PlayerInfo local_info_;
	Player local_ = 0, host_ = 0;
	Player next_ = 1;
	std::deque<Queued> queue_;
	std::optional<uint64_t> join_started_us_;
	// The search under way.
	struct Finding {
		Guid application{};
		std::optional<Address> at;
		std::vector<uint8_t> query;
		uint64_t next_us = 0;
		std::map<uint32_t, uint64_t> sent_us; // by nonce
	};
	std::optional<Finding> finding_;
	uint32_t next_nonce_ = 1;
	std::string registered_; // the LAN directory's file of this host
	// Who has been told of another build, once each, and what.
	std::vector<host::net::Identity> told_;
	std::vector<std::string> told_text_;

	// What the transport has handed over and the game has not taken.
	std::mutex inbox_lock_;
	std::deque<Arrival> inbox_;

	std::unique_ptr<Transport> transport_;
};

} // namespace platform::net
