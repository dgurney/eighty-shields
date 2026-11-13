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
	// The achievements that have earned it a level, a bit each, as
	// palace_earn_upgrade (0x0057ccd0) sets them; 0 from the reset.
	uint32_t achievements;             // 0x1c
	// The part built at each place, by the palace's screen as it builds a
	// level there (0x0057c9fc); -1 from the reset.
	int32_t parts[32];                 // 0x20
	// Set to all the levels it has earned by palace_upgrade (0x0057cd10),
	// which palace_can_upgrade compares them with; the reset leaves it.
	int32_t unknown_a0;                // 0xa0
	// The levels built, and the places built at, a bit each (bit k for
	// place k), which the palace's screen adds to as it builds a level
	// (0x0057ca08 to 0x0057ca15); 0 from the reset.
	int32_t levels_built;              // 0xa4
	uint32_t built;                    // 0xa8
	// The levels earned and not yet built, which an achievement adds to
	// (0x0057ccf4, at most 32 with those built) and a level built takes
	// from; 0 from the reset.
	int32_t levels_to_build;           // 0xac
};
static_assert(offsetof(PalaceLayout, achievements) == 0x1c);
static_assert(offsetof(PalaceLayout, parts) == 0x20);
static_assert(offsetof(PalaceLayout, unknown_a0) == 0xa0);
static_assert(offsetof(PalaceLayout, levels_built) == 0xa4);
static_assert(offsetof(PalaceLayout, built) == 0xa8);
static_assert(offsetof(PalaceLayout, levels_to_build) == 0xac);
static_assert(sizeof(PalaceLayout) == 0xb0);

struct Palace : View<Palace, PalaceLayout> {
	using View::View;
	CIV3_FIELDS(io, achievements, parts, unknown_a0, levels_built, built, levels_to_build)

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

namespace palaces {

// The stage of the palace (0x0057d6c0), which the City View draws the city
// of its owner's capital by: 3 with all of places 1 to 16 built, else 2
// with any of places 3, 4, 7, 8, 11 and 14 built, else 1 with a level
// earned (built or not), else 0.
int32_t stage(rc::Cpu& c, Palace self);
// The levels a player's achievements earn its palace at its turn
// (0x0057cda0, civ3/game/palace.cpp).
// A level earned for achievement `a` (a bit of achievements), once, up to
// 32 levels built and to build.
void earn_upgrade(rc::Cpu& c, Palace self, uint32_t a);
void add_levels(rc::Cpu& c, Palace self, int32_t player);

} // namespace palaces

} // namespace civ3

CIV3_NATIVE(thiscall, civ3::palaces::stage, palace_stage);
CIV3_NATIVE(thiscall, civ3::palaces::earn_upgrade, palace_earn_upgrade);
CIV3_NATIVE(thiscall, civ3::palaces::add_levels, palace_add_levels);
