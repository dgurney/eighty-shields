// What the debug overlay (platform/include/platform/host/overlay.h) reads of the game, which
// takes the typed views and the game's globals: it builds with the value
// hash, without overrides too.

#include "civ3/game/game.h"
#include "platform/host/autotest.h"
#include "platform/host/overlay.h"
#include "rc/runtime.h"

namespace civ3::state {

namespace {

void read(platform::host::overlay::GameInfo& out) {
	uint8_t* mem = rc::mem();
	const Game game(mem, globals::game);
	out.turn = game.turn();
	out.debug_bits = game.debug_bits();
	out.random = game.random().state();
	// The C runtime's rand, as the value hash finds it: the hand-written
	// one's state, or the original's in the main thread's data block.
	out.has_holdrand = false;
	if (const platform::host::autotest::RandState state = platform::host::autotest::rand_state()) {
		out.has_holdrand = true;
		out.holdrand = state();
	} else if (const rc::GuestThread* t = rc::current_thread()) {
		const uint32_t tls = t->teb + 0xE10 + 4 * rc::rd32(mem, globals::__tlsindex);
		if (const uint32_t ptd = rc::rd32(mem, tls)) {
			out.has_holdrand = true;
			out.holdrand = rc::rd32(mem, ptd + 0x14);
		}
	}
}

// The toggle sets or clears 4 (debug mode) and 8 (see
// everything) together; multiplayer clears them at its next test.
void set_debug_mode(bool on) {
	const Game game(rc::mem(), globals::game);
	const uint32_t bits = game.debug_bits();
	game.debug_bits() = on ? bits | 0xCu : bits & ~0xCu;
}

[[maybe_unused]] const bool registered = (platform::host::overlay::set_game_probe({read, set_debug_mode}), true);

} // namespace

} // namespace civ3::state
