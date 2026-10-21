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

#include <cstring>

// The calling thread's data block (_tiddata), allocated by its first call.
CIV3_HAND_WRITTEN(_getptd);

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

CIV3_CDECL(strlen) { return static_cast<uint32_t>(std::strlen(civ3::ptr(c, A(0)))); }

// The original's loops: it copies bytes until the source is aligned, then
// dwords, then the rest by bytes, and pads the count with zero bytes after
// the terminator. A dword with the terminator is stored with its bytes from
// it on cleared, and whole dwords and then bytes follow; after a terminator
// copied as a byte, bytes come first until the destination is aligned.
// Forwards, so a destination below an overlapping source gets the same
// bytes, and one above it reads what it wrote, as the original does. GOG's
// later code reads ebx, which the original saves unless the count is 0.
CIV3_CDECL(strncpy) {
	const uint32_t dst = A(0);
	uint32_t s = A(1), d = dst, n = A(2);
	if (!n) return dst;
	civ3::leave(c, -12, c.ebx);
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
uint32_t move(rc::Cpu& c) {
	const uint32_t dst = A(0);
	std::memmove(civ3::ptr(c, dst), civ3::ptr(c, A(1)), A(2));
	return dst;
}

} // namespace

// Steam's later code reads the registers the original saves: ebp, edi and
// esi.
CIV3_CDECL(memcpy) {
	civ3::leave(c, -4, c.ebp);
	civ3::leave(c, -8, c.edi);
	civ3::leave(c, -12, c.esi);
	return move(c);
}
CIV3_CDECL(memmove) { return move(c); }

CIV3_CDECL(memset) {
	const uint32_t dst = A(0);
	std::memset(civ3::ptr(c, dst), static_cast<uint8_t>(A(1)), A(2));
	return dst;
}

CIV3_CDECL(strncmp) { return sign(std::strncmp(civ3::ptr(c, A(0)), civ3::ptr(c, A(1)), A(2))); }

CIV3_CDECL(strcmp) { return sign(std::strcmp(civ3::ptr(c, A(0)), civ3::ptr(c, A(1)))); }

CIV3_CDECL(strcpy) {
	copy_string(c, A(0), A(1));
	return A(0);
}

// It finds the destination's terminator and copies over it with strcpy's
// loop.
CIV3_CDECL(strcat) {
	const uint32_t dst = A(0);
	copy_string(c, dst + static_cast<uint32_t>(std::strlen(civ3::ptr(c, dst))), A(1));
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
CIV3_CDECL(strchr) {
	const char* p = std::strchr(civ3::ptr(c, A(0)), static_cast<char>(A(1)));
	return p ? civ3::addr(c, p) : 0;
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
CIV3_CDECL(_stricmp) {
	civ3::leave(c, -4, c.ebp);
	civ3::leave(c, -8, c.edi);
	civ3::leave(c, -16, c.ebx);
	const uint8_t* a = civ3::ptr<uint8_t>(c, A(0));
	const uint8_t* b = civ3::ptr<uint8_t>(c, A(1));
	for (uint32_t k = 0;; ++k) {
		const uint32_t x = civ3::crt::to_lower(a[k]), y = civ3::crt::to_lower(b[k]);
		if (x != y) return x < y ? 0xFFFFFFFFu : 1;
		if (!x) return 0;
	}
}

// The original searches backwards from the terminator, which a character of
// 0 finds. Steam's later code reads edi, which it saves.
CIV3_CDECL(strrchr) {
	civ3::leave(c, -8, c.edi);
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
CIV3_CDECL(_strnicmp) {
	civ3::leave(c, -4, c.ebp);
	civ3::leave(c, -8, c.edi);
	civ3::leave(c, -12, c.esi);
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
// thread's data block, so that each thread tokenizes its own string. It
// skips the delimiters, ends the token at the next one with a 0, and
// returns null for a token that would be empty. The original keeps the
// block in its argument slot of the delimiters, which the caller sees.
CIV3_CDECL(strtok) {
	const uint32_t string = A(0), delims = A(1);
	// The original calls it below its ebp, a bitmap of 0x20 bytes and three
	// saved registers; the allocator it may reach saves the ebp where later
	// code reads it.
	const civ3::Holding ebp = civ3::frame_pointer(c);
	const uint32_t ptd = civ3::call_at(c, 0x30, civ3__getptd);
	wr32(c, c.esp + 8, ptd);
	// The terminator is one too.
	bool delimiter[0x100] = {true};
	for (uint32_t p = delims; const uint8_t ch = rd8(c, p); ++p) delimiter[ch] = true;
	uint32_t p = string ? string : rd32(c, ptd + token);
	while (rd8(c, p) && delimiter[rd8(c, p)]) ++p;
	const uint32_t start = p;
	for (; const uint8_t ch = rd8(c, p); ++p) {
		if (delimiter[ch]) {
			wr8(c, p++, 0);
			break;
		}
	}
	wr32(c, ptd + token, p);
	return start == p ? 0 : start;
}
