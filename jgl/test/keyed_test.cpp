// Exhaustively compare keyed::copy against a scalar pixel loop across row
// widths, alignments, key densities, key runs, and destination fills.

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
			for (uint32_t quarters = 0; quarters <= 5; ++quarters) {
				// The source at odd addresses too, and bytes either side of
				// the destination's row, which the copy must not touch.
				std::vector<uint8_t> from(2 * n + offset);
				uint8_t* const row = from.data() + offset;
				// Five quarters: runs of key and drawn pixels of random lengths,
				// as a sprite's edges have them.
				bool keyed = false;
				for (uint32_t k = 0, run = 0; k != n; ++k) {
					if (quarters == 5 && run-- == 0) {
						keyed = !keyed;
						run = 1 + random() % 40;
					}
					const bool is_key = quarters == 5 ? keyed : random() % 4 < quarters;
					const uint16_t pixel = is_key ? key : static_cast<uint16_t>(random());
					std::memcpy(row + 2 * k, &pixel, 2);
				}
				// A fill of -1 is random bytes, the same in both rows.
				for (const int fill : {0x00, 0xa5, -1}) {
					std::vector<uint8_t> want(2 * n + 64, static_cast<uint8_t>(fill));
					if (fill < 0)
						for (uint8_t& b : want) b = static_cast<uint8_t>(random());
					std::vector<uint8_t> got = want;
					pixel_loop(want.data() + 32, row, n, key);
					jgl::keyed::copy(got.data() + 32, row, n, key);
					++checked;
					if (got != want && failures++ < 10)
						std::printf("FAIL %u pixels, offset %u, %u quarters the key (5: runs), fill %d\n", n, offset,
						            quarters, fill);
				}
			}
	std::printf("%d of %d rows differ\n", failures, checked);
	return failures != 0;
}
