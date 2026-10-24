// The network game's queue of animations (civ3/include/civ3/game/animation_queue.h).

#include "civ3/game/animation_queue.h"

#include "civ3/override.h"

#include <iterator>

namespace civ3::mp {

namespace {

constexpr uint32_t entries = 0x2000;
// The arrays' offsets in the network object: whether an entry has started,
// then the moved ones: the unit's id, the kind, the player, three bytes and
// three dwords of what the animation does [guess], the time and a last
// dword; and one that does not move.
constexpr uint32_t started = 0x2268, times = 0x3a268, unmoved = 0x20268, flag_b = 0x1e268;
struct Array {
	uint32_t offset, size;
};
constexpr Array moved[] = {{0x4268, 4},  {0xc268, 4},  {0x14268, 4}, {0x1c268, 1}, {flag_b, 1},
                           {0x28268, 4}, {0x30268, 4}, {0x38268, 1}, {times, 4},   {0x7226c, 4}};

uint32_t at(uint32_t array, uint32_t i, uint32_t size) { return civ3::globals::mp_object + array + size * i; }

} // namespace

void queue_animation(rc::Cpu& c, int32_t unit, int32_t kind, int32_t player, uint32_t now) {
	uint32_t count = 0;
	for (uint32_t i = 0; i < entries; ++i)
		if (rc::rd32(c.mem, at(times, i, 4))) count = i + 1;
	uint32_t i = 0;
	while (i < count && (rc::rd8(c.mem, at(started, i, 1)) || now >= rc::rd32(c.mem, at(times, i, 4)))) ++i;
	if (i < count) {
		for (uint32_t j = count; j > i; --j) {
			for (const Array a : moved) {
				if (a.size == 4)
					rc::wr32(c.mem, at(a.offset, j, 4), rc::rd32(c.mem, at(a.offset, j - 1, 4)));
				else
					rc::wr8(c.mem, at(a.offset, j, 1), rc::rd8(c.mem, at(a.offset, j - 1, 1)));
			}
		}
	}
	const uint32_t values[] = {static_cast<uint32_t>(unit), static_cast<uint32_t>(kind), static_cast<uint32_t>(player),
	                           0, 0, ~0u, ~0u, 0, now, ~0u};
	for (size_t k = 0; k < std::size(moved); ++k) {
		if (moved[k].size == 4)
			rc::wr32(c.mem, at(moved[k].offset, i, 4), values[k]);
		else
			rc::wr8(c.mem, at(moved[k].offset, i, 1), static_cast<uint8_t>(values[k]));
		if (moved[k].offset == flag_b) rc::wr32(c.mem, at(unmoved, i, 4), ~0u);
	}
}

} // namespace civ3::mp
