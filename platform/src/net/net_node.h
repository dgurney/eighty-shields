// Network session backend as a self-contained Node object so unit tests can run
// multiple machines in one process. The game side runs on the game thread; the
// ENet/UDP transport runs on its own thread and hands arrivals to the inbox.
// Sessions use a star topology around the host with deterministic host migration.
#pragma once

#include "platform/host/net.h"
#include "platform/net.h"

#include <cstdint>
#include <memory>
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

private:
	struct Impl;
	std::unique_ptr<Impl> impl_;
};

} // namespace platform::net
