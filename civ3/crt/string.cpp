// The C runtime's string and memory functions (MSVC 6, statically linked),
// on the host's.
//
// The originals read the source a dword at a time once it is aligned, so
// they read up to three bytes past a terminator, never across a page; the
// host's functions read what they like within the same bounds. Only the
// bytes written and the results must be the same.

#include "civ3/override.h"

#include <cstring>

namespace {

// The result of a comparison as the CRT's: -1, 0 or 1, comparing the bytes
// as unsigned, which the host's functions do as well.
uint32_t sign(int r) { return r < 0 ? 0xFFFFFFFFu : r > 0; }

} // namespace

CIV3_CDECL(strlen) { return static_cast<uint32_t>(std::strlen(civ3::ptr(c, A(0)))); }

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
