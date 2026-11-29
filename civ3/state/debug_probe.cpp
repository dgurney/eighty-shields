// Game state probe for the debug overlay.

#include "civ3/game/game.h"
#include "platform/host/autotest.h"
#include "platform/host/overlay.h"
#include "civ3/guest/inspect.h"
#include "civ3/game/state.h"

namespace civ3::state {

namespace {

void read(platform::host::overlay::GameInfo& out) {
	const Game game = the_game();
	out.turn = game.turn();
	out.debug_bits = game.debug_bits();
	out.random = game.random().state();
	out.has_holdrand = false;
	if (const platform::host::autotest::RandState state = platform::host::autotest::rand_state()) {
		out.has_holdrand = true;
		out.holdrand = state();
	}
}

// The toggle sets or clears 4 (debug mode) and 8 (see
// everything) together; multiplayer clears them at its next test.
void set_debug_mode(bool on) {
	const Game game = the_game();
	const uint32_t bits = game.debug_bits();
	game.debug_bits() = on ? bits | 0xCu : bits & ~0xCu;
}

[[maybe_unused]] const bool registered = (platform::host::overlay::set_game_probe({read, set_debug_mode}), true);

} // namespace

} // namespace civ3::state
