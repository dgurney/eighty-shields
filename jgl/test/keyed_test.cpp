// jgl/include/jgl/keyed.h's copy against the pixel loop it replaces: rows of
// every width up to 300 at every alignment, with none to all of their pixels
// the key, onto two fills of the destination, so that a byte written that
// the loop leaves shows as a difference. Run with `ctest --test-dir build`.

#include "jgl/keyed.h"

#include <cstdio>
#include <random>
#include <vector>

namespace {

void pixel_loop(uint8_t* to, const uint8_t* from, uint32_t n, uint16_t key) {
	for (uint32_t k = 0; k != n; ++k) {
		uint16_t pixel;
		std::memcpy(&pixel, from + 2 * k, 2);
		if (pixel != key) std::memcpy(to + 2 * k, &pixel, 2);
	}
}

} // namespace

int main() {
	constexpr uint16_t key = 0x7c1f;
	std::mt19937 random(1);
	int failures = 0, checked = 0;
	for (uint32_t n = 0; n <= 300; ++n)
		for (uint32_t offset = 0; offset != 4; ++offset)
			for (uint32_t quarters = 0; quarters <= 4; ++quarters) {
				// The source at odd addresses too, and bytes either side of
				// the destination's row, which the copy must not touch.
				std::vector<uint8_t> from(2 * n + offset);
				uint8_t* const row = from.data() + offset;
				for (uint32_t k = 0; k != n; ++k) {
					const uint16_t pixel = random() % 4 < quarters ? key : static_cast<uint16_t>(random());
					std::memcpy(row + 2 * k, &pixel, 2);
				}
				for (const uint8_t fill : {uint8_t{0x00}, uint8_t{0xa5}}) {
					std::vector<uint8_t> want(2 * n + 64, fill), got(2 * n + 64, fill);
					pixel_loop(want.data() + 32, row, n, key);
					jgl::keyed::copy(got.data() + 32, row, n, key);
					++checked;
					if (got != want && failures++ < 10)
						std::printf("FAIL %u pixels, offset %u, %u quarters the key, fill %#x\n", n, offset, quarters,
						            fill);
				}
			}
	std::printf("%d of %d rows differ\n", failures, checked);
	return failures != 0;
}
