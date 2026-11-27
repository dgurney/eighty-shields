// Player palaces (PALV records) and the Palace View screen.
#pragma once

#include "civ3/engine/dataio.h"
#include "civ3/ui/controls.h"
#include "civ3/guest/override.h"
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"

namespace civ3 {

struct PalaceLayout {
	embed<DataIO> io;                  // 0x00, "PALV"
	uint32_t achievements;             // 0x1c, bit per achievement earned (0x0057ccd0)
	int32_t parts[32];                 // 0x20, built style per slot, -1 if empty
	int32_t levels_offered;            // 0xa0, total levels offered at last prompt (0x0057cd10)
	int32_t levels_built;              // 0xa4
	uint32_t built;                    // 0xa8, bit per built slot
	int32_t levels_to_build;           // 0xac, earned but unbuilt (max 32 total)
};
struct Palace : View<Palace, PalaceLayout> {
	using View::View;
	CIV3_FIELDS(io, achievements, parts, levels_offered, levels_built, built, levels_to_build)
	CIV3_SAVE_FIELDS((achievements, 0x1c, 0x4), (parts, 0x20, 0x80), (levels_offered, 0xa0, 0x4), (levels_built, 0xa4, 0x4),
	                 (built, 0xa8, 0x4), (levels_to_build, 0xac, 0x4))

	static constexpr uint32_t count = 32;
};

inline constexpr SavedRange<Palace> palace_block = CIV3_SAVED(Palace, achievements, levels_to_build);

CIV3_GLOBAL(the_palaces, palaces, embed<Palace>[Palace::count]);

// Palace View form; assets loaded on show (0x0057b550) and freed on close (0x0057bff0).
struct PalaceViewLayout {
	embed<Form> form;                  // 0x0000
	gaddr<Palace> palace;              // 0x0574
	int32_t close_box[4];              // 0x0578, left, top, right, bottom
	embed<Button> close_button;        // 0x0588, id 5
	embed<Button> style_buttons[5];    // 0x0c5c, ids 0..4
	embed<Sprite> style_pictures[15];  // 0x2e80, up / hover / active per style
	embed<Sprite> picture;             // 0x3114, art\PalaceView\bkgr.pcx
	gaddr<Sprite> style_sprites[5];    // 0x3140
	embed<Surface> surface;            // 0x3154, hit-test surface of selectable parts
	gaddr<void> places;                // 0x340c, (x, y) coords per part
	int32_t style;                     // 0x3410, active style or -1
	int32_t part_counts[5];            // 0x3414, up to 32 per style
	gaddr<void> part_needs[5];         // 0x3428, prerequisite slot masks per part
	int32_t most_parts;                // 0x343c, max part count across styles
	int32_t hover;                     // 0x3440, hovered part index or -1
	int32_t pending_key;               // 0x3444, advisor hotkey forwarded on close
	uint8_t loaded;                    // 0x3448
	uint8_t pad0[0x344c - 0x3449];
};
struct PalaceView : View<PalaceView, PalaceViewLayout> {
	using View::View;
	CIV3_FIELDS(form, palace, close_box, close_button, style_buttons, style_pictures, picture, style_sprites, surface,
	            places, style, part_counts, part_needs, most_parts, hover, pending_key, loaded)

	static constexpr uint32_t sprite_size = sizeof(SpriteLayout);
	static constexpr uint32_t styles = 5;
	static constexpr int32_t close_id = 5;
};

namespace palaces {

// 0x0057cb40
void draw_choices(PalaceView self);
// 0x0057d6c0
int32_t stage(Palace self);
// 0x0057ccd0
void earn_upgrade(Palace self, uint32_t a);
// 0x0057cda0
void add_levels(Palace self, int32_t player);

} // namespace palaces

} // namespace civ3
