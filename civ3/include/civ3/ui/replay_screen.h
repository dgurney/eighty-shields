// The replay screen (globals::replay_screen, 0x00c885c8; vtables
// replay_screen_vtable and replay_screen_part_vtable), as far as its
// constructor (0x0058c490) makes it.
#pragma once

#include "civ3/engine/flc.h"
#include "civ3/ui/controls.h"
#include "civ3/override.h"
#include "civ3/view.h"

namespace civ3 {

struct ReplayScreenLayout {
	static constexpr bool partial = true;

	embed<Form> form;                  // 0x0000
	embed<Sprite> sprite_574;          // 0x0574
	embed<Sprite> sprites_5a0[15];     // 0x05a0, five arrays of three [what: not known]
	embed<Sprite> sprite_834;          // 0x0834
	uint8_t picker[0x3d20 - 0x860];    // 0x0860, a picker (picker_construct's), vtable replay_picker_vtable
	uint8_t list_box[0x43f8 - 0x3d20]; // 0x3d20, list_box_construct's with 1
	uint8_t button[0x4acc - 0x43f8];   // 0x43f8
	uint8_t check_box[0x51dc - 0x4acc]; // 0x4acc, check_box_construct's with 1
	uint8_t flag_51dc;                 // 0x51dc, 0 from the constructor [what: not known]
	uint8_t pad0[3];
	uint32_t popup_form;               // 0x51e0, get_popup_form's
	uint8_t minimap[0x18];             // 0x51e4, map_view_construct's
};
static_assert(offsetof(ReplayScreenLayout, sprite_574) == 0x0574);
static_assert(offsetof(ReplayScreenLayout, sprites_5a0) == 0x05a0);
static_assert(offsetof(ReplayScreenLayout, sprite_834) == 0x0834);
static_assert(offsetof(ReplayScreenLayout, picker) == 0x0860);
static_assert(offsetof(ReplayScreenLayout, list_box) == 0x3d20);
static_assert(offsetof(ReplayScreenLayout, button) == 0x43f8);
static_assert(offsetof(ReplayScreenLayout, check_box) == 0x4acc);
static_assert(offsetof(ReplayScreenLayout, flag_51dc) == 0x51dc);
static_assert(offsetof(ReplayScreenLayout, popup_form) == 0x51e0);
static_assert(offsetof(ReplayScreenLayout, minimap) == 0x51e4);

struct ReplayScreen : View<ReplayScreen, ReplayScreenLayout> {
	using View::View;
	CIV3_FIELDS(form, sprite_574, sprites_5a0, sprite_834, picker, list_box, button, check_box, flag_51dc, popup_form,
	            minimap)
};

} // namespace civ3
