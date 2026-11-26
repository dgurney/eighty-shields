// The C runtime's strncpy (MSVC 6, statically linked), which the scenario
// loader calls on a copy that can overlap its source
// (civ3/game/biq/scenario_file.cpp), so that the original's order of reads
// and writes decides the bytes. The runtime's other string and memory
// functions are not in the hand-written build (tools/tester/data/areas.toml,
// crt); hand-written callers use the host's, which give the same results
// where the copies do not overlap.

#include "civ3/crt/runtime.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/override.h"

namespace {

using civ3::Bytes;

// The index of the first zero byte of a dword, or 4 if it has none.
uint32_t zero_byte(uint32_t x) {
	uint32_t k = 0;
	while (k < 4 && x >> 8 * k & 0xFF) ++k;
	return k;
}

// `n` zero bytes from `d` as strncpy pads: dwords, aligned or not, then
// bytes.
void pad(const Bytes& out, uint32_t d, uint32_t n) {
	for (; n >= 4; n -= 4, d += 4) out.at<uint32_t>(d) = 0;
	for (; n; --n) out.at<uint8_t>(d++) = 0;
}

} // namespace

// The original's loops: it copies bytes until the source is aligned, then
// dwords, then the rest by bytes, and pads the count with zero bytes after
// the terminator. A dword with the terminator is stored with its bytes from
// it on cleared, and whole dwords and then bytes follow; after a terminator
// copied as a byte, bytes come first until the destination is aligned.
// Forwards, so a destination below an overlapping source gets the same
// bytes, and one above it reads what it wrote, as the original does.
civ3::gaddr<char> civ3::crt::strncpy_msvc(rc::Cpu& c, gaddr<char> dst, gaddr<const char> src, uint32_t n) {
	const Bytes in(c, src), out(c, dst);
	uint32_t s = 0, d = 0;
	if (!n) return dst;
	for (; civ3::pointer_bits(src + s, 3); ++s) {
		const uint8_t b = in.at<uint8_t>(s);
		out.at<uint8_t>(d++) = b;
		if (!--n) return dst;
		if (!b) {
			for (; civ3::pointer_bits(dst + d, 3); --n) {
				out.at<uint8_t>(d++) = 0;
				if (n == 1) return dst;
			}
			pad(out, d, n);
			return dst;
		}
	}
	for (; n >= 4; n -= 4, s += 4, d += 4) {
		const uint32_t x = in.at<uint32_t>(s);
		if (const uint32_t k = zero_byte(x); k < 4) {
			out.at<uint32_t>(d) = k ? x & 0xFFFFFFFFu >> 8 * (4 - k) : 0;
			pad(out, d + 4, n - 4);
			return dst;
		}
		out.at<uint32_t>(d) = x;
	}
	for (; n; --n) {
		const uint8_t b = in.at<uint8_t>(s++);
		out.at<uint8_t>(d++) = b;
		if (!b) {
			pad(out, d, n - 1);
			return dst;
		}
	}
	return dst;
}

CIV3_ADAPTER(strncpy, civ3::crt::strncpy_msvc);
