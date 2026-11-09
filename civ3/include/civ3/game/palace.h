// The players' palaces (the global palaces, one per player up to
// palaces_end), the records that each save holds, and the palace's view
// (the global palace_view), the screen on which a player builds one.
#pragma once

#include "civ3/native.h"
#include "civ3/view.h"

namespace civ3 {

// A palace, as far as its reset (0x0057cd70) and the view's start-up
// write it: the record's base (engine/dataio.h) and the parts built.
struct PalaceLayout {
	uint8_t pad0[0x1c];                // 0x00, the saved record's base
	int32_t unknown_1c;                // 0x1c, 0 from the reset
	int32_t parts[32];                 // 0x20, -1 from the reset [guess: the part built at each place]
	uint8_t pad1[0xa4 - 0xa0];
	int32_t unknown_a4;                // 0xa4, 0 from the reset
	int32_t unknown_a8;                // 0xa8, 0 from the reset
	int32_t unknown_ac;                // 0xac, 0 from the reset
};
static_assert(offsetof(PalaceLayout, unknown_1c) == 0x1c);
static_assert(offsetof(PalaceLayout, parts) == 0x20);
static_assert(offsetof(PalaceLayout, unknown_a4) == 0xa4);
static_assert(offsetof(PalaceLayout, unknown_ac) == 0xac);
static_assert(sizeof(PalaceLayout) == 0xb0);

struct Palace : View<Palace, PalaceLayout> {
	using View::View;
	CIV3_FIELDS(unknown_1c, parts, unknown_a4, unknown_a8, unknown_ac)

	// One per player, from palaces to palaces_end.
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
