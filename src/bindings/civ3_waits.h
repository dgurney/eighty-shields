#pragma once

#include "platform/timer.h"
#include "platform/window.h"

// Proofs from main's recomp report at fab0444, keyed by the waits in
// civ3/overrides.toml. A new token requires a new proof on the oracle.
namespace civ3::spins {
struct Proven {
	static constexpr platform::timer::Spin credits_run_tick{0x004f8a96};
};
}

namespace civ3::rounds {
struct Proven {
	static constexpr platform::window::Round rank_view_show_round{0x0058968b};
	static constexpr platform::window::Round victory_screen_show_round{0x005ce88b};
};
}
