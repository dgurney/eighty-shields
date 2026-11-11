// The players' palaces: one static object of 0xb0 bytes per player, from
// the 0x1600 bytes of `palaces`, in the player's order. Each is a DataIO whose
// one record (PALV) a saved game holds after the cities', written and read
// with DataIO's own write and read; palace_reset (0x0057cd70) sets it as a
// new game and a load find it. And the palace's view (the global
// palace_view), the screen on which a player builds one.
#pragma once

#include "civ3/engine/dataio.h"
#include "civ3/native.h"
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

// The palace's view, as far as its start-up writes it: three rows of five
// dwords [what: not known] and the dwords around the one its reset sets
// (0x0057b540) to -1.
struct PalaceViewLayout {
	static constexpr bool partial = true;

	uint8_t pad0[0x3140];
	int32_t unknown_3140[5];           // 0x3140
	uint8_t pad1[0x340c - 0x3154];
	int32_t unknown_340c;              // 0x340c
	int32_t unknown_3410;              // 0x3410, -1 from the reset
	int32_t unknown_3414[5];           // 0x3414
	int32_t unknown_3428[5];           // 0x3428
	int32_t unknown_343c;              // 0x343c
	int32_t unknown_3440;              // 0x3440
};
static_assert(offsetof(PalaceViewLayout, unknown_3140) == 0x3140);
static_assert(offsetof(PalaceViewLayout, unknown_340c) == 0x340c);
static_assert(offsetof(PalaceViewLayout, unknown_3410) == 0x3410);
static_assert(offsetof(PalaceViewLayout, unknown_3414) == 0x3414);
static_assert(offsetof(PalaceViewLayout, unknown_3428) == 0x3428);
static_assert(offsetof(PalaceViewLayout, unknown_343c) == 0x343c);
static_assert(offsetof(PalaceViewLayout, unknown_3440) == 0x3440);

struct PalaceView : View<PalaceView, PalaceViewLayout> {
	using View::View;
	CIV3_FIELDS(unknown_3140, unknown_340c, unknown_3410, unknown_3414, unknown_3428, unknown_343c, unknown_3440)
};

} // namespace civ3
