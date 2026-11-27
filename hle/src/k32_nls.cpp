// KERNEL32: code pages and locale-dependent string functions. The game is an
// ANSI (Windows-1252) program; that is the only code page provided.

#include "platform/cp1252.h"
#include "hle/hle.h"

#include <algorithm>

namespace hle {

namespace {

int32_t len_or(uint32_t p, int32_t n) { return n < 0 ? static_cast<int32_t>(cstr(p).size()) + 1 : n; }

} // namespace

HLE_API("kernel32", GetACP, 0) { return 1252; }
HLE_API("kernel32", GetOEMCP, 0) { return 437; }

HLE_API("kernel32", GetCPInfo, 2) {
	const uint32_t p = A(1);
	std::memset(gw(p, 20), 0, 20);
	wr32(p, 1);       // MaxCharSize
	wr8(p + 4, '?');  // DefaultChar
	return 1;
}

HLE_API("kernel32", MultiByteToWideChar, 6) {
	const uint32_t src = A(2), dst = A(4), dst_len = A(5);
	const int32_t n = len_or(src, static_cast<int32_t>(A(3)));
	if (!dst_len) return static_cast<uint32_t>(n);
	if (static_cast<uint32_t>(n) > dst_len) {
		set_last_error(ERROR_INSUFFICIENT_BUFFER);
		return 0;
	}
	platform::cp1252::widen(c.mem + src, reinterpret_cast<char16_t*>(c.mem + dst), n);
	return static_cast<uint32_t>(n);
}

HLE_API("kernel32", WideCharToMultiByte, 8) {
	const uint32_t src = A(2), dst = A(4), dst_len = A(5);
	int32_t n = static_cast<int32_t>(A(3));
	if (n < 0) n = static_cast<int32_t>(rc::read_wstr(src).size()) + 1;
	if (!dst_len) return static_cast<uint32_t>(n);
	if (static_cast<uint32_t>(n) > dst_len) {
		set_last_error(ERROR_INSUFFICIENT_BUFFER);
		return 0;
	}
	platform::cp1252::narrow(reinterpret_cast<char16_t*>(c.mem + src), c.mem + dst, n);
	wrnz32(A(7), 0);
	return static_cast<uint32_t>(n);
}

HLE_API("kernel32", GetStringTypeA, 5) {
	const uint32_t src = A(2), out = A(4);
	const int32_t n = len_or(src, static_cast<int32_t>(A(3)));
	platform::cp1252::byte_types(c.mem + src, reinterpret_cast<uint16_t*>(c.mem + out), n, A(1) == 1);
	return 1;
}

HLE_API("kernel32", GetStringTypeW, 4) {
	const uint32_t src = A(1), out = A(3);
	int32_t n = static_cast<int32_t>(A(2));
	if (n < 0) n = static_cast<int32_t>(rc::read_wstr(src).size()) + 1;
	platform::cp1252::wide_types(reinterpret_cast<char16_t*>(c.mem + src), reinterpret_cast<uint16_t*>(c.mem + out), n, A(0) == 1);
	return 1;
}

namespace {
constexpr uint32_t LCMAP_LOWERCASE = 0x100, LCMAP_UPPERCASE = 0x200;
}

HLE_API("kernel32", LCMapStringA, 6) {
	const uint32_t flags = A(1), src = A(2), dst = A(4), dst_len = A(5);
	const int32_t n = len_or(src, static_cast<int32_t>(A(3)));
	if (!dst_len) return static_cast<uint32_t>(n);
	if (static_cast<uint32_t>(n) > dst_len) {
		set_last_error(ERROR_INSUFFICIENT_BUFFER);
		return 0;
	}
	platform::cp1252::map_bytes(c.mem + src, c.mem + dst, n, flags & LCMAP_UPPERCASE, flags & LCMAP_LOWERCASE);
	return static_cast<uint32_t>(n);
}

HLE_API("kernel32", LCMapStringW, 6) {
	const uint32_t flags = A(1), src = A(2), dst = A(4), dst_len = A(5);
	int32_t n = static_cast<int32_t>(A(3));
	if (n < 0) n = static_cast<int32_t>(rc::read_wstr(src).size()) + 1;
	if (!dst_len) return static_cast<uint32_t>(n);
	if (static_cast<uint32_t>(n) > dst_len) {
		set_last_error(ERROR_INSUFFICIENT_BUFFER);
		return 0;
	}
	platform::cp1252::map_wide(reinterpret_cast<char16_t*>(c.mem + src), reinterpret_cast<char16_t*>(c.mem + dst), n, flags & LCMAP_UPPERCASE, flags & LCMAP_LOWERCASE);
	return static_cast<uint32_t>(n);
}

namespace {
uint32_t compare_result(int r) { return r < 0 ? 1 : (r > 0 ? 3 : 2); } // CSTR_LESS_THAN/EQUAL/GREATER_THAN
constexpr uint32_t NORM_IGNORECASE = 1;
} // namespace

HLE_API("kernel32", CompareStringA, 6) {
	const uint32_t flags = A(1);
	const int32_t n1 = static_cast<int32_t>(A(3)) < 0 ? static_cast<int32_t>(cstr(A(2)).size()) : static_cast<int32_t>(A(3));
	const int32_t n2 = static_cast<int32_t>(A(5)) < 0 ? static_cast<int32_t>(cstr(A(4)).size()) : static_cast<int32_t>(A(5));
	return compare_result(platform::cp1252::compare_bytes(c.mem + A(2), n1, c.mem + A(4), n2, flags & NORM_IGNORECASE));
}

HLE_API("kernel32", CompareStringW, 6) {
	return compare_result(platform::cp1252::compare_wide(reinterpret_cast<char16_t*>(c.mem + A(2)), static_cast<int32_t>(A(3)), reinterpret_cast<char16_t*>(c.mem + A(4)),
	                                                    static_cast<int32_t>(A(5)), A(1) & NORM_IGNORECASE));
}

HLE_API("kernel32", lstrcpynA, 3) {
	platform::cp1252::copy_bounded(reinterpret_cast<char*>(c.mem + A(0)), reinterpret_cast<const char*>(c.mem + A(1)), A(2));
	return A(0);
}

HLE_API("user32", CharUpperA, 1) {
	if (A(0) < 0x10000) return platform::cp1252::to_upper(static_cast<uint8_t>(A(0)));
	platform::cp1252::uppercase(reinterpret_cast<char*>(c.mem + A(0)));
	return A(0);
}

} // namespace hle
