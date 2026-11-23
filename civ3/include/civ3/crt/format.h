#pragma once

#include "civ3/guest/override.h"

#include <cstdio>

namespace civ3::crt {

// MSVC's %s formats a null guest string as this text (_output, 0x0064f8f6).
// ptr(c, 0) points at the inaccessible start of the guest reservation.
inline const char* string_arg(const rc::Cpu& c, uint32_t address) {
	return address ? ptr(c, address) : "(null)";
}

// Native callers supply host pointers and the integer type their format
// expects (%lu needs unsigned long even on hosts with 64-bit long). The
// callers use only integer, character and string conversions. They
// need neither a guest va_list nor the CRT's formatting engine. The result
// stays in eax for callers that pass on sprintf's character count.
//
// The guest's sprintf takes no buffer size, so the first snprintf measures the
// output and the second writes all of it: unbounded as the original, without
// the host's deprecated sprintf.
template <class... Args> uint32_t format(rc::Cpu& c, uint32_t buffer, uint32_t fmt, Args... args) {
	const char* f = ptr(c, fmt);
	int n = std::snprintf(nullptr, 0, f, args...);
	if (n >= 0) {
		n = std::snprintf(ptr(c, buffer), static_cast<size_t>(n) + 1, f, args...); // raw: told below
		RC_AUDIT_WRITE(buffer, static_cast<uint32_t>(n) + 1);
	}
	c.eax = static_cast<uint32_t>(n);
	return c.eax;
}

// The compatibility formatting (civ3/crt/output.cpp) of a guest format with
// the arguments of a guest va_list, for callers whose formats or arguments
// the game does not fix, from `depth` bytes below c.esp (civ3::call_at):
// into `buffer`, at most `count` bytes, as _vsnprintf formats, the count of
// characters, or -1 where they did not fit, and a terminator where there is
// room for it; or to a stream that fopen opened, as fprintf formats in the
// stream's lock, the count of characters or -1.
uint32_t format_list(rc::Cpu& c, uint32_t depth, uint32_t buffer, uint32_t count, uint32_t format, uint32_t argptr);
uint32_t print_list(rc::Cpu& c, uint32_t depth, uint32_t stream, uint32_t format, uint32_t argptr);

} // namespace civ3::crt
