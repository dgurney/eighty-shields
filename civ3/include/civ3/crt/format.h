#pragma once

#include "civ3/override.h"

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

} // namespace civ3::crt
