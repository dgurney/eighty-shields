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
Calendar calendar_fields(int64_t seconds, uint16_t milliseconds);
Calendar calendar(bool local);
int64_t utc_offset_seconds();
bool deterministic();
// CIV3R_WATCH=1 with deterministic mode: for watching a scripted session. The
// virtual clock runs no faster than the host's and the sound it renders is
// played, so the session looks and sounds as played, and plays the same game.
bool watching();
uint64_t now_us(); // since startup
uint64_t now_ns(); // since startup, at the host clock's resolution
// Called by the time-query APIs; in deterministic mode time moves forward a
// little on each query so polling loops terminate.
void on_query();
void advance_us(uint64_t us);
// The queries that a loop polling a clock makes from `now` on, the clock moved
// on by `step` before each one reads it, before the query that first reads
// `due` or later, which must be ahead of `now`: none when the next one does.
constexpr uint64_t queries_before(uint64_t now, uint64_t due, uint64_t step) {
	return (due - now - 1) / step;
}
// In deterministic mode, the virtual clock moved on as the time queries of a
// loop that polls it until it reads `due_us` would move it, but for the last
// of them: the caller's next query is that one (on_query's step, of a virtual
// clock at any microsecond). `due_us` is ahead of the clock.
void skip_queries_until_us(uint64_t due_us);
// Calendar time (UTC, microseconds since the Unix epoch).
int64_t unix_now_us();

} // namespace platform::clock
