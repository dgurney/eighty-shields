#pragma once

#include "civ3/guest/bytes.h"
#include "civ3/crt/runtime.h"

#include <cstdio>
#include <string>

namespace civ3::crt {

// MSVC's %s formats a null string as "(null)" (_output, 0x0064f8f6).
inline const char* string_arg(gaddr<const char> address) {
	return address ? Bytes(address).str().data() : "(null)";
}

// Unbounded sprintf via two-pass snprintf; callers pass host pointers and exact format types.
template <class... Args> uint32_t format(gaddr<char> buffer, gaddr<const char> fmt, Args... args) {
	const char* f = Bytes(fmt).str().data();
	int n = std::snprintf(nullptr, 0, f, args...);
	if (n >= 0) {
		std::string text(static_cast<size_t>(n), '\0');
		n = std::snprintf(text.data(), text.size() + 1, f, args...); // raw: the destination is a host string
		if (n >= 0) Bytes(buffer).copy(text.c_str(), text.size() + 1);
	}
	return static_cast<uint32_t>(n);
}

// Labels and script formats are resolved at runtime. These carry the arguments
// their source call sites supply to the MSVC 6 formatter.
uint32_t sprintf_msvc(gaddr<char> buffer, gaddr<const char> format, int32_t value);
uint32_t sprintf_msvc(gaddr<char> buffer, gaddr<const char> format, double value);
uint32_t sprintf_msvc(gaddr<char> buffer, gaddr<const char> format, int32_t value, gaddr<const char> text);
uint32_t sprintf_msvc(gaddr<char> buffer, gaddr<const char> format, gaddr<const char> text);
uint32_t sprintf_msvc(gaddr<char> buffer, gaddr<const char> format, gaddr<const char> first, gaddr<const char> second);
uint32_t sprintf_msvc(gaddr<char> buffer, gaddr<const char> format, gaddr<const char> first, gaddr<const char> second, gaddr<const char> third);

// Direct IP's fprintf(stream, line) reads any conversion arguments from
// the line itself, which starts just after the format argument.
uint32_t print_line_format(gaddr<CrtFile> stream, gaddr<const char> line);

} // namespace civ3::crt
