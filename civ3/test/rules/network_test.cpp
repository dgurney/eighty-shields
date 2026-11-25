#include "civ3/test/rules/harness.h"

#include "civ3/net/layer_globals.h"
#include "civ3/net/multiplayer.h"

namespace {

using namespace civ3;
using namespace civ3::rule_test;

template <auto Query>
void test_network_phases(Harness& h) {
	h.load_save("saves/rome_multiplayer.SAV");
	Context& ctx = h.ctx();
	Field<net::LayerState> phase = net::net_globals::multiplayer_state(ctx);
	const net::LayerState previous = phase;
	// Original layer startup, host, join and close write these phases
	// (0x00499f89, 0x0049aa15/0x0049aa3d, 0x0049ac44/0x0049ac9f,
	// 0x004999d1/0x00499c3a). The queries read only this field.
	struct Case {
		const char* name;
		net::LayerState value;
	};
	constexpr Case phases[] = {
		{"none", net::layer_none},
		{"started", net::layer_started},
		{"hosting", net::layer_hosting},
		{"joining", net::layer_joining},
		{"host", net::layer_host},
		{"joined", net::layer_joined},
		{"closing", net::layer_closing},
	};
	for (const Case& state : phases) {
		phase = state.value;
		const bool answer = direct<Query>(ctx);
		phase = previous;
		h.check(state.name, Record().add("answer", answer));
	}
}

CIV3_RULE_TEST("network", "is_multiplayer", "0x00499fe0", test_network_phases<net::is_multiplayer>);
CIV3_RULE_TEST("network", "is_multiplayer_host", "0x00499fc0", test_network_phases<net::is_multiplayer_host>);
CIV3_RULE_TEST("network", "is_single_player", "0x0047b540", test_network_phases<net::is_single_player>);
CIV3_RULE_TEST("network", "mp_layer_is_multiplayer", "0x0047b530", test_network_phases<net::layer_is_multiplayer>);

} // namespace
