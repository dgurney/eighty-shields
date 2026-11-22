// The network session (platform/net.h) in the differential tester: only the
// network layer's functions with `platform = true` in civ3/overrides.toml call
// it (civ3/net/layer.cpp), and the tester runs their originals in their place,
// as for the platform's streams and heap, so nothing here is reached.
#include "platform/net.h"

#include <cstdlib>

namespace platform::net {

Result start(Listener*) { std::abort(); }
void stop() { std::abort(); }
Result host(const Description&, const PlayerInfo&) { std::abort(); }
Result find_hosts(const Guid&, const std::optional<Address>&, std::span<const uint8_t>) { std::abort(); }
void stop_finding() { std::abort(); }
Result join(const Address&, const PlayerInfo&, std::span<const uint8_t>, bool) { std::abort(); }
void stop_joining() { std::abort(); }
Result leave() { std::abort(); }
Result send(Player, std::span<const uint8_t>, bool) { std::abort(); }
std::vector<Player> players() { std::abort(); }
std::optional<PlayerInfo> player_info(Player) { std::abort(); }
Result set_local_info(const PlayerInfo&) { std::abort(); }
std::optional<Description> description() { std::abort(); }
Result set_description(const Description&) { std::abort(); }
std::vector<Address> host_addresses() { std::abort(); }
void dispatch() { std::abort(); }
uint64_t next_due_us() { std::abort(); }

} // namespace platform::net
