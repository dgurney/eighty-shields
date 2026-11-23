// The platform's frame_wait (platform/window.h) in the tester: it returns at
// once and changes nothing, so that the hand-written loop must match the
// original on everything, the clock's cell included. It also checks the
// rounds that the real wait would drop, as the game's deterministic mode does
// (docs/ARCHITECTURE.md, "Repeated rounds waited out"), on the test's world of
// rounds (gen-stubs' marks::rounds, which the end screens' states make): a
// round that the real wait drops must leave memory as the round before it left
// it, and make the same calls, or the state fails here.
#include "civ3/guest/override.h"
#include "platform/rounds.h"
#include "platform/window.h"
#include "tester_clock.h"

#include <cstdio>
#include <cstring>
#include <vector>

extern "C" {
extern uint32_t civ3_tester_stack_floor;
extern const uint32_t* civ3_tester_regions;
extern uint32_t civ3_tester_region_count;
extern const uint64_t* civ3_tester_touched;
extern uint64_t civ3_tester_run;
extern void (*civ3_tester_run_end)(rc::Cpu&);
}

namespace platform::window {

namespace {

using namespace tester_clock;
constexpr uint32_t page_size = 0x1000;

uint32_t rd(const rc::Cpu& c, uint32_t at) { return rc::rd32(c.mem, at); }

bool touched(uint32_t page) { return civ3_tester_touched[page >> 18] >> ((page >> 12) & 63) & 1; }

// Memory as a round left it: the touched pages of the state's regions but
// those below esp, with what the round compares apart, or that is the test's
// own bookkeeping, zeroed: the clock's cell and the rounds' world's record of
// its reads (the clock, as in wait_until's tests), the call log's count, hash,
// place and entries (compared as entries), and the queue of results' place
// (the answers of what the stubs stand for, which the loop reads none of).
struct Memory {
	std::vector<uint32_t> pages;
	std::vector<uint8_t> bytes;
};

Memory memory_of(const rc::Cpu& c) {
	Memory m;
	const uint32_t world = rd(c, ROUNDS_WORLD), log_end = rd(c, LOG_END);
	struct Span {
		uint32_t from, to;
	};
	const Span apart[] = {
	    {CLOCK, CLOCK + 4},
	    {world + ROUND_NEXT, world + ROUND_NEXT + 4},
	    {world + ROUND_READINGS, world + ROUND_RING + 4 * ROUND_RING_SIZE},
	    {LOG_COUNT, LOG_PTR + 4},
	    {log_end - LOG_SIZE, log_end},
	    {RESULTS, RESULTS + 4},
	    {civ3_tester_stack_floor, c.esp},
	};
	for (uint32_t k = 0; k < civ3_tester_region_count; ++k) {
		const uint32_t base = civ3_tester_regions[2 * k], size = civ3_tester_regions[2 * k + 1];
		for (uint64_t page = base; page < uint64_t{base} + size; page += page_size) {
			const uint32_t at = static_cast<uint32_t>(page);
			if (!touched(at) || (at + page_size <= c.esp && at >= civ3_tester_stack_floor)) continue;
			m.pages.push_back(at);
			const size_t from = m.bytes.size();
			m.bytes.insert(m.bytes.end(), c.mem + at, c.mem + at + page_size);
			for (const Span& s : apart) {
				const uint32_t lo = s.from > at ? s.from : at, hi = s.to < at + page_size ? s.to : at + page_size;
				if (lo < hi) std::memset(m.bytes.data() + from + (lo - at), 0, hi - lo);
			}
		}
	}
	return m;
}

// The call log's entries since `from`, the place it had then, where the log
// holds them all.
bool entries_since(const rc::Cpu& c, uint32_t from, std::vector<uint32_t>& out) {
	out.clear();
	const uint32_t ptr = rd(c, LOG_PTR);
	if (ptr >= rd(c, LOG_END)) return false;
	for (uint32_t at = from; at < ptr; at += 4) out.push_back(rd(c, at));
	return true;
}

// The run so far, from its first call: the token and esp of the last call,
// the rounds' world's counts then, what the round that real time would sleep
// after left, and the calls the last round made.
struct Run {
	uint64_t run = ~uint64_t{0};
	bool called = false;
	uint32_t token = 0, esp = 0;
	uint32_t readings = 0, dispatched = 0, log_ptr = 0, log_count = 0, round_calls = 0;
	bool armed = false;
	uint32_t until = 0;
	Memory memory;
	bool have_entries = false;
	std::vector<uint32_t> entries;
};
Run g_run;

[[noreturn]] void fail(rc::Cpu& c, uint32_t token, const char* what, uint32_t at = 0) {
	static char text[256];
	std::snprintf(text, sizeof text, "frame_wait: %s (at %08x) in the cycle at %08x", what, at, token);
	rc::trap(c, token, text);
}
[[noreturn]] void fail(rc::Cpu& c, Round round, const char* what, uint32_t at = 0) { fail(c, round.address(), what, at); }

// A sleep must be followed by a round: where a wait would sleep after a round
// and the loop then leaves, real time delays the exit, which no later call
// sees. So a run that ends with a wait armed fails (lifted.cpp calls this as
// the run returns, inside it).
void at_run_end(rc::Cpu& c) {
	if (g_run.run != civ3_tester_run || !g_run.armed) return;
	g_run.armed = false;
	fail(c, g_run.token, "the run ended after a round that the real wait would sleep after", g_run.until);
}
const struct RunEnd {
	RunEnd() { civ3_tester_run_end = at_run_end; }
} g_run_end;

} // namespace

void frame_wait(rc::Cpu& c, Round round, Still still) {
	if (rd(c, ROUNDS_MARK) != ROUNDS_MAGIC) fail(c, round, "the state has no rounds' world (gen-stubs' marks::rounds)");
	const uint32_t world = rd(c, ROUNDS_WORLD);
	Run& r = g_run;
	if (r.run != civ3_tester_run) r = Run{.run = civ3_tester_run};
	// The round as the platform sees it.
	platform::rounds::Seen seen;
	seen.same_loop = r.called && r.token == round.address() && r.esp == c.esp;
	const uint32_t readings = rd(c, world + ROUND_READINGS);
	if (r.called) {
		seen.readings = readings - r.readings;
		if (seen.readings > ROUND_RING_SIZE) fail(c, round, "a round read the clock more often than the tester follows", seen.readings);
		const auto ring = [&](uint32_t n) { return rd(c, world + ROUND_RING + 4 * (n % ROUND_RING_SIZE)); };
		if (seen.readings) {
			seen.first = ring(r.readings);
			seen.last = ring(readings - 1);
		}
	}
	const uint32_t dispatched = rd(c, world + ROUND_DISPATCHED);
	seen.guest_ran = dispatched != r.dispatched;
	// In the tester's world time moves at the clock's reads alone, and the round's
	// pumps come after its draw's read: input waits at the round's end only where
	// the wait is not there.
	if (rd(c, world + ROUND_PENDING) && !rd(c, world + ROUND_TAKEN))
		fail(c, round, "input waits that the round's pumps would take: the wait is not at the round's end");
	const std::optional<uint32_t> until = seen.readings ? still(seen.first) : std::nullopt;
	const bool sleep = platform::rounds::would_sleep(seen, until, rd(c, CLOCK), false);
	const bool dropped = r.armed && platform::rounds::dropped(seen, r.until);
	std::vector<uint32_t> entries;
	const bool have_entries = r.called && entries_since(c, r.log_ptr, entries);
	if (dropped || sleep) {
		Memory now = memory_of(c);
		if (dropped) {
			// The same pages, the same bytes: no write, nothing touched anew.
			size_t k = 0;
			for (; k < now.pages.size() && k < r.memory.pages.size(); ++k)
				if (now.pages[k] != r.memory.pages[k]) break;
			if (k < now.pages.size() || k < r.memory.pages.size())
				fail(c, round, "a round that real time drops touched other memory than the round before",
				     k < now.pages.size() ? now.pages[k] : r.memory.pages[k]);
			for (size_t b = 0; b < now.bytes.size(); ++b)
				if (now.bytes[b] != r.memory.bytes[b])
					fail(c, round, "a round that real time drops changed memory", now.pages[b / page_size] + static_cast<uint32_t>(b % page_size));
			// The same calls, by their count and, where the log holds them, their
			// entries.
			if (rd(c, LOG_COUNT) - r.log_count != r.round_calls)
				fail(c, round, "a round that real time drops made another number of calls than the round before", rd(c, LOG_COUNT) - r.log_count);
			if (have_entries && r.have_entries && entries != r.entries)
				fail(c, round, "a round that real time drops made other calls than the round before", rd(c, LOG_PTR));
		}
		if (sleep) {
			r.armed = true;
			r.until = *until;
			r.memory = std::move(now);
		} else {
			r.armed = false;
		}
	} else {
		r.armed = false;
	}
	r.called = true;
	r.token = round.address();
	r.esp = c.esp;
	r.readings = readings;
	r.dispatched = dispatched;
	r.log_ptr = rd(c, LOG_PTR);
	r.have_entries = have_entries;
	r.entries = std::move(entries);
	r.round_calls = rd(c, LOG_COUNT) - r.log_count;
	r.log_count = rd(c, LOG_COUNT);
}

} // namespace platform::window
