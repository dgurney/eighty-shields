// The players' palaces: one static object of 0xb0 bytes per player, from
// `palaces` to `palaces_end`, in the player's order. Each is a DataIO whose
// one record (PALV) a saved game holds after the cities', written and read
// with DataIO's own write and read; palace_reset (0x0057cd70) sets it as a
// new game and a load find it.
#pragma once

#include "civ3/engine/dataio.h"
#include "civ3/view.h"

namespace civ3 {

struct PalaceLayout {
	embed<DataIO> io;                  // 0x00, "PALV"
	int32_t unknown_1c;                // 0x1c, 0 from the reset
	int32_t parts[32];                 // 0x20, -1 from the reset [guess: the palace's parts, by place]
	int32_t unknown_a0;                // 0xa0, which the reset leaves
	int32_t unknown_a4;                // 0xa4, 0 from the reset
	int32_t unknown_a8;                // 0xa8, 0 from the reset
	int32_t unknown_ac;                // 0xac, 0 from the reset
};
static_assert(offsetof(PalaceLayout, unknown_1c) == 0x1c);
static_assert(offsetof(PalaceLayout, parts) == 0x20);
static_assert(offsetof(PalaceLayout, unknown_a0) == 0xa0);
static_assert(offsetof(PalaceLayout, unknown_a4) == 0xa4);
static_assert(offsetof(PalaceLayout, unknown_ac) == 0xac);
static_assert(sizeof(PalaceLayout) == 0xb0);

struct Palace : View<Palace, PalaceLayout> {
	using View::View;
	CIV3_FIELDS(io, unknown_1c, parts, unknown_a0, unknown_a4, unknown_a8, unknown_ac)

	static constexpr uint32_t count = 32;
};

inline Array<Palace, Palace::count> the_palaces(const rc::Cpu& c) { return {c.mem, globals::palaces}; }

} // namespace civ3
