// The C runtime's string and memory functions (MSVC 6, statically linked).
//
// They leave below the stack only what later code reads of the originals'
// frames (tools/recomp/data/kept.json): a few of the registers they save.
// Where the result and the bytes written follow from the arguments, the
// host's functions do the work: the originals read the source a dword at a
// time once it is aligned, so they read up to three bytes past a terminator,
// never across a page, and the host's functions read what they like within
// the same bounds. The copies that read their source as they write follow
// the originals' loops, a dword at a time, so that a destination that
// overlaps its source gets the same bytes.

#include "c_locale.h"
#include "civ3/crt/runtime.h"

#include <cstring>

// The calling thread's data block (_tiddata), allocated by its first call.

namespace {

uint8_t rd8(const rc::Cpu& c, uint32_t a) { return rc::rd8(c.mem, a); }
uint32_t rd32(const rc::Cpu& c, uint32_t a) { return rc::rd32(c.mem, a); }
void wr8(rc::Cpu& c, uint32_t a, uint8_t v) { rc::wr8(c.mem, a, v); }
void wr32(rc::Cpu& c, uint32_t a, uint32_t v) { rc::wr32(c.mem, a, v); }

// The result of a comparison as the CRT's: -1, 0 or 1, comparing the bytes
// as unsigned, which the host's functions do as well.
uint32_t sign(int r) { return r < 0 ? 0xFFFFFFFFu : r > 0; }

// The index of the first zero byte of a dword, or 4 if it has none.
uint32_t zero_byte(uint32_t x) {
	uint32_t k = 0;
	while (k < 4 && x >> 8 * k & 0xFF) ++k;
	return k;
}

// The dword `x` of a source string, whose byte `k` is its terminator, stored
// at `d` as strcat and strncat store it: the bytes up to the terminator, as
// a byte, a word, a word and a byte, or the whole dword.
void store_last(rc::Cpu& c, uint32_t d, uint32_t x, uint32_t k) {
	if (k == 3) {
		wr32(c, d, x);
		return;
	}
	if (k) rc::wr16(c.mem, d, static_cast<uint16_t>(x));
	if (k != 1) wr8(c, d + k, 0);
}

// strcat's copy, which strcpy jumps into: the string at `s` to `d`, a byte
// at a time until the source is aligned, then dwords, the one with the
// terminator stored as far as it goes. Forwards, reading the source as the
// copy goes, so a destination above an overlapping source reads what it
// wrote.
void copy_string(rc::Cpu& c, uint32_t d, uint32_t s) {
	for (; s & 3; ++s, ++d) {
		const uint8_t b = rd8(c, s);
		wr8(c, d, b);
		if (!b) return;
	}
	for (;; s += 4, d += 4) {
		const uint32_t x = rd32(c, s);
		if (const uint32_t k = zero_byte(x); k < 4) {
			store_last(c, d, x, k);
			return;
		}
		wr32(c, d, x);
	}
}

// `n` zero bytes from `d` as strncpy pads: dwords, aligned or not, then
// bytes.
void pad(rc::Cpu& c, uint32_t d, uint32_t n) {
	for (; n >= 4; n -= 4, d += 4) wr32(c, d, 0);
	for (; n; --n) wr8(c, d++, 0);
}

} // namespace

uint32_t civ3::crt::strlen(rc::Cpu& c, gaddr<const char> s) {
	return static_cast<uint32_t>(std::strlen(ptr(c, s.addr)));
}

// The original's loops: it copies bytes until the source is aligned, then
// dwords, then the rest by bytes, and pads the count with zero bytes after
// the terminator. A dword with the terminator is stored with its bytes from
// it on cleared, and whole dwords and then bytes follow; after a terminator
// copied as a byte, bytes come first until the destination is aligned.
// Forwards, so a destination below an overlapping source gets the same
// bytes, and one above it reads what it wrote, as the original does. GOG's
// later code reads ebx, which the original saves unless the count is 0.
civ3::gaddr<char> civ3::crt::strncpy(rc::Cpu& c, gaddr<char> dst_, gaddr<const char> src, uint32_t n) {
	const uint32_t dst = dst_.addr;
	uint32_t s = src.addr, d = dst;
	if (!n) return dst;
	leave(c, -12, c.ebx);
	for (; s & 3; ++s) {
		const uint8_t b = rd8(c, s);
		wr8(c, d++, b);
		if (!--n) return dst;
		if (!b) {
			for (; d & 3; --n) {
				wr8(c, d++, 0);
				if (n == 1) return dst;
			}
			pad(c, d, n);
			return dst;
		}
	}
	for (; n >= 4; n -= 4, s += 4, d += 4) {
		const uint32_t x = rd32(c, s);
		if (const uint32_t k = zero_byte(x); k < 4) {
			wr32(c, d, k ? x & 0xFFFFFFFFu >> 8 * (4 - k) : 0);
			pad(c, d + 4, n - 4);
			return dst;
		}
		wr32(c, d, x);
	}
	for (; n; --n) {
		const uint8_t b = rd8(c, s++);
		wr8(c, d++, b);
		if (!b) {
			pad(c, d, n - 1);
			return dst;
		}
	}
	return dst;
}

namespace {

// memcpy and memmove, which are the same code in MSVC 6 (memcpy.asm): both
// copy backwards when the destination is above an overlapping source, so
// the bytes come out as the host's memmove gives them, never the host's
// memcpy, whose overlapping copies are undefined.
uint32_t move(rc::Cpu& c, uint32_t dst, uint32_t src, uint32_t n) {
	std::memmove(civ3::ptr(c, dst), civ3::ptr(c, src), n);
	return dst;
}

} // namespace

// Steam's later code reads the registers the original saves: ebp, edi and
// esi.
civ3::gaddr<void> civ3::crt::memcpy(rc::Cpu& c, gaddr<void> dst, gaddr<const void> src, uint32_t n) {
	leave(c, -4, c.ebp);
	leave(c, -8, c.edi);
	leave(c, -12, c.esi);
	return move(c, dst.addr, src.addr, n);
}
CIV3_CDECL(memmove) { return move(c, A(0), A(1), A(2)); }

civ3::gaddr<void> civ3::crt::memset(rc::Cpu& c, gaddr<void> dst, int32_t value, uint32_t n) {
	std::memset(ptr(c, dst.addr), static_cast<uint8_t>(value), n);
	return dst;
}

int32_t civ3::crt::strncmp(rc::Cpu& c, gaddr<const char> a, gaddr<const char> b, uint32_t n) {
	return static_cast<int32_t>(sign(std::strncmp(ptr(c, a.addr), ptr(c, b.addr), n)));
}

CIV3_CDECL(strcmp) { return sign(std::strcmp(civ3::ptr(c, A(0)), civ3::ptr(c, A(1)))); }

civ3::gaddr<char> civ3::crt::strcpy(rc::Cpu& c, gaddr<char> dst, gaddr<const char> src) {
	copy_string(c, dst.addr, src.addr);
	return dst;
}

// It finds the destination's terminator and copies over it with strcpy's
// loop.
civ3::gaddr<char> civ3::crt::strcat(rc::Cpu& c, gaddr<char> dst, gaddr<const char> src) {
	copy_string(c, dst.addr + static_cast<uint32_t>(std::strlen(ptr(c, dst.addr))), src.addr);
	return dst;
}

// At most `count` bytes of the source after the destination's string, and a
// terminator. The original copies bytes until the source is aligned, then
// dwords as strcat does, then the bytes left. The terminator it writes is
// the source's (the copy stops there, as far as the dword with it) or, when
// the count runs out first, a 0 of its own. Forwards, like strcat; with a
// count of 0 it writes nothing, not even a terminator.
CIV3_CDECL(strncat) {
	const uint32_t dst = A(0);
	uint32_t s = A(1), n = A(2);
	if (!n) return dst;
	uint32_t d = dst + static_cast<uint32_t>(std::strlen(civ3::ptr(c, dst)));
	for (; s & 3; ++s) {
		const uint8_t b = rd8(c, s);
		wr8(c, d, b);
		if (!b) return dst;
		++d;
		if (!--n) {
			wr8(c, d, 0);
			return dst;
		}
	}
	for (; n >= 4; n -= 4, s += 4, d += 4) {
		const uint32_t x = rd32(c, s);
		if (const uint32_t k = zero_byte(x); k < 4) {
			store_last(c, d, x, k);
			return dst;
		}
		wr32(c, d, x);
	}
	for (; n; --n) {
		const uint8_t b = rd8(c, s++);
		wr8(c, d++, b);
		if (!b) return dst;
	}
	wr8(c, d, 0);
	return dst;
}

// The terminator matches a character of 0.
civ3::gaddr<char> civ3::crt::strchr(rc::Cpu& c, gaddr<const char> s, int32_t ch) {
	const char* p = std::strchr(ptr(c, s.addr), static_cast<char>(ch));
	return p ? addr(c, p) : 0;
}

// The original's search is the naive one, from each place where the
// needle's first two characters match; a needle of one character goes to
// strchr, and an empty one matches at the start. GOG's later code reads
// esi, which the original saves, as strchr's code saves it again where
// strstr jumps to it.
CIV3_CDECL(strstr) {
	civ3::leave(c, -12, c.esi);
	const char* p = std::strstr(civ3::ptr(c, A(0)), civ3::ptr(c, A(1)));
	return p ? civ3::addr(c, p) : 0;
}

// In the C locale (civ3/crt/c_locale.h), as _strnicmp: folds ASCII letters
// to lower case and compares the bytes as unsigned, giving -1, 0 or 1.
// Steam's later code reads what the original saves of ebp, edi and ebx.
int32_t civ3::crt::_stricmp(rc::Cpu& c, gaddr<const char> a_, gaddr<const char> b_) {
	leave(c, -4, c.ebp);
	leave(c, -8, c.edi);
	leave(c, -16, c.ebx);
	const uint8_t* a = ptr<uint8_t>(c, a_.addr);
	const uint8_t* b = ptr<uint8_t>(c, b_.addr);
	for (uint32_t k = 0;; ++k) {
		const uint32_t x = to_lower(a[k]), y = to_lower(b[k]);
		if (x != y) return x < y ? -1 : 1;
		if (!x) return 0;
	}
}

// The original searches backwards from the terminator, which a character of
// 0 finds. Steam's later code reads edi, which it saves.
civ3::gaddr<char> civ3::crt::strrchr(rc::Cpu& c, gaddr<const char> s, int32_t ch) {
	leave(c, -8, c.edi);
	const char* p = std::strrchr(ptr(c, s.addr), static_cast<char>(ch));
	return p ? addr(c, p) : 0;
}

CIV3_CDECL(memchr) {
	const void* p = std::memchr(civ3::ptr(c, A(0)), static_cast<uint8_t>(A(1)), A(2));
	return p ? civ3::addr(c, p) : 0;
}

// In the C locale (civ3/crt/c_locale.h): ASCII letters only, and like the
// original it writes only those. Returns the string.
CIV3_CDECL(_strupr) {
	const uint32_t s = A(0);
	for (uint32_t p = s; const uint8_t ch = rd8(c, p); ++p) {
		const uint8_t u = static_cast<uint8_t>(civ3::crt::to_upper(ch));
		if (u != ch) wr8(c, p, u);
	}
	return s;
}

// In the C locale (civ3/crt/c_locale.h): folds ASCII letters to lower case
// and compares the bytes as unsigned, giving -1, 0 or 1. Later code reads
// some of the registers the original saves: Steam's esi, GOG's edi and the
// top byte of ebp.
int32_t civ3::crt::_strnicmp(rc::Cpu& c, gaddr<const char> a_, gaddr<const char> b_, uint32_t n) {
	leave(c, -4, c.ebp);
	leave(c, -8, c.edi);
	leave(c, -12, c.esi);
	const uint8_t* a = ptr<uint8_t>(c, a_.addr);
	const uint8_t* b = ptr<uint8_t>(c, b_.addr);
	for (uint32_t k = 0; k < n; ++k) {
		const uint32_t x = to_lower(a[k]), y = to_lower(b[k]);
		if (x != y) return x < y ? -1 : 1;
		if (!x) break;
	}
	return 0;
}

CIV3_ADAPTER(strlen, civ3::crt::strlen);
CIV3_ADAPTER(strcpy, civ3::crt::strcpy);
CIV3_ADAPTER(strcat, civ3::crt::strcat);
CIV3_ADAPTER(strncpy, civ3::crt::strncpy);
CIV3_ADAPTER(strncmp, civ3::crt::strncmp);
CIV3_ADAPTER(_stricmp, civ3::crt::_stricmp);
CIV3_ADAPTER(_strnicmp, civ3::crt::_strnicmp);
CIV3_ADAPTER(strchr, civ3::crt::strchr);
CIV3_ADAPTER(strrchr, civ3::crt::strrchr);
CIV3_ADAPTER(memcpy, civ3::crt::memcpy);
CIV3_ADAPTER(memset, civ3::crt::memset);

