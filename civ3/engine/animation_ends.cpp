// The ends of the animations' parts (civ3/include/civ3/engine/animation.h;
// animation_destruct's, 0x004023a0, is recompiled): the FLC player's, the
// animation's base's, its summary's (C3X's AnimationSummary, at 4) and the
// base of the animations' info (C3X's Animation_Info, whose destructor,
// 0x00405c70, frees its data and ends with it).
#include "civ3/crt/runtime.h"
#include "civ3/engine/flc.h"
#include "civ3/override.h"

CIV3_HAND_WRITTEN(flc_player_release);
CIV3_HAND_WRITTEN(sprite_release);
CIV3_HAND_WRITTEN(animation_summary_destruct);
CIV3_RECOMPILED(animation_destruct);

namespace {
namespace g = civ3::globals;
void wr(rc::Cpu& c, uint32_t at, uint32_t v) { rc::wr32(c.mem, at, v); }
} // namespace

// The FLC player's destructor (0x004034e0): its vtable, its release, then
// its sprite (the sprite's vtable and release).
CIV3_THISCALL(flc_player_destruct, 0) {
	const civ3::FlcPlayer player(c, c.ecx);
	player.vtable() = g::flc_player_vtable;
	civ3::call_method(c, civ3_flc_player_release, player.addr);
	wr(c, player.sprite().addr, g::sprite_vtable);
	return civ3::call_method(c, civ3_sprite_release, player.sprite().addr);
}

// The animation's base's destructor (0x00403700), which animation_destruct
// and the base's deleting destructor (0x004036e0) end with: its vtable and
// its list's (at 0x44), the list's array at 0x48 freed, then its
// summary's at 4 (a tail jump).
CIV3_THISCALL(animation_base_destruct, 0) {
	const uint32_t self = c.ecx;
	wr(c, self, g::animation_base_vtable);
	wr(c, self + 0x44, g::animation_list_vtable);
	if (const uint32_t array = rc::rd32(c.mem, self + 0x48))
		civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(array));
	wr(c, self + 0x48, 0);
	return civ3::call_method(c, civ3_animation_summary_destruct, self + 4);
}

// The summary's destructor (0x00403c60) and the animations' info's base's
// (0x00403d00): their vtables.
CIV3_THISCALL(animation_summary_destruct, 0) {
	wr(c, c.ecx, g::animation_summary_vtable);
	return c.eax;
}
CIV3_THISCALL(animation_info_base_destruct, 0) {
	wr(c, c.ecx, g::animation_info_base_vtable);
	return c.eax;
}

// An animation's info's destructor (0x00405c70): its vtable, its block at
// 0x4 freed, then its base's.
CIV3_THISCALL(animation_info_destruct, 0) {
	const uint32_t self = c.ecx;
	wr(c, self, g::animation_info_vtable);
	if (const uint32_t held = rc::rd32(c.mem, self + 4)) civ3::direct_at<civ3::crt::operator_delete>(c, 0x14, civ3::gaddr<void>(held));
	return civ3::method_at(c, 0x14, civ3_animation_info_base_destruct, self);
}

// A tile's effect's destructor (0x004efb60): its animation's at 0xc, a tail
// call.
CIV3_THISCALL(tile_effect_destruct, 0) { return civ3::method_at(c, 0, civ3_animation_destruct, c.ecx + 0xc); }
