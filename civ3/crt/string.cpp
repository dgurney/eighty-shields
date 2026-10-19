// The C runtime's string and memory functions (MSVC 6, statically linked),
// on the host's.
//
// The originals read the source a dword at a time once it is aligned, so
// they read up to three bytes past a terminator, never across a page; the
// host's functions read what they like within the same bounds. Only the
// bytes written and the results must be the same (but for strlen, strncpy
// and strcmp, below).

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

// The original's loops, for hand-written callers that keep the registers and
// frames their callees leave (the time zone's, which copies 3 bytes): edi,
// and for a count, esi and ebx pushed in its frame; ecx and edx as its loops
// leave them. It copies bytes until the source is aligned, then dwords
// (found to hold no zero byte as strlen finds it, a dword with a zero byte
// stored with its bytes from the zero on cleared), then the rest by bytes,
// and pads with zero bytes, then dwords once the destination is aligned,
// then bytes. Forwards, so a destination below an overlapping source gets
// the same bytes; one above it reads what it wrote, as the original does.
CIV3_CDECL(strncpy) {
	const uint32_t dst = A(0), src = A(1), esp = c.esp;
	uint32_t n = A(2), edx = c.edx, rest, s = src, d = dst;
	uint8_t b = 0;
	civ3::push(c, c.edi);
	if (!n) goto done;
	civ3::push(c, c.esi);
	civ3::push(c, c.ebx);
	rest = n;
	if (!(s & 3)) {
		n >>= 2;
		if (n) goto copy_dwords;
		goto copy_bytes;
	}
	for (;;) {
		b = rc::rd8(c.mem, s++);
		rc::wr8(c.mem, d++, b);
		if (!--n) goto done;
		if (!b) goto pad;
		if (!(s & 3)) break;
	}
	rest = n;
	n >>= 2;
	if (n) goto copy_dwords;
copy_rest:
	rest &= 3;
	if (!rest) goto done;
copy_bytes:
	do {
		b = rc::rd8(c.mem, s++);
		rc::wr8(c.mem, d++, b);
		if (!b) goto pad_bytes_after_one;
	} while (--rest);
	goto done;
copy_dwords:
	for (;;) {
		const uint32_t x = rc::rd32(c.mem, s);
		edx = rc::rd32(c.mem, s);
		s += 4;
		if ((~x ^ (x + 0x7EFEFEFFu)) & 0x81010100u) {
			if (!(edx & 0xFF)) edx = 0;
			else if (!(edx & 0xFF00)) edx &= 0xFF;
			else if (!(edx & 0xFF0000)) edx &= 0xFFFF;
			else if (edx & 0xFF000000u) goto whole_dword;
			rc::wr32(c.mem, d, edx);
			d += 4;
			b = 0;
			if (!--n) goto pad_rest;
			goto pad_dwords;
		}
	whole_dword:
		rc::wr32(c.mem, d, edx);
		d += 4;
		if (!--n) goto copy_rest;
	}
pad:
	while (d & 3) {
		rc::wr8(c.mem, d++, b);
		if (!--n) goto done;
	}
	rest = n;
	n >>= 2;
	if (n) goto pad_dwords;
pad_bytes:
	do {
		rc::wr8(c.mem, d++, b);
	pad_bytes_after_one:;
	} while (--rest);
	goto done;
pad_dwords:
	do {
		rc::wr32(c.mem, d, 0);
		d += 4;
	} while (--n);
pad_rest:
	rest &= 3;
	if (rest) goto pad_bytes;
done:
	c.esp = esp;
	c.ecx = n;
	c.edx = edx;
	return dst;
}

// As the original, for hand-written callers that keep their frames (the FLC
// decoder's): it pushes edi unless there is nothing to fill, and leaves edx
// 0, and ecx the destination for fewer than four bytes, otherwise 0.
CIV3_CDECL(memset) {
	const uint32_t dst = A(0), n = A(2);
	std::memset(civ3::ptr(c, dst), static_cast<uint8_t>(A(1)), n);
	if (n) rc::wr32(c.mem, c.esp - 4, c.edi);
	c.ecx = n >= 4 ? 0 : dst;
	c.edx = 0;
	return dst;
}

CIV3_CDECL(strncmp) { return sign(std::strncmp(civ3::ptr(c, A(0)), civ3::ptr(c, A(1)), A(2))); }

// The original's loop, for hand-written callers that keep the registers
// their callees leave (the time zone's): it compares a byte and a word until
// the first string is aligned, then a dword of it at a time with the
// second's bytes, and leaves the strings' positions in edx and ecx. It
// moves edx past a byte or a word before comparing it and ecx once it
// matched, and both past a dword once all of it matched.
CIV3_CDECL(strcmp) {
	c.edx = A(0);
	c.ecx = A(1);
	// Compares a byte of the first string with the second's at `at`: -1 or
	// 1 where they differ (unsigned), 0 at a common terminator.
	uint32_t r = 2;
	const auto same = [&](uint8_t a, uint32_t at) {
		const uint8_t b = rc::rd8(c.mem, at);
		if (a != b) r = a < b ? 0xFFFFFFFFu : 1;
		else if (!a) r = 0;
		return r == 2;
	};
	if (c.edx & 3) {
		if (c.edx & 1) {
			// Past a matching byte, a terminator too.
			const uint8_t a = rc::rd8(c.mem, c.edx++), b = rc::rd8(c.mem, c.ecx);
			if (a != b) return a < b ? 0xFFFFFFFFu : 1;
			++c.ecx;
			if (!a) return 0;
			if (!(c.edx & 2)) goto dwords;
		}
		const uint16_t w = rc::rd16(c.mem, c.edx);
		c.edx += 2;
		if (!same(static_cast<uint8_t>(w), c.ecx) || !same(static_cast<uint8_t>(w >> 8), c.ecx + 1)) return r;
		c.ecx += 2;
	}
dwords:
	for (;;) {
		const uint32_t x = rc::rd32(c.mem, c.edx);
		for (uint32_t k = 0; k < 3; ++k)
			if (!same(static_cast<uint8_t>(x >> 8 * k), c.ecx + k)) return r;
		const uint8_t top = static_cast<uint8_t>(x >> 24);
		if (top != rc::rd8(c.mem, c.ecx + 3)) return top < rc::rd8(c.mem, c.ecx + 3) ? 0xFFFFFFFFu : 1;
		c.ecx += 4;
		c.edx += 4;
		if (!top) return 0;
	}
}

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
