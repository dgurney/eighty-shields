// Timers used by the engine. Message timers belong to a window and fire on
// its message thread; callback timers may run on another thread, except in
// deterministic replay, where the message pump advances them.
#pragma once

#include "platform/clock.h"

namespace rc { struct Cpu; }

// The holder of the proofs that a spin of the original may be waited out
// (Spin), which the recompiler writes into civ3_names.h. jgl.dll's code has
// none: a namespace jgl here would clash with the exe's code's own functions
// of that name, and the recompiler refuses a wait of jgl/overrides.toml.
namespace civ3::spins {
struct Proven;
}

namespace platform::timer {

uint32_t ticks(rc::Cpu& c);
int64_t frequency(rc::Cpu& c);
int64_t counter(rc::Cpu& c);
clock::Calendar local_time(rc::Cpu& c);
// The original's Sleep, nothing else: a wait that the original does not make
// is wait_until's.
void sleep(rc::Cpu& c, uint32_t ms);
uint32_t milliseconds(rc::Cpu& c);

// The proof that a cycle of the original's code calls nothing but the clock
// and writes no memory (docs/ARCHITECTURE.md, "Spins waited out"): the
// recompiler proves each wait that overrides.toml declares and writes its
// token, `civ3::spins::Proven::<function>_<wait>`, which nothing else can
// make. It carries the address of the cycle's first block.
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
// nothing the guest can see (no guest memory, no messages, no timers). In
// real time it sleeps until the clock reads `due`. In deterministic mode it
// moves the virtual clock on by what the spin's queries before its last
// would have, so that the caller's next query reads what the original's last
// one does; there a `due` not ahead of the clock traps, as it is not the
// condition's. CIV3R_WAITS=spin makes it return at once, the original's spin.
void wait_until(rc::Cpu& c, Spin spin, uint32_t due);

struct Callback {
	void (*tick)(rc::Cpu&, uint32_t id, void* user) = nullptr;
	void* user = nullptr;
};
uint32_t start_message(rc::Cpu& c, uint32_t window, uint32_t interval, Callback callback);
bool cancel_message(rc::Cpu& c, uint32_t window, uint32_t id);
uint32_t start_callback(rc::Cpu& c, uint32_t interval, uint32_t resolution, Callback callback, bool periodic);
uint32_t cancel_callback(rc::Cpu& c, uint32_t id);
bool post_tick(rc::Cpu& c, uint32_t window, void* timer_object);
bool post(rc::Cpu& c, uint32_t window, uint32_t message, uint32_t wparam, uint32_t lparam);

} // namespace platform::timer
