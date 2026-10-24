// KERNEL32: code pages and locale-dependent string functions. The game is an
// ANSI (Windows-1252) program; that is the only code page provided.

#include "platform/cp1252.h"
#include "hle/hle.h"

#include <algorithm>

namespace hle {

namespace {

// GetStringType's CT_CTYPE1 flags for each byte, as Windows reports them
// (taken from Wine's Unicode tables, which follow Windows).
constexpr uint16_t kCtype1[256] = {
	0x220, 0x220, 0x220, 0x220, 0x220, 0x220, 0x220, 0x220, 0x220, 0x268, 0x228, 0x228, 0x228, 0x228, 0x220, 0x220,
	0x220, 0x220, 0x220, 0x220, 0x220, 0x220, 0x220, 0x220, 0x220, 0x220, 0x220, 0x220, 0x220, 0x220, 0x220, 0x220,
	0x248, 0x210, 0x210, 0x210, 0x210, 0x210, 0x210, 0x210, 0x210, 0x210, 0x210, 0x210, 0x210, 0x210, 0x210, 0x210,
	0x284, 0x284, 0x284, 0x284, 0x284, 0x284, 0x284, 0x284, 0x284, 0x284, 0x210, 0x210, 0x210, 0x210, 0x210, 0x210,
	0x210, 0x381, 0x381, 0x381, 0x381, 0x381, 0x381, 0x301, 0x301, 0x301, 0x301, 0x301, 0x301, 0x301, 0x301, 0x301,
	0x301, 0x301, 0x301, 0x301, 0x301, 0x301, 0x301, 0x301, 0x301, 0x301, 0x301, 0x210, 0x210, 0x210, 0x210, 0x210,
	0x210, 0x382, 0x382, 0x382, 0x382, 0x382, 0x382, 0x302, 0x302, 0x302, 0x302, 0x302, 0x302, 0x302, 0x302, 0x302,
	0x302, 0x302, 0x302, 0x302, 0x302, 0x302, 0x302, 0x302, 0x302, 0x302, 0x302, 0x210, 0x210, 0x210, 0x210, 0x220,
	0x200, 0x220, 0x210, 0x302, 0x210, 0x210, 0x210, 0x210, 0x300, 0x210, 0x301, 0x210, 0x301, 0x220, 0x301, 0x220,
	0x220, 0x210, 0x210, 0x210, 0x210, 0x210, 0x210, 0x210, 0x200, 0x200, 0x302, 0x210, 0x302, 0x220, 0x302, 0x301,
	0x248, 0x210, 0x210, 0x210, 0x210, 0x210, 0x210, 0x210, 0x210, 0x210, 0x310, 0x210, 0x210, 0x230, 0x210, 0x210,
	0x210, 0x210, 0x214, 0x214, 0x210, 0x312, 0x210, 0x210, 0x210, 0x214, 0x310, 0x210, 0x210, 0x210, 0x210, 0x210,
	0x301, 0x301, 0x301, 0x301, 0x301, 0x301, 0x301, 0x301, 0x301, 0x301, 0x301, 0x301, 0x301, 0x301, 0x301, 0x301,
	0x301, 0x301, 0x301, 0x301, 0x301, 0x301, 0x301, 0x210, 0x301, 0x301, 0x301, 0x301, 0x301, 0x301, 0x301, 0x302,
	0x302, 0x302, 0x302, 0x302, 0x302, 0x302, 0x302, 0x302, 0x302, 0x302, 0x302, 0x302, 0x302, 0x302, 0x302, 0x302,
	0x302, 0x302, 0x302, 0x302, 0x302, 0x302, 0x302, 0x210, 0x302, 0x302, 0x302, 0x302, 0x302, 0x302, 0x302, 0x302,
};

uint16_t ctype1(char32_t ch) {
	const auto b = platform::cp1252::from_unicode(ch);
	return b ? kCtype1[*b] : 0; // the game's wide strings all come from code page 1252
}

char16_t to_wide(uint8_t b) { return static_cast<char16_t>(platform::cp1252::to_unicode(b)); }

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
	for (int32_t i = 0; i < n; ++i) wr16(dst + 2 * i, to_wide(rd8(src + i)));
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
	for (int32_t i = 0; i < n; ++i) wr8(dst + i, platform::cp1252::from_unicode(rd16(src + 2 * i)).value_or('?'));
	wrnz32(A(7), 0);
	return static_cast<uint32_t>(n);
}

HLE_API("kernel32", GetStringTypeA, 5) {
	const uint32_t src = A(2), out = A(4);
	const int32_t n = len_or(src, static_cast<int32_t>(A(3)));
	for (int32_t i = 0; i < n; ++i) wr16(out + 2 * i, A(1) == 1 ? kCtype1[rd8(src + i)] : 0);
	return 1;
}

HLE_API("kernel32", GetStringTypeW, 4) {
	const uint32_t src = A(1), out = A(3);
	int32_t n = static_cast<int32_t>(A(2));
	if (n < 0) n = static_cast<int32_t>(rc::read_wstr(src).size()) + 1;
	for (int32_t i = 0; i < n; ++i) wr16(out + 2 * i, A(0) == 1 ? ctype1(rd16(src + 2 * i)) : 0);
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
	for (int32_t i = 0; i < n; ++i) {
		uint8_t b = rd8(src + i);
		if (flags & LCMAP_UPPERCASE) b = platform::cp1252::to_upper(b);
		if (flags & LCMAP_LOWERCASE) b = platform::cp1252::to_lower(b);
		wr8(dst + i, b);
	}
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
	for (int32_t i = 0; i < n; ++i) {
		char16_t w = rd16(src + 2 * i);
		if (auto b = platform::cp1252::from_unicode(w)) { // other characters don't occur: see ctype1
			if (flags & LCMAP_UPPERCASE) *b = platform::cp1252::to_upper(*b);
			if (flags & LCMAP_LOWERCASE) *b = platform::cp1252::to_lower(*b);
			w = to_wide(*b);
		}
		wr16(dst + 2 * i, w);
	}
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
	for (int32_t i = 0; i < std::min(n1, n2); ++i) {
		uint8_t a = rd8(A(2) + i), b = rd8(A(4) + i);
		if (flags & NORM_IGNORECASE) {
			a = platform::cp1252::to_upper(a);
			b = platform::cp1252::to_upper(b);
		}
		if (a != b) return compare_result(a < b ? -1 : 1);
	}
	return compare_result(n1 - n2);
}

HLE_API("kernel32", CompareStringW, 6) {
	const uint32_t flags = A(1);
	auto s1 = rc::read_wstr(A(2)), s2 = rc::read_wstr(A(4));
	if (static_cast<int32_t>(A(3)) >= 0) s1.resize(std::min<size_t>(s1.size(), A(3)));
	if (static_cast<int32_t>(A(5)) >= 0) s2.resize(std::min<size_t>(s2.size(), A(5)));
	for (size_t i = 0; i < std::min(s1.size(), s2.size()); ++i) {
		char16_t a = s1[i], b = s2[i];
		if (flags & NORM_IGNORECASE) {
			const auto ab = platform::cp1252::from_unicode(a), bb = platform::cp1252::from_unicode(b);
			if (ab) a = to_wide(platform::cp1252::to_upper(*ab));
			if (bb) b = to_wide(platform::cp1252::to_upper(*bb));
		}
		if (a != b) return compare_result(a < b ? -1 : 1);
	}
	return compare_result(static_cast<int>(s1.size()) - static_cast<int>(s2.size()));
}

HLE_API("kernel32", lstrcpynA, 3) {
	const uint32_t dst = A(0), src = A(1), n = A(2);
	if (!n) return dst;
	uint32_t i = 0;
	for (; i + 1 < n; ++i) {
		const uint8_t b = rd8(src + i);
		if (!b) break;
		wr8(dst + i, b);
	}
	wr8(dst + i, 0);
	return dst;
}

HLE_API("user32", CharUpperA, 1) {
	const uint32_t p = A(0);
	if (p < 0x10000) return platform::cp1252::to_upper(static_cast<uint8_t>(p));
	for (uint32_t i = 0;; ++i) {
		const uint8_t b = rd8(p + i);
		if (!b) break;
		wr8(p + i, platform::cp1252::to_upper(b));
	}
	return p;
}

} // namespace hle
