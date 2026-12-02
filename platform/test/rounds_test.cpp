// Check the Rust decisions frame_wait uses for sleeping, dropping, and pacing.

#include "civ3-window/src/bridge.rs.h"

#include <cstdint>
#include <cstdio>
#include <optional>

using Seen = platform::window_bridge::NativeSeen;
using platform::window_bridge::before;
using platform::window_bridge::dropped;
using platform::window_bridge::slot_end;
using platform::window_bridge::slot_us;

static bool would_sleep(Seen r, std::optional<uint32_t> until, uint32_t now, bool pending) {
	return platform::window_bridge::would_sleep(r, until.has_value(), until.value_or(0), now, pending);
}

static int g_fail = 0;
#define CHECK(cond)                                                \
	do {                                                           \
		if (!(cond)) {                                             \
			++g_fail;                                              \
			std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
		}                                                          \
	} while (0)

// A round of the loop that read the clock once, at `t`.
static Seen read_at(uint32_t t) {
	Seen r{};
	r.same_loop = true;
	r.readings = 1;
	r.first = r.last = t;
	return r;
}

static void sleeping() {
	const Seen r = read_at(1000);
	CHECK(would_sleep(r, 1100, 1010, false));
	// Still animating, or the still's end at the reading or before it.
	CHECK(!would_sleep(r, std::nullopt, 1010, false));
	CHECK(!would_sleep(r, 1000, 1000, false));
	CHECK(!would_sleep(r, 999, 990, false));
	// Now at or past the end.
	CHECK(!would_sleep(r, 1100, 1100, false));
	CHECK(!would_sleep(r, 1100, 1200, false));
	// The last reading at or past the end, though the first is before it.
	Seen two = r;
	two.readings = 2;
	two.last = 1100;
	CHECK(!would_sleep(two, 1100, 1050, false));
	two.last = 1099;
	CHECK(would_sleep(two, 1100, 1099, false));
	// Input waits, guest code ran, another clock read, no reading, not the loop's.
	CHECK(!would_sleep(r, 1100, 1010, true));
	Seen guest = r;
	guest.game_code_ran = true;
	CHECK(!would_sleep(guest, 1100, 1010, false));
	Seen untimed = r;
	untimed.untimed = true;
	CHECK(!would_sleep(untimed, 1100, 1010, false));
	Seen none = r;
	none.readings = 0;
	CHECK(!would_sleep(none, 1100, 1010, false));
	Seen first = r;
	first.same_loop = false;
	CHECK(!would_sleep(first, 1100, 1010, false));
}

static void wrapping() {
	// The clock wraps: a reading before 0 and an end past it.
	const Seen r = read_at(0xfffffff0u);
	CHECK(before(0xfffffff0u, 0x10u));
	CHECK(!before(0x10u, 0xfffffff0u));
	CHECK(would_sleep(r, 0x10u, 0xfffffffau, false));
	CHECK(would_sleep(r, 0x10u, 0x0fu, false));
	CHECK(!would_sleep(r, 0x10u, 0x10u, false));
	CHECK(!would_sleep(r, 0xffffffe0u, 0xfffffff8u, false));
	// Ahead by less than half the clock's range; more than half ahead is
	// behind (the stills end at most INT32_MAX ahead).
	CHECK(before(0, 0x7fffffffu));
	CHECK(!before(0, 0x80000001u));
	CHECK(!would_sleep(read_at(0), 0x80000001u, 1, false));
	CHECK(dropped(read_at(0xffffffffu), 0x5u));
	CHECK(!dropped(read_at(0x5u), 0x5u));
}

static void dropping() {
	CHECK(dropped(read_at(1099), 1100));
	CHECK(!dropped(read_at(1100), 1100));
	CHECK(!dropped(read_at(1101), 1100));
	// A round that read nothing is inside.
	Seen none{};
	none.same_loop = true;
	CHECK(dropped(none, 1100));
	// Guest code ran: the input it handled is the round's.
	Seen guest = read_at(1050);
	guest.game_code_ran = true;
	CHECK(!dropped(guest, 1100));
	// Another loop's, or the first of the loop.
	Seen other = read_at(1050);
	other.same_loop = false;
	CHECK(!dropped(other, 1100));
	// Begun before the end and gone past it: its first reading decides.
	Seen straddles = read_at(1090);
	straddles.readings = 2;
	straddles.last = 1110;
	CHECK(dropped(straddles, 1100));
	straddles.first = 1100;
	CHECK(!dropped(straddles, 1100));
	// Another clock read: still dropped, so its changes show.
	Seen untimed = read_at(1050);
	untimed.untimed = true;
	CHECK(dropped(untimed, 1100));
}

static void slots() {
	const uint64_t slot = slot_us(60);
	CHECK(slot == 16666);
	CHECK(slot_us(120) == 8333);
	// The next slot after the last, or now where the round took longer.
	CHECK(slot_end(1000000, 1005000, slot) == 1016666);
	CHECK(slot_end(1000000, 1016666, slot) == 1016666);
	CHECK(slot_end(1000000, 1020000, slot) == 1020000);
	// A first round, or one after a sleep: its slot from now.
	CHECK(slot_end(0, 5000000, slot) == 5000000);
	// Slots in a row keep their pace without drifting.
	uint64_t end = 0, now = 1000000;
	for (int k = 0; k < 60; ++k) {
		end = slot_end(end, now, slot);
		now = end + 100;
	}
	CHECK(end == 1000000 + 59 * slot);
}

int main() {
	sleeping();
	wrapping();
	dropping();
	slots();
	if (g_fail) {
		std::printf("%d failed\n", g_fail);
		return 1;
	}
	std::printf("rounds: ok\n");
	return 0;
}
