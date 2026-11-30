// The traps of the original's vtable slots that the port has no function
// for: a pure virtual call, and a slot whose function was left out.
#pragma once

#include "platform/log.h"

#include <cstdint>

namespace civ3 {

namespace detail {

[[noreturn]] inline void vtable_purecall_trap(const char* table, uint32_t slot, const char* target) {
	platform::fatal("pure virtual call: %s slot 0x%x (%s)", table, slot, target);
}

[[noreturn]] inline void vtable_dropped_trap(const char* table, uint32_t slot, const char* target) {
	platform::fatal("dropped virtual slot called: %s slot 0x%x (%s)", table, slot, target);
}

// A slot whose function takes more words than the slot's callers pass,
// which would read past them.
[[noreturn]] inline void vtable_short_call_trap(const char* target, uint32_t passed, uint32_t needed) {
	platform::fatal("%s called with %u words, needs %u", target, passed, needed);
}

} // namespace detail

} // namespace civ3
