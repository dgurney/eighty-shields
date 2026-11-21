// What the platform sees of a round of a loop that redraws, for
// platform::window::frame_wait (platform/rounds.h; docs/ARCHITECTURE.md,
// "Repeated rounds waited out"): the clock's readings, the guest code the
// platform runs and the effects that guest code asks for besides drawing.
#pragma once

#include "platform/rounds.h"

#include <cstdint>

namespace platform::host::rounds {

// A reading of milliseconds() or ticks() on the calling thread, its value.
void reading(uint32_t ms);
// A reading of another clock on the calling thread (the performance counter,
// the calendar).
void untimed_reading();
// The platform calls guest code (a window procedure, a timer's callback, an
// exit callback, a DLL's entry), from any thread. It wakes a frame_wait that
// sleeps.
void guest_ran();
// An effect that guest code asks of the platform, besides drawing, reading
// the clock and peeking at messages: a sound started, stopped or changed, a
// file written, the pointer or a window changed, a timer or a message
// started, and the like (`what` names it, for the repeat check's message).
// Of any thread.
void effect(const char* what);
uint64_t effects();
// The last effect's name, "" before any.
const char* last_effect();

// The round since the last take on the calling thread, which begins the next:
// what the platform saw, `same_loop` where the last take was of `token` at
// `esp` too.
platform::rounds::Seen take(uint32_t token, uint32_t esp);

// Whether a frame_wait sleeps now, so that guest_ran wakes it.
void sleeping(bool on);
// Whether the platform ran guest code since the calling thread's last take:
// a timer's callback on its own thread between the take and sleeping(true),
// which no wake reaches.
bool guest_ran_since_take();

// The repeat check's hash of guest memory (rounds.cpp says what it covers),
// with the stack of the calling thread left out below `esp`; the bytes it
// covers are added to `*bytes`.
uint64_t memory_hash(uint32_t esp, uint64_t* bytes = nullptr);

} // namespace platform::host::rounds
