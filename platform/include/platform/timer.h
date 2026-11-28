// The clocks, the waits in place of the original's spins, and the engine's
// timers.
#pragma once

#include "platform/clock.h"

// The holder of the proofs that a spin of the original may be waited out
// (Spin), civ3/include/civ3/guest/symbols.h. jgl.dll's code has none.
namespace civ3::spins {
struct Proven;
}

namespace platform::timer {

int64_t frequency();
int64_t counter();
clock::Calendar local_time();
// The original's Sleep, nothing else: a wait that the original does not make
// is wait_until's.
void sleep(uint32_t ms);
uint32_t milliseconds();

// Proof token that a cycle of the original's code calls nothing but the clock
// and writes no memory: only `civ3::spins::Proven` can construct one. It
// carries the address of the cycle's first block.
class Spin {
public:
	constexpr uint32_t address() const { return address_; }

private:
	constexpr explicit Spin(uint32_t address) : address_(address) {}
	uint32_t address_;
	friend struct civ3::spins::Proven;
};

// Where the original spins on the cycle `spin` until milliseconds() reads
// `due` (in its domain, compared by wrap-safe difference): a wait in its
// place, after the caller's own test of the time failed. It may return at
// any time, and the caller tests the original's condition again; it does
// nothing the game can see (none of its memory, no events, no timers). In
// real time it sleeps until the clock reads `due`. In deterministic mode it
// moves the virtual clock on by what the spin's queries before its last
// would have, so that the caller's next query reads what the original's last
// one does; there a `due` not ahead of the clock traps, as it is not the
// condition's. CIV3R_WAITS=spin makes it return at once, the original's spin.
void wait_until(Spin spin, uint32_t due);

struct Callback {
	void (*tick)(uint32_t id, void* user) = nullptr;
	void* user = nullptr;
};

// How a timer's ticks come.
enum class Firing : uint8_t {
	// Periodic, on the window's thread: a tick is the window's lowest
	// priority event (platform/window.h), which a pump that looks for it gets
	// once nothing posted, no input and no painting is ahead of it. The next
	// is due its interval (at least 10 ms) after.
	queued,
	// Periodic or once, on a thread of its own; in deterministic mode at the
	// first taking in of the host's events once it is due.
	threaded,
};
// A timer started: its id, or 0 where none could be made. A queued timer is
// always periodic; started again for the same callback user, it keeps its
// id, with the new interval.
uint32_t start(Firing firing, uint32_t interval, bool periodic, Callback callback);
// False where there is no such timer (a threaded one that ran once is gone).
bool cancel(Firing firing, uint32_t id);

} // namespace platform::timer
