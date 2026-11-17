// A row of a 16-bit sprite onto a surface's, but for the sprite's pixels of
// its key, in host memory: the pixel loop of jgl/sprite_draw.cpp's draw_16,
// which was the largest cost of a played session. It writes only the bytes
// the pixel loop writes and reads only the row (jgl/test/keyed_test.cpp).
// The caller keeps the pixel loop where the two rows overlap, as then its
// order of reads and writes decides.
//
// Most of what it reads is the key: in the golden master's sessions, 92% of
// the groups of eight pixels are all the key. So it skips 32 at a time where
// all are, and copies eight that hold no key whole. The compilers' generic
// vectors make this SSE2 on x86-64 and NEON on ARM64, so every host runs
// the same code; AVX-512 took only another 2% off the golden list's time.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace jgl::keyed {

namespace detail {

using Pixels = uint16_t __attribute__((vector_size(16)));
using Lanes = int8_t __attribute__((vector_size(8)));

inline void one(uint8_t* to, const uint8_t* from, size_t k, uint16_t key) {
	uint16_t pixel;
	std::memcpy(&pixel, from + 2 * k, 2);
	if (pixel != key) std::memcpy(to + 2 * k, &pixel, 2); // raw: the stack audit's build draws with the pixel loop
}

inline void eight(uint8_t* to, const uint8_t* from, size_t k, uint16_t key) {
	Pixels pixels;
	std::memcpy(&pixels, from + 2 * k, sizeof pixels);
	const Lanes drawn = __builtin_convertvector(pixels != key, Lanes);
	uint64_t mask;
	std::memcpy(&mask, &drawn, sizeof mask);
	if (mask == ~uint64_t{0}) {
		std::memcpy(to + 2 * k, &pixels, sizeof pixels); // raw: as above
	} else if (mask) {
		for (size_t i = k; i != k + 8; ++i) one(to, from, i, key);
	}
}

} // namespace detail

inline void copy(uint8_t* to, const uint8_t* from, uint32_t n, uint16_t key) {
	using detail::Pixels;
	size_t k = 0;
	for (; k + 32 <= n; k += 32) {
		Pixels a, b, c, d;
		std::memcpy(&a, from + 2 * k, sizeof a);
		std::memcpy(&b, from + 2 * k + 16, sizeof b);
		std::memcpy(&c, from + 2 * k + 32, sizeof c);
		std::memcpy(&d, from + 2 * k + 48, sizeof d);
		const Pixels other = (a ^ key) | (b ^ key) | (c ^ key) | (d ^ key);
		uint64_t half[2];
		std::memcpy(half, &other, sizeof half); // raw: host locals
		if (half[0] | half[1])
			for (size_t i = k; i != k + 32; i += 8) detail::eight(to, from, i, key);
	}
	for (; k + 8 <= n; k += 8) detail::eight(to, from, k, key);
	for (; k != n; ++k) detail::one(to, from, k, key);
}

} // namespace jgl::keyed
