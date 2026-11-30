// MSVC 6 strncpy: preserves forward dword/byte read/write order for overlapping scenario loader copies.

#include "civ3/crt/runtime.h"
#include "civ3/raw.h"
#include "civ3/guest/override.h"

namespace {


// The index of the first zero byte of a dword, or 4 if it has none.
uint32_t zero_byte(uint32_t x) {
	uint32_t k = 0;
	while (k < 4 && x >> 8 * k & 0xFF) ++k;
	return k;
}

// `n` zero bytes from `d` as strncpy pads: dwords, aligned or not, then
// bytes.
void pad(uint8_t* out, uint32_t d, uint32_t n) {
	for (; n >= 4; n -= 4, d += 4) civ3::store<uint32_t>(out + d, 0);
	for (; n; --n) out[d++] = 0;
}

} // namespace

// Forward byte-align, dword copy, tail byte copy, and zero-padding matching MSVC 6's overlap behavior.
civ3::gaddr<char> civ3::crt::strncpy_msvc(gaddr<char> dst, gaddr<const char> src, uint32_t n) {
	const uint8_t* const in = civ3::raw_bytes(src);
	uint8_t* const out = civ3::raw_bytes(dst);
	uint32_t s = 0, d = 0;
	if (!n) return dst;
	for (; civ3::pointer_bits(src + static_cast<int32_t>(s), 3); ++s) {
		const uint8_t b = in[s];
		out[d++] = b;
		if (!--n) return dst;
		if (!b) {
			for (; civ3::pointer_bits(dst + static_cast<int32_t>(d), 3); --n) {
				out[d++] = 0;
				if (n == 1) return dst;
			}
			pad(out, d, n);
			return dst;
		}
	}
	for (; n >= 4; n -= 4, s += 4, d += 4) {
		const uint32_t x = civ3::load<uint32_t>(in + s);
		if (const uint32_t k = zero_byte(x); k < 4) {
			civ3::store<uint32_t>(out + d, k ? x & 0xFFFFFFFFu >> 8 * (4 - k) : 0);
			pad(out, d + 4, n - 4);
			return dst;
		}
		civ3::store<uint32_t>(out + d, x);
	}
	for (; n; --n) {
		const uint8_t b = in[s++];
		out[d++] = b;
		if (!b) {
			pad(out, d, n - 1);
			return dst;
		}
	}
	return dst;
}

