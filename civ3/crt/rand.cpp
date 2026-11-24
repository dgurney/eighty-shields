// The C runtime's random number generator (MSVC 6, multithreaded): a linear
// congruential generator with its state per thread, seeded with 1.
//
// The sequence affects game setup (civ3/ui/front_end.cpp and player_setup.cpp),
// city upkeep (civ3/game/city_upkeep.cpp) and save_nonce (save_body.cpp).
// Host rand has a different sequence, so both functions are the original's
// arithmetic. The original keeps the state in the thread's data block
// (_tiddata's _holdrand at 0x14), which _getptd (0x0064dc93) makes and
// _initptd (0x0064dc80) seeds with 1, and which of _getptd's callers only
// rand (0x0064a20e) and srand (0x0064a201) read or write; here it is the
// host thread's, which is the guest thread's: each guest thread is a host
// thread of its own (rc::attach_thread binds one to the calling host thread,
// runtime/src/thread.cpp), the main one (src/main.cpp) and those of
// timeSetEvent's timers (platform/src/callback_timer.cpp), which run only
// timer_callback_tick (civ3/engine/timer.cpp), whose direct callback nothing
// sets but to 0, so that only the main thread calls rand and srand.
// win_main seeds it (0x0056c1fa); the only other srand, GameSpy's pinger's
// (0x006389de, in 0x006388e0), is in a library that is dropped
// (civ3/libs/gamespy.cpp). The state hash and the debug overlay take
// it in place of the block's (rand_state, which src/game_start.cpp
// registers), on the main thread: autotest::tick runs the hash from
// pump_host_events (platform/src/window.cpp), which takes SDL's events and so
// runs on it, and the overlay's frame is built in display::present, which
// the game calls; no thread of the platform's but the timers' is a guest one.
//
// Both are the platform's (overrides.toml): the tester, which compares the
// guest's block, runs the originals in their place.

#include "civ3/crt/runtime.h"
#include "civ3/guest/override.h"

namespace {

thread_local uint32_t holdrand = 1;

} // namespace

uint32_t civ3::crt::rand_state() { return holdrand; }

void civ3::crt::srand(rc::Cpu&, uint32_t seed) { holdrand = seed; }

uint32_t civ3::crt::rand(rc::Cpu&) {
	holdrand = holdrand * 214013u + 2531011u;
	return holdrand >> 16 & 0x7FFF;
}

CIV3_ADAPTER(srand, civ3::crt::srand);
CIV3_ADAPTER(rand, civ3::crt::rand);
