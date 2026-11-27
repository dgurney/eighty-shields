// The players' palaces: one static object of 0xb0 bytes per player, from
// the 0x1600 bytes of `palaces`, in the player's order. Each is a DataIO whose
// one record (PALV) a saved game holds after the cities', written and read
// with DataIO's own write and read; palace_reset (0x0057cd70) sets it as a
// new game and a load find it. And the palace's view (the global
// palace_view), the screen on which a player builds one.
#pragma once

#include "civ3/engine/dataio.h"
#include "civ3/ui/controls.h"
#include "civ3/guest/override.h"
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"

namespace civ3 {

struct PalaceLayout {
	embed<DataIO> io;                  // 0x00, "PALV"
	// The achievements that have earned it a level, a bit each, as
	// palace_earn_upgrade (0x0057ccd0) sets them; 0 from the reset.
	uint32_t achievements;             // 0x1c
	// The part built at each place, by the palace's screen as it builds a
	// level there (0x0057c9fc); -1 from the reset.
	int32_t parts[32];                 // 0x20
	// The levels it has been offered, all those it had earned when
	// palace_upgrade (0x0057cd10) last offered one, which
	// palace_can_upgrade compares them with; the reset leaves it.
	int32_t levels_offered;            // 0xa0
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
// Original PalaceLayout.achievements = 0x1c.
// Original PalaceLayout.parts = 0x20.
// Original PalaceLayout.levels_offered = 0xa0.
// Original PalaceLayout.levels_built = 0xa4.
// Original PalaceLayout.built = 0xa8.
// Original PalaceLayout.levels_to_build = 0xac.
// Original PalaceLayout size = 0xb0.
struct Palace : View<Palace, PalaceLayout> {
	using View::View;
	CIV3_FIELDS(io, achievements, parts, levels_offered, levels_built, built, levels_to_build)
	CIV3_SAVE_FIELDS((achievements, 0x1c, 0x4), (parts, 0x20, 0x80), (levels_offered, 0xa0, 0x4), (levels_built, 0xa4, 0x4),
	                 (built, 0xa8, 0x4), (levels_to_build, 0xac, 0x4))

	static constexpr uint32_t count = 32;
};

inline constexpr SavedRange<Palace> palace_block = CIV3_SAVED(Palace, achievements, levels_to_build);

CIV3_GLOBAL(the_palaces, palaces, embed<Palace>[Palace::count]);

// The palace's view (the global palace_view, a form of its own): the
// palace it shows, its close button and the five styles' buttons with their
// pictures, its background, each style's parts (sprites of 0x2c bytes, how
// many, and the places each needs built first, a mask each, which
// Text\PalaceView.txt gives), the surface of the parts to choose, on which
// each is drawn in the colour of its index, the parts' places on the picture
// and the style shown. palace_view_load (0x0057b550) loads them as it shows
// and palace_view_unload (0x0057bff0) lets them go as it closes.
struct PalaceViewLayout {
	embed<Form> form;                  // 0x0000, its window's vtable palace_view_vtable, its surface part's palace_view_part_vtable
	gaddr<Palace> palace;              // 0x0574, the Palace it shows
	// The close button's place, at (0x3cc, 0xf) of the picture, 0x2a
	// square (the load's, 0x0057bee5).
	int32_t close_box[4];              // 0x0578, left, top, right, bottom
	embed<Button> close_button;        // 0x0588, id 5
	embed<Button> style_buttons[5];    // 0x0c5c, ids 0 to 4, shown while it has levels to build
	// Each style's button's pictures: up, under the mouse, and the style
	// shown's (the load's PVICONS_ lines).
	embed<Sprite> style_pictures[15];  // 0x2e80
	embed<Sprite> picture;             // 0x3114, art\PalaceView\bkgr.pcx
	gaddr<Sprite> style_sprites[5];    // 0x3140, each style's parts' sprites, new[]'s of 0x2c bytes each
	embed<Surface> surface;            // 0x3154, the parts to choose, each drawn in its index (palace_view_draw_choices)
	gaddr<void> places;                // 0x340c, the parts' places on the picture, an (x, y) each, new's
	int32_t style;                     // 0x3410, the style shown, -1 from the reset
	int32_t part_counts[5];            // 0x3414, each style's parts, at most 32
	gaddr<void> part_needs[5];         // 0x3428, each style's parts' places to be built first, new's of a mask each
	// The most parts of a style, the count of places (which
	// palace_can_upgrade reads).
	int32_t most_parts;                // 0x343c
	// The part under the mouse (its index on the surface of the parts to
	// choose), -1 for none.
	int32_t hover;                     // 0x3440
	// A key that closed it which goes on to the main screen (F1 to F8, F10
	// and F11: the advisors' and the other screens'), posted as it closes; 0
	// for none.
	int32_t pending_key;               // 0x3444
	uint8_t loaded;                    // 0x3448, 1 once its load succeeded
	uint8_t pad0[0x344c - 0x3449];
};
// Original PalaceViewLayout.palace = 0x574.
// Original PalaceViewLayout.close_box = 0x578.
// Original PalaceViewLayout.close_button = 0x588.
// Original PalaceViewLayout.style_buttons = 0xc5c.
// Original PalaceViewLayout.style_pictures = 0x2e80.
// Original PalaceViewLayout.picture = 0x3114.
// Original PalaceViewLayout.style_sprites = 0x3140.
// Original PalaceViewLayout.surface = 0x3154.
// Original PalaceViewLayout.places = 0x340c.
// Original PalaceViewLayout.style = 0x3410.
// Original PalaceViewLayout.part_counts = 0x3414.
// Original PalaceViewLayout.part_needs = 0x3428.
// Original PalaceViewLayout.most_parts = 0x343c.
// Original PalaceViewLayout.hover = 0x3440.
// Original PalaceViewLayout.pending_key = 0x3444.
// Original PalaceViewLayout.loaded = 0x3448.
// Original PalaceViewLayout size = 0x344c.
struct PalaceView : View<PalaceView, PalaceViewLayout> {
	using View::View;
	CIV3_FIELDS(form, palace, close_box, close_button, style_buttons, style_pictures, picture, style_sprites, surface,
	            places, style, part_counts, part_needs, most_parts, hover, pending_key, loaded)

	static constexpr uint32_t sprite_size = sizeof(SpriteLayout);
	static constexpr uint32_t styles = 5;
	// The close button's id; the styles' are their indexes.
	static constexpr int32_t close_id = 5;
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
