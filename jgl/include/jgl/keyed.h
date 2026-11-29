// Vectorized 16-bit color-keyed row copy for non-overlapping rows.
// Most pixels are the key (~92%), so 32-pixel all-key runs are skipped in bulk.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace jgl::keyed {

namespace detail {

using Pixels = uint16_t __attribute__((vector_size(16)));

inline void one(uint8_t* to, const uint8_t* from, size_t k, uint16_t key) {
	uint16_t pixel;
	std::memcpy(&pixel, from + 2 * k, 2);
	if (pixel != key) std::memcpy(to + 2 * k, &pixel, 2);
}

// Eight pixels: a group of only drawn pixels is stored whole, and a mixed one
// takes the destination's pixels where the source has the key.
inline void eight(uint8_t* to, const uint8_t* from, size_t k, uint16_t key) {
	Pixels pixels;
	std::memcpy(&pixels, from + 2 * k, sizeof pixels);
	const Pixels drawn = reinterpret_cast<Pixels>(pixels != key);
	uint64_t mask[2];
	std::memcpy(mask, &drawn, sizeof mask);
	if ((mask[0] & mask[1]) == ~uint64_t{0}) {
		std::memcpy(to + 2 * k, &pixels, sizeof pixels);
	} else if (mask[0] | mask[1]) {
		Pixels under;
		std::memcpy(&under, to + 2 * k, sizeof under);
		const Pixels out = (pixels & drawn) | (under & ~drawn);
		std::memcpy(to + 2 * k, &out, sizeof out);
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
		std::memcpy(half, &other, sizeof half);
		if (half[0] | half[1])
			for (size_t i = k; i != k + 32; i += 8) detail::eight(to, from, i, key);
	}
	for (; k + 8 <= n; k += 8) detail::eight(to, from, k, key);
	for (; k != n; ++k) detail::one(to, from, k, key);
}

} // namespace jgl::keyed
