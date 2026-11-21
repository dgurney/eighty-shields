// The decisions of platform::window::frame_wait (docs/ARCHITECTURE.md,
// "Repeated rounds waited out"), pure so that the game's platform and the
// tester's (tools/tester/platform/frame_wait.cpp) take the same ones, and
// ctest's rounds test checks them: whether real time sleeps after a round,
// whether a round is one that real time drops, and the slot of a round that
// is not slept after.
#pragma once

#include <algorithm>
#include <cstdint>
#include <optional>

namespace platform::rounds {

// What a round did, as the platform saw it, from one frame_wait call to the
// next of the calling thread.
struct Seen {
	// The call before was of the same round's token and esp: the round is one
	// of the loop's, not what ran before the loop.
	bool same_loop = false;
	// Its readings of milliseconds() and ticks(), the first and the last.
	uint32_t readings = 0;
	uint32_t first = 0, last = 0;
	// A reading of another clock (the performance counter, the calendar),
	// which no still places.
	bool untimed = false;
	// The platform ran guest code: a window procedure for any message, a
	// timer's callback.
	bool guest_ran = false;
};

// Whether `a` comes before `b` on the millisecond clock, which wraps: by the
// signed difference, as wait_until compares.
constexpr bool before(uint32_t a, uint32_t b) { return static_cast<int32_t>(a - b) < 0; }

// Whether real time sleeps after the round `r` until `until`, its still at
// its first reading (nullopt while it animates), with the clock at `now` and
// `pending` whether an input message waits in the queue: only where the round
// is the loop's, made a reading and no other clock's, the platform ran no
// guest code in it, nothing waits, and both its last reading and now are
// before the still's end.
constexpr bool would_sleep(const Seen& r, std::optional<uint32_t> until, uint32_t now, bool pending) {
	return r.same_loop && r.readings != 0 && until.has_value() && !r.untimed && !r.guest_ran && !pending &&
	       before(r.last, *until) && before(now, *until);
}

// Whether `r`, the round after one that real time would sleep after until
// `until`, is one that real time drops or delays: the loop's, the platform ran
// no guest code in it, and its first reading is before `until` (one that made
// none is inside). A round whose first reading is before the end and a later
// one at it or past it began in the original before the end, where real time
// begins it after: it must repeat the round before as much as one wholly
// inside, or the sleep moved what it does. Only a round that leaves the cycle
// and comes back reads the clock more than once (the ranking's phase's start),
// so this also holds the stills to the rule that a sleep is followed by a
// round of the cycle: a still claimed for a round after which the loop leaves
// without guest code run by the platform fails at the next call where the
// loop comes back, and at the run's end where it does not (the tester).
constexpr bool dropped(const Seen& r, uint32_t until) {
	return r.same_loop && !r.guest_ran && (r.readings == 0 || before(r.first, until));
}

// A round that real time does not sleep after is held to a slot of its own of
// `slot_us`: the end of the slot after the one that ended at `deadline_us`,
// or now where the round took longer.
constexpr uint64_t slot_end(uint64_t deadline_us, uint64_t now_us, uint64_t slot_us) {
	return std::max(deadline_us + slot_us, now_us);
}

// A slot: a frame of the display's UpdateRate, as the blit charge's
// (platform/src/surface.cpp, charge_window_blit).
constexpr uint64_t slot_us(int update_rate) { return 1000000 / static_cast<uint64_t>(update_rate); }

} // namespace platform::rounds
