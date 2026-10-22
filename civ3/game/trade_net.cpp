// The trade network's test of whether two cities are connected
// (civ3/include/civ3/game/trade_net.h), the same code in both releases.

#include "civ3/game/trade_net.h"
#include "civ3/override.h"

namespace civ3::trade_net {

// The original indexes the table without checking the ids, and its `shl`
// takes the count modulo 32. Its result is in al; callers read nothing else
// of eax, which it leaves as it finds it where a city is missing or the two
// are the same (overrides.toml's returns = "al").
bool connected(rc::Cpu&, TradeNet net, City a, City b, int32_t player) {
	if (!a || !b) return false;
	if (a == b) return true;
	const uint32_t players = player == -1 ? 1u << (a.owner().get() & 31) | 1u << (b.owner().get() & 31)
	                                      : 1u << (static_cast<uint32_t>(player) & 31);
	const auto row = static_cast<uint32_t>(a.id().get()), column = static_cast<uint32_t>(b.id().get());
	return static_cast<uint32_t>(net.connections()[row][column].get()) & players;
}

} // namespace civ3::trade_net

CIV3_ADAPTER(trade_net_connected, civ3::trade_net::connected);
