// Network session backend as a self-contained Node object so unit tests can run
// multiple machines in one process. The game side runs on the game thread; the
// ENet/UDP transport runs on its own thread and hands arrivals to the inbox.
// Sessions use a star topology around the host with deterministic host migration.
#pragma once

#include "platform/host/net.h"
#include "platform/net.h"

#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace platform::net {

// Port range searched from port_base (DirectPlay defaults to 2302).
inline constexpr uint16_t kPorts = 16;

struct NodeOptions {
	uint16_t port_base = 2302; // CIV3R_NET_PORT
	// Deterministic LAN discovery directory (files named by host port at 127.0.0.1). CIV3R_NET_LAN.
	std::string lan_dir;
	uint32_t timeout_ms = 0; // link timeout in ms (0: ENet default). CIV3R_NET_TIMEOUT_MS.
	bool gated = false;      // hold arrivals until take() (deterministic mode)
	host::net::Identity identity;
	bool allow_uncompared = false; // [Network] AllowUncomparedBuilds
	std::string name;              // optional log tag
};

NodeOptions options_from_environment();

// Messages delivered from the transport thread to Node on the game thread.
struct Arrival {
	enum class Kind {
		welcome,
		refused,
		join_failed,
		joined,
		left,
		migrated,
		ended,
		received,
		info,
		description,
		join_request,
		refused_peer,
		find_query,
		find_answer,
	};
	struct Member {
		Player id = 0;
		PlayerInfo info;
		Address address;
	};
	explicit Arrival(Kind k) : kind(k) {}
	Kind kind;
	Player player = 0, you = 0, host = 0;
	Reason reason = Reason::left;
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

class Node;

// Background ENet/UDP transport interface implemented in net_transport.cpp.
struct Transport {
	virtual ~Transport() = default;
	virtual uint16_t port() const = 0;
	virtual bool start_hosting(Player self, bool migrate, const PlayerInfo& info) = 0;
	virtual bool start_finding() = 0;
	virtual void stop_finding() = 0;
	virtual void send_query(std::optional<Address> at, uint32_t nonce, Guid app, std::vector<uint8_t> data) = 0;
	virtual void send_answer(Address to, uint32_t nonce, Description d, std::vector<uint8_t> reply) = 0;
	virtual bool start_join(Address to, std::vector<uint8_t> message) = 0;
	virtual void cancel_join() = 0;
	virtual void leave_session(uint32_t wait_ms) = 0;
	virtual void send_message(Player from, std::vector<uint8_t> bytes) = 0;
	virtual void send_info(bool hosting, Player self, PlayerInfo info) = 0;
	virtual void send_description(Description d) = 0;
	virtual void refuse_link(uint32_t link_id, std::vector<uint8_t> bytes) = 0;
	virtual void accept_link(uint32_t link_id, Player id, Arrival::Member entry, std::vector<uint8_t> welcome,
	                         std::vector<uint8_t> joined) = 0;
	virtual void sync() = 0;
	virtual void sever() = 0;
	virtual bool flush(uint64_t timeout_ms) = 0;
	virtual bool wait_players(uint32_t players, uint64_t timeout_ms, uint32_t& actual) = 0;
};

std::unique_ptr<Transport> make_transport(Node& node, const NodeOptions& options);
std::vector<std::string> own_addresses();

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
	// Leaves without delivering game events (used on process exit).
	void leave_quietly();

	// Test helpers: listening port (0 if none), player warnings shown, and abrupt disconnect.
	uint16_t port();
	std::vector<std::string> told();
	void sever();

	// Called from the transport thread.
	void arrived(Arrival a);

private:
	enum class Role { none, hosting, joining, member };
	struct Member {
		Player id;
		PlayerInfo info;
		Address address;
	};
	struct Queued {
		uint64_t due_us;
		std::optional<Event> event;
		std::optional<Arrival> arrival;
	};

	Transport& transport();
	void deliver(const Event& e);
	void act(Arrival& a);
	void act_as_host(Arrival& a);
	void end_session(Reason reason, bool with_events);
	void reset_session();
	Member* find(Player id);
	void query_round(uint64_t now);
	void register_lan(bool on);
	void tell_player(const std::string& title, const std::string& text);

	NodeOptions options_;
	std::recursive_mutex lock_; // game thread; listener callbacks may re-enter
	Listener* listener_ = nullptr;
	Role role_ = Role::none;
	Description description_;
	std::vector<Member> members_; // in creation order
	PlayerInfo local_info_;
	Player local_ = 0, host_ = 0;
	Player next_ = 1;
	std::deque<Queued> queue_;
	std::optional<uint64_t> join_started_us_;
	struct Finding {
		Guid application{};
		std::optional<Address> at;
		std::vector<uint8_t> query;
		uint64_t next_us = 0;
		std::map<uint32_t, uint64_t> sent_us; // keyed by nonce
	};
	std::optional<Finding> finding_;
	uint32_t next_nonce_ = 1;
	std::string registered_; // LAN directory entry for this host
	std::vector<host::net::Identity> told_;
	std::vector<std::string> told_text_;

	std::mutex inbox_lock_;
	std::deque<Arrival> inbox_;

	std::unique_ptr<Transport> transport_;
};

} // namespace platform::net
