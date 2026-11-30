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

} // namespace detail

} // namespace civ3
