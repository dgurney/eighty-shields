// The players' palaces: one static object of 0xb0 bytes per player, from
// the 0x1600 bytes of `palaces`, in the player's order. Each is a DataIO whose
// one record (PALV) a saved game holds after the cities', written and read
// with DataIO's own write and read; palace_reset (0x0057cd70) sets it as a
// new game and a load find it. And the palace's view (the global
// palace_view), the screen on which a player builds one.
#pragma once

#include "civ3/engine/dataio.h"
#include "civ3/override.h"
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

// The palace's view, as far as its start-up and its drawing of the parts to
// choose read it: the palace it shows, its picture's size, the five styles'
// parts (sprites of 0x2c bytes, how many, and the places each needs built
// first, a mask each), its surface, the parts' places on the picture, and
// the style shown.
struct PalaceViewLayout {
	static constexpr bool partial = true;

	uint8_t pad0[0x574];
	uint32_t palace;                   // 0x574, the Palace it shows
	uint8_t pad0a[0x312c - 0x578];
	int32_t width;                     // 0x312c, its picture's
	int32_t height;                    // 0x3130
	uint8_t pad0b[0x3140 - 0x3134];
	uint32_t style_sprites[5];         // 0x3140, each style's parts' sprites, 0x2c bytes each
	uint8_t surface[0x340c - 0x3154];  // 0x3154, the surface it draws on
	uint32_t places;                   // 0x340c, the parts' places on the picture, an (x, y) each
	int32_t style;                     // 0x3410, the style shown, -1 from the reset
	int32_t part_counts[5];            // 0x3414, each style's parts
	uint32_t part_needs[5];            // 0x3428, each style's parts' places to be built first, a mask each
	int32_t unknown_343c;              // 0x343c
	int32_t unknown_3440;              // 0x3440
};
static_assert(offsetof(PalaceViewLayout, palace) == 0x574);
static_assert(offsetof(PalaceViewLayout, width) == 0x312c);
static_assert(offsetof(PalaceViewLayout, style_sprites) == 0x3140);
static_assert(offsetof(PalaceViewLayout, surface) == 0x3154);
static_assert(offsetof(PalaceViewLayout, places) == 0x340c);
static_assert(offsetof(PalaceViewLayout, style) == 0x3410);
static_assert(offsetof(PalaceViewLayout, part_counts) == 0x3414);
static_assert(offsetof(PalaceViewLayout, part_needs) == 0x3428);
static_assert(offsetof(PalaceViewLayout, unknown_343c) == 0x343c);
static_assert(offsetof(PalaceViewLayout, unknown_3440) == 0x3440);

struct PalaceView : View<PalaceView, PalaceViewLayout> {
	using View::View;
	CIV3_FIELDS(palace, width, height, style_sprites, surface, places, style, part_counts, part_needs, unknown_343c,
	            unknown_3440)

	static constexpr uint32_t sprite_size = 0x2c;
};

namespace palaces {

// The palace's view drawn with the parts its palace may build next
// (0x0057cb40).
void draw_choices(rc::Cpu& c, PalaceView self);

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
CIV3_NATIVE(thiscall, civ3::palaces::draw_choices, palace_view_draw_choices);
