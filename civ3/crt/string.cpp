// The C runtime's string and memory functions (MSVC 6, statically linked),
// on the host's.
//
// The originals read the source a dword at a time once it is aligned, so
// they read up to three bytes past a terminator, never across a page; the
// host's functions read what they like within the same bounds. Only the
// bytes written and the results must be the same (but for strlen, below).

#include "c_locale.h"

#include <cstring>

// The calling thread's data block (_tiddata), allocated by its first call.
CIV3_HAND_WRITTEN(_getptd);

namespace {

// The result of a comparison as the CRT's: -1, 0 or 1, comparing the bytes
// as unsigned, which the host's functions do as well.
uint32_t sign(int r) { return r < 0 ? 0xFFFFFFFFu : r > 0; }

} // namespace

// The original's loop, which leaves the string in ecx and, once it has read
// an aligned dword, that dword plus 0x7EFEFEFF in edx: hand-written callers
// keep the registers their callees leave (override.h, civ3::push), and so
// does strlen for them. A dword with a zero byte sets one of the bits of
// 0x81010100 of ~x ^ (x + 0x7EFEFEFF); a byte from 0x80 up in the top byte
// sets one too, so the bytes are looked at then.
CIV3_CDECL(strlen) {
	const uint32_t s = A(0);
	uint32_t p = s;
	c.ecx = s;
	for (; p & 3; ++p)
		if (!rc::rd8(c.mem, p)) return p - s;
	for (;; p += 4) {
		const uint32_t x = rc::rd32(c.mem, p);
		c.edx = x + 0x7EFEFEFFu;
		if (!((~x ^ c.edx) & 0x81010100u)) continue;
		for (uint32_t k = 0; k < 4; ++k)
			if (!(x >> 8 * k & 0xFF)) return p + k - s;
	}
}

CIV3_CDECL(strncpy) {
	const uint32_t dst = A(0), n = A(2);
	const char* src = civ3::ptr(c, A(1));
	// Copied forwards, like the original, so a destination below an
	// overlapping source gets the same bytes. One above it is beyond what
	// both promise: the original then reads what it wrote.
	const char* end = static_cast<const char*>(std::memchr(src, 0, n));
	const uint32_t len = end ? static_cast<uint32_t>(end - src) : n;
	std::memmove(civ3::ptr(c, dst), src, len);
	std::memset(civ3::ptr(c, dst + len), 0, n - len);
	return dst;
}

CIV3_CDECL(memset) {
	std::memset(civ3::ptr(c, A(0)), static_cast<uint8_t>(A(1)), A(2));
	return A(0);
}

CIV3_CDECL(strncmp) { return sign(std::strncmp(civ3::ptr(c, A(0)), civ3::ptr(c, A(1)), A(2))); }

CIV3_CDECL(strcmp) { return sign(std::strcmp(civ3::ptr(c, A(0)), civ3::ptr(c, A(1)))); }

// The original searches backwards with `std; repne scasb` and ends with
// `cld`: the direction flag is clear on return, as on entry.
CIV3_CDECL(strrchr) {
	const char* p = std::strrchr(civ3::ptr(c, A(0)), static_cast<char>(A(1)));
	return p ? civ3::addr(c, p) : 0;
}

CIV3_CDECL(memchr) {
	const void* p = std::memchr(civ3::ptr(c, A(0)), static_cast<uint8_t>(A(1)), A(2));
	return p ? civ3::addr(c, p) : 0;
}

CIV3_CDECL(strcspn) { return static_cast<uint32_t>(std::strcspn(civ3::ptr(c, A(0)), civ3::ptr(c, A(1)))); }

// Counts 16-bit units, which the original reads two bytes at a time at any
// alignment.
CIV3_CDECL(wcslen) {
	const uint32_t s = A(0);
	uint32_t n = 0;
	while (rc::rd16(c.mem, s + 2 * n)) ++n;
	return n;
}

// In the C locale (civ3/crt/c_locale.h): ASCII letters only, and like the
// original it writes only those. Returns the string.
CIV3_CDECL(_strupr) {
	const uint32_t s = A(0);
	for (uint8_t* p = civ3::ptr<uint8_t>(c, s); *p; ++p)
		if (const uint32_t u = civ3::crt::to_upper(*p); u != *p) *p = static_cast<uint8_t>(u);
	return s;
}

// In the C locale (civ3/crt/c_locale.h): folds ASCII letters to lower case
// and compares the bytes as unsigned, giving -1, 0 or 1.
CIV3_CDECL(_strnicmp) {
	const uint8_t* a = civ3::ptr<uint8_t>(c, A(0));
	const uint8_t* b = civ3::ptr<uint8_t>(c, A(1));
	const uint32_t n = A(2);
	for (uint32_t k = 0; k < n; ++k) {
		const uint32_t x = civ3::crt::to_lower(a[k]), y = civ3::crt::to_lower(b[k]);
		if (x != y) return x < y ? 0xFFFFFFFFu : 1;
		if (!x) break;
	}
	return 0;
}

namespace {

constexpr uint32_t token = 0x18; // strtok's position, in the thread's data block

} // namespace

// The position in the string stays where the original keeps it, in the
// thread's data block, so that each thread tokenizes its own string.
CIV3_CDECL(strtok) {
	const uint32_t ptd = civ3::call(c, civ3__getptd);
	// The original keeps the block in its argument slot of the delimiters,
	// which the caller sees.
	const char* delims = civ3::ptr(c, A(1));
	rc::wr32(c.mem, c.esp + 8, ptd);
	char* p = civ3::ptr(c, A(0) ? A(0) : rc::rd32(c.mem, ptd + token));
	p += std::strspn(p, delims);
	char* const start = p;
	p += std::strcspn(p, delims);
	if (*p) *p++ = 0;
	rc::wr32(c.mem, ptd + token, civ3::addr(c, p));
	return p == start ? 0 : civ3::addr(c, start);
}
