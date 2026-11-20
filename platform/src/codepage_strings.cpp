#include "platform/cp1252.h"
#include "rc/runtime.h"

#include <algorithm>
#include <cstring>

namespace platform::cp1252 {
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

uint8_t mapped(uint8_t b, bool upper, bool lower) {
	if (upper) b = to_upper(b);
	return lower ? to_lower(b) : b;
}

char16_t mapped(char16_t w, bool upper, bool lower) {
	if (const auto b = from_unicode(w)) return to_wide(mapped(*b, upper, lower));
	return w;
}
} // namespace

void widen(rc::Cpu& c, uint32_t src, uint32_t dst, int32_t count) {
	for (int32_t i = 0; i < count; ++i) rc::wr16(c.mem, dst + 2 * i, to_wide(rc::rd8(c.mem, src + i)));
}

void narrow(rc::Cpu& c, uint32_t src, uint32_t dst, int32_t count) {
	for (int32_t i = 0; i < count; ++i) rc::wr8(c.mem, dst + i, from_unicode(rc::rd16(c.mem, src + 2 * i)).value_or('?'));
}

void byte_types(rc::Cpu& c, uint32_t src, uint32_t dst, int32_t count, bool classify) {
	for (int32_t i = 0; i < count; ++i) rc::wr16(c.mem, dst + 2 * i, classify ? kCtype1[rc::rd8(c.mem, src + i)] : 0);
}

void map_bytes(rc::Cpu& c, uint32_t src, uint32_t dst, int32_t count, bool upper, bool lower) {
	for (int32_t i = 0; i < count; ++i) rc::wr8(c.mem, dst + i, mapped(rc::rd8(c.mem, src + i), upper, lower));
}

void wide_types(rc::Cpu& c, uint32_t src, uint32_t dst, int32_t count, bool classify) {
	for (int32_t i = 0; i < count; ++i) rc::wr16(c.mem, dst + 2 * i, classify ? ctype1(rc::rd16(c.mem, src + 2 * i)) : 0);
}

void map_wide(rc::Cpu& c, uint32_t src, uint32_t dst, int32_t count, bool upper, bool lower) {
	for (int32_t i = 0; i < count; ++i) rc::wr16(c.mem, dst + 2 * i, mapped(char16_t(rc::rd16(c.mem, src + 2 * i)), upper, lower));
}

int compare_bytes(rc::Cpu& c, uint32_t first, int32_t n1, uint32_t second, int32_t n2, bool fold) {
	for (int32_t i = 0; i < std::min(n1, n2); ++i) {
		uint8_t a = rc::rd8(c.mem, first + i), b = rc::rd8(c.mem, second + i);
		if (fold) {
			a = platform::cp1252::to_upper(a);
			b = platform::cp1252::to_upper(b);
		}
		if (a != b) return a < b ? -1 : 1;
	}
	return n1 - n2;
}

int compare_wide(rc::Cpu&, uint32_t first, int32_t n1, uint32_t second, int32_t n2, bool fold) {
	auto s1 = rc::read_wstr(first), s2 = rc::read_wstr(second);
	if (n1 >= 0) s1.resize(std::min<size_t>(s1.size(), n1));
	if (n2 >= 0) s2.resize(std::min<size_t>(s2.size(), n2));
	for (size_t i = 0; i < std::min(s1.size(), s2.size()); ++i) {
		const char16_t a = fold ? mapped(s1[i], true, false) : s1[i];
		const char16_t b = fold ? mapped(s2[i], true, false) : s2[i];
		if (a != b) return a < b ? -1 : 1;
	}
	return static_cast<int>(s1.size()) - static_cast<int>(s2.size());
}

uint32_t copy_bounded(rc::Cpu& c, uint32_t dst, uint32_t src, uint32_t capacity) {
	if (!capacity) return dst;
	// The original copies forwards. With overlapping buffers, bytes it has
	// written can become part of the input before it reaches the terminator.
	if (dst > src && dst - src < capacity - 1) {
		uint32_t i = 0;
		for (; i < capacity - 1; ++i) {
			const uint8_t byte = rc::rd8(c.mem, src + i);
			if (!byte) break;
			rc::wr8(c.mem, dst + i, byte);
		}
		rc::wr8(c.mem, dst + i, 0);
		return dst;
	}
	const char* from = reinterpret_cast<const char*>(c.mem + src);
	const char* end = static_cast<const char*>(std::memchr(from, 0, capacity - 1));
	const size_t length = end ? static_cast<size_t>(end - from) : capacity - 1;
	RC_AUDIT_HOST_READ(src, static_cast<uint32_t>(length + (end != nullptr)));
	std::memmove(c.mem + dst, from, length);
	rc::wr8(c.mem, dst + static_cast<uint32_t>(length), 0);
	RC_AUDIT_WRITE(dst, static_cast<uint32_t>(length + 1));
	return dst;
}

uint32_t uppercase(rc::Cpu& c, uint32_t address) {
	if (address < 0x10000) return to_upper(static_cast<uint8_t>(address));
	for (uint32_t i = address; const uint8_t ch = rc::rd8(c.mem, i); ++i) rc::wr8(c.mem, i, to_upper(ch));
	return address;
}

} // namespace platform::cp1252
