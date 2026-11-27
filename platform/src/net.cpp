// The process's network session (platform/net.h, platform/host/net.h): one
// node (net_node.h) with the environment's options.

#include "platform/host/process.h"
#include "platform/net.h"
#include "platform/host/net.h"

#include "net_node.h"
#include "platform/host/rounds.h"

namespace platform::net {

namespace {

Node& node() {
	static Node* n = [] {
		// Never destroyed: the exit's goodbye below is the last use, and the
		// transport's thread must not outlive what it reads.
		auto* made = new Node(options_from_environment());
		// A process that exits in a session leaves it as a player who quits
		// does, without events: the others hear of a departure, not of a
		// link lost at its timeout.
		platform::host::at_process_exit([] { node().leave_quietly(); });
		return made;
	}();
	return *n;
}

// The listener's events and queries run game code, the original's handler
// through the HLE's adapter or the hand-written layer's (civ3/net/layer.cpp),
// which a round of a redrawing loop counts as the platform running guest
// code (platform/rounds.h).
class Running final : public Listener {
public:
	Listener* inner = nullptr;
	void event(const Event& e) override {
		platform::host::rounds::guest_ran();
		inner->event(e);
	}
	Answer join_query(std::span<const uint8_t> data) override {
		platform::host::rounds::guest_ran();
		return inner->join_query(data);
	}
	Answer find_query(std::span<const uint8_t> data) override {
		platform::host::rounds::guest_ran();
		return inner->find_query(data);
	}
};

} // namespace

Result start(Listener* listener) {
	static Running running;
	Listener* const before = running.inner;
	running.inner = listener;
	const Result r = node().start(listener ? &running : nullptr);
	if (r != Result::ok) running.inner = before;
	return r;
}
void stop() { node().stop(); }
Result host(const Description& description, const PlayerInfo& local) { return node().host(description, local); }
Result find_hosts(const Guid& application, const std::optional<Address>& at, std::span<const uint8_t> query) {
	return node().find_hosts(application, at, query);
}
void stop_finding() { node().stop_finding(); }
Result join(const Address& at, const PlayerInfo& local, std::span<const uint8_t> data, bool wait) {
	return node().join(at, local, data, wait);
}
void stop_joining() { node().stop_joining(); }
Result leave() { return node().leave(); }
Result send(Player to, std::span<const uint8_t> data, bool loopback) { return node().send(to, data, loopback); }
std::vector<Player> players() { return node().players(); }
std::optional<PlayerInfo> player_info(Player player) { return node().player_info(player); }
Result set_local_info(const PlayerInfo& info) { return node().set_local_info(info); }
std::optional<Description> description() { return node().description(); }
Result set_description(const Description& description) { return node().set_description(description); }
std::vector<Address> host_addresses() { return node().host_addresses(); }
void dispatch() { node().dispatch(); }
uint64_t next_due_us() { return node().next_due_us(); }

} // namespace platform::net

namespace platform::host::net {

void take() { platform::net::node().take(); }
void leave() { platform::net::node().leave_quietly(); }
bool flush(uint64_t timeout_ms, std::string& error) { return platform::net::node().flush(timeout_ms, error); }
bool wait_players(uint32_t players, uint64_t timeout_ms, std::string& error) {
	return platform::net::node().wait_players(players, timeout_ms, error);
}

} // namespace platform::host::net
