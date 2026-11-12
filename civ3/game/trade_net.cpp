// The trade network's test of whether two cities are connected, and the
// deleting destructors of the network and of the path finder
// (civ3/include/civ3/game/trade_net.h).

#include "civ3/crt/runtime.h"
#include "civ3/game/trade_net.h"
#include "civ3/override.h"

CIV3_RECOMPILED(trade_net_free_arrays);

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

TradeNet scalar_deleting_destructor(rc::Cpu& c, TradeNet net, uint32_t flags) {
	net.vtable() = globals::trade_net_vtable;
	call_method(c, civ3_trade_net_free_arrays, net.addr);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(net.addr));
	return net;
}

// The path finder holds nothing to release: its destructor only puts its
// vtable back.
uint32_t path_finder_scalar_deleting_destructor(rc::Cpu& c, uint32_t finder, uint32_t flags) {
	rc::wr32(c.mem, finder, globals::path_finder_vtable);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(finder));
	return finder;
}

} // namespace civ3::trade_net

CIV3_ADAPTER(trade_net_connected, civ3::trade_net::connected);
CIV3_ADAPTER(trade_net_scalar_deleting_destructor, civ3::trade_net::scalar_deleting_destructor);
CIV3_ADAPTER(path_finder_scalar_deleting_destructor, civ3::trade_net::path_finder_scalar_deleting_destructor);
