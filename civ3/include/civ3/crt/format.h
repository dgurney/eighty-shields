#pragma once

#include "civ3/guest/bytes.h"
#include "civ3/crt/runtime.h"

#include <cstdio>
#include <string>

namespace civ3::crt {

// MSVC's %s formats a null guest string as this text (_output, 0x0064f8f6).
inline const char* string_arg(const rc::Cpu& c, gaddr<const char> address) {
	return address ? Bytes(c, address).str().data() : "(null)";
}

// Native callers supply host pointers and the integer type their format
// expects (%lu needs unsigned long even on hosts with 64-bit long). The
// callers use only integer, character and string conversions. They
// use the host formatter and return sprintf's character count.
//
// The guest's sprintf takes no buffer size, so the first snprintf measures the
// output and the second writes all of it: unbounded as the original, without
// the host's deprecated sprintf.
template <class... Args> uint32_t format(rc::Cpu& c, gaddr<char> buffer, gaddr<const char> fmt, Args... args) {
	const char* f = Bytes(c, fmt).str().data();
	int n = std::snprintf(nullptr, 0, f, args...);
	if (n >= 0) {
		std::string text(static_cast<size_t>(n), '\0');
		n = std::snprintf(text.data(), text.size() + 1, f, args...); // raw: the destination is a host string
		if (n >= 0) Bytes(c, buffer).copy(text.c_str(), text.size() + 1);
	}
	return static_cast<uint32_t>(n);
}

// Labels and script formats are resolved at runtime. These carry the arguments
// their source call sites supply to the MSVC 6 formatter.
uint32_t sprintf_msvc(rc::Cpu& c, uint32_t depth, gaddr<char> buffer, gaddr<const char> format, int32_t value);
uint32_t sprintf_msvc(rc::Cpu& c, uint32_t depth, gaddr<char> buffer, gaddr<const char> format, double value);
uint32_t sprintf_msvc(rc::Cpu& c, uint32_t depth, gaddr<char> buffer, gaddr<const char> format,
                        int32_t value, gaddr<const char> text);
uint32_t sprintf_msvc(rc::Cpu& c, uint32_t depth, gaddr<char> buffer, gaddr<const char> format,
                 gaddr<const char> text);
uint32_t sprintf_msvc(rc::Cpu& c, uint32_t depth, gaddr<char> buffer, gaddr<const char> format,
                 gaddr<const char> first, gaddr<const char> second);
uint32_t sprintf_msvc(rc::Cpu& c, uint32_t depth, gaddr<char> buffer, gaddr<const char> format,
                 gaddr<const char> first, gaddr<const char> second, gaddr<const char> third);

// Direct IP's fprintf(stream, line) reads any conversion arguments from
// the line itself, which starts just after the format argument.
uint32_t print_line_format(rc::Cpu& c, uint32_t depth, gaddr<CrtFile> stream, gaddr<const char> line);

} // namespace civ3::crt
