// The guest's notion of time.
//
// Normally this is the host's monotonic clock. With CIV3R_DETERMINISTIC=1 it is
// a virtual clock instead: it starts at zero, advances by a fixed amount on
// every time query, jumps forward on Sleep and when the game waits for input
// with nothing pending, and timers fire on the main thread. Together with
// scripted input (CIV3R_SCRIPT) this makes a whole session reproducible, so
// game state can be compared across builds (golden-master testing).
#pragma once

#include <cstdint>
#include <ctime>

namespace platform::clock {

struct Calendar {
	std::tm fields;
	uint16_t milliseconds;
};
bool deterministic();
// CIV3R_WATCH=1 with deterministic mode: for watching a scripted session. The
// virtual clock runs no faster than the host's and the sound it renders is
// played, so the session looks and sounds as played, and plays the same game.
bool watching();
uint64_t now_us(); // since startup
void advance_us(uint64_t us);

} // namespace platform::clock
