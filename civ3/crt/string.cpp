// The C runtime's strncpy (MSVC 6, statically linked), which the scenario
// loader calls on a copy that can overlap its source
// (civ3/game/biq/scenario_file.cpp), so that the original's order of reads
// and writes decides the bytes. The runtime's other string and memory
// functions are not in the hand-written build (tools/tester/data/areas.toml,
// crt); hand-written callers use the host's, which give the same results
// where the copies do not overlap.

#include "civ3/guest/override.h"

namespace {

uint8_t rd8(const rc::Cpu& c, uint32_t a) { return rc::rd8(c.mem, a); }
uint32_t rd32(const rc::Cpu& c, uint32_t a) { return rc::rd32(c.mem, a); }
void wr8(rc::Cpu& c, uint32_t a, uint8_t v) { rc::wr8(c.mem, a, v); }
void wr32(rc::Cpu& c, uint32_t a, uint32_t v) { rc::wr32(c.mem, a, v); }

// The index of the first zero byte of a dword, or 4 if it has none.
uint32_t zero_byte(uint32_t x) {
	uint32_t k = 0;
	while (k < 4 && x >> 8 * k & 0xFF) ++k;
	return k;
}

// `n` zero bytes from `d` as strncpy pads: dwords, aligned or not, then
// bytes.
void pad(rc::Cpu& c, uint32_t d, uint32_t n) {
	for (; n >= 4; n -= 4, d += 4) wr32(c, d, 0);
	for (; n; --n) wr8(c, d++, 0);
}

} // namespace

// The original's loops: it copies bytes until the source is aligned, then
// dwords, then the rest by bytes, and pads the count with zero bytes after
// the terminator. A dword with the terminator is stored with its bytes from
// it on cleared, and whole dwords and then bytes follow; after a terminator
// copied as a byte, bytes come first until the destination is aligned.
// Forwards, so a destination below an overlapping source gets the same
// bytes, and one above it reads what it wrote, as the original does.
CIV3_CDECL(strncpy) {
	const uint32_t dst = A(0);
	uint32_t s = A(1), d = dst, n = A(2);
	if (!n) return dst;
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
