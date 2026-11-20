// The making and the ends of the animations and their parts
// (civ3/include/civ3/engine/animation.h): the animation's, the FLC player's,
// the animation's base's, its summary's (C3X's AnimationSummary, at 4), its
// lists', and the base of the animations' info (C3X's Animation_Info, whose
// destructor, 0x00405c70, frees its data and ends with it).
#include "civ3/crt/runtime.h"
#include "civ3/engine/animation.h"
#include "civ3/engine/flc.h"
#include "civ3/override.h"

#include <bit>

CIV3_HAND_WRITTEN(flc_player_construct);
CIV3_HAND_WRITTEN(flc_player_release);
CIV3_HAND_WRITTEN(sprite_release);
CIV3_HAND_WRITTEN(sound_mixer_remove);
CIV3_HAND_WRITTEN(rand);
CIV3_HAND_WRITTEN(animation_summary_construct);
CIV3_HAND_WRITTEN(animation_summary_destruct);
CIV3_HAND_WRITTEN(animation_base_construct);
CIV3_HAND_WRITTEN(animation_base_destruct);
CIV3_HAND_WRITTEN(animation_destruct);
CIV3_HAND_WRITTEN(flc_player_destruct);
CIV3_HAND_WRITTEN(animation_info_base_destruct);
CIV3_HAND_WRITTEN(animation_info_destruct);

namespace {
namespace g = civ3::globals;
void wr(rc::Cpu& c, uint32_t at, uint32_t v) { rc::wr32(c.mem, at, v); }

// A scalar deleting destructor's end: the object freed where `flags` asks;
// `self`.
uint32_t delete_if(rc::Cpu& c, uint32_t self, uint32_t flags) {
	if (flags & 1) civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(self));
	return self;
}

// An FLC player's end as the animation's destructor inlines
// flc_player_destruct: its vtable, its release, then its sprite's.
void end_player(rc::Cpu& c, uint32_t at) {
	const civ3::FlcPlayer player(c, at);
	player.vtable() = g::flc_player_vtable;
	civ3::call_method(c, civ3_flc_player_release, player.addr);
	wr(c, player.sprite().addr, g::sprite_vtable);
	civ3::call_method(c, civ3_sprite_release, player.sprite().addr);
}

// The animation's random wait to its next idle fidget, of 90 to 189.9
// seconds: (rand() % 1000) * 0.1f + 90.0f on the x87, stored as a float.
float idle_wait(rc::Cpu& c, int32_t r) {
	const double tenth = rc::fop(c, static_cast<double>(r % 1000), static_cast<double>(0.1f), '*');
	return static_cast<float>(rc::fop(c, tenth, 90.0, '+'));
}
} // namespace

// The animation's constructor (0x00402270): its base, its two FLC players,
// its vtable and its state, and its idle wait drawn from rand (the C
// runtime's, as the step's later waits are).
CIV3_THISCALL(animation_construct, 0) {
	const civ3::Animation a(c, c.ecx);
	civ3::call_method(c, civ3_animation_base_construct, a.addr);
	civ3::call_method(c, civ3_flc_player_construct, a.addr + civ3::Animation::flc_at);
	civ3::call_method(c, civ3_flc_player_construct, a.addr + civ3::Animation::flc2_at);
	a.vtable() = g::animation_vtable;
	for (uint32_t k = 0; k < 19; ++k) a.sounds()[k] = 0;
	a.info() = nullptr;
	a.frame_time() = 0.0f;
	a.move_x() = 0.0f;
	a.move_y() = 0.0f;
	const int32_t r = static_cast<int32_t>(civ3::call(c, civ3_rand));
	a.frame() = 0;
	a.speed() = 1.0f;
	a.sound_id() = -1;
	a.rest_kind() = 2;
	a.unknown_124() = 0;
	a.unknown_12c() = 0;
	a.object() = nullptr;
	a.holds_last_frame() = 0;
	a.holds_art() = 0;
	a.unknown_184() = 1;
	a.moving() = 0;
	a.unknown_186() = 0;
	a.restarted() = 0;
	a.started() = 1;
	a.idle_countdown() = idle_wait(c, r);
	return a.addr;
}

// Its destructor (0x004023a0): its vtable, each kind's sound taken out of the
// sound mixer and deleted (its slot 0), its FLC players ended, then its base.
CIV3_THISCALL(animation_destruct, 0) {
	const civ3::Animation a(c, c.ecx);
	a.vtable() = g::animation_vtable;
	for (uint32_t k = 0; k < 19; ++k) {
		if (!a.sounds()[k]) continue;
		civ3::call_method(c, civ3_sound_mixer_remove, g::sound_wave_manager, {a.sounds()[k]});
		if (const uint32_t sound = a.sounds()[k]) civ3::call_virtual(c, sound, 0, {1});
		a.sounds()[k] = 0;
	}
	end_player(c, a.addr + civ3::Animation::flc2_at);
	end_player(c, a.addr + civ3::Animation::flc_at);
	return civ3::call_method(c, civ3_animation_base_destruct, a.addr);
}

// The scalar deleting destructors (slot 0 of their vtables): the
// animation's, the FLC player's, the animation's base's and the animations'
// info's, each its destructor, then the block freed where the flags ask.
CIV3_THISCALL(animation_delete, 1) {
	const uint32_t self = c.ecx;
	civ3::call_method(c, civ3_animation_destruct, self);
	return delete_if(c, self, A(0));
}
CIV3_THISCALL(flc_player_delete, 1) {
	const uint32_t self = c.ecx;
	civ3::call_method(c, civ3_flc_player_destruct, self);
	return delete_if(c, self, A(0));
}
CIV3_THISCALL(animation_base_delete, 1) {
	const uint32_t self = c.ecx;
	civ3::call_method(c, civ3_animation_base_destruct, self);
	return delete_if(c, self, A(0));
}
CIV3_THISCALL(animation_info_delete, 1) {
	const uint32_t self = c.ecx;
	civ3::call_method(c, civ3_animation_info_destruct, self);
	return delete_if(c, self, A(0));
}

// The summary's and the animations' info's base's deleting destructors
// (their destructors inlined: the vtable) and the animation's lists' (the
// animation's own at 0x44, the units' art's palettes and sheets): the
// vtable, the array freed, then the block where the flags ask.
CIV3_THISCALL(animation_summary_delete, 1) {
	wr(c, c.ecx, g::animation_summary_vtable);
	return delete_if(c, c.ecx, A(0));
}
CIV3_THISCALL(animation_info_base_delete, 1) {
	wr(c, c.ecx, g::animation_info_base_vtable);
	return delete_if(c, c.ecx, A(0));
}
namespace {
uint32_t delete_list(rc::Cpu& c, uint32_t self, uint32_t vtable, uint32_t flags) {
	const civ3::DwordList list(c, self);
	list.vtable() = vtable;
	if (const uint32_t array = list.array().get()) civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(array));
	list.array() = nullptr;
	return delete_if(c, self, flags);
}
} // namespace
CIV3_THISCALL(animation_list_delete, 1) { return delete_list(c, c.ecx, g::animation_list_vtable, A(0)); }
CIV3_THISCALL(unit_art_palettes_delete, 1) { return delete_list(c, c.ecx, g::unit_art_palettes_vtable, A(0)); }
CIV3_THISCALL(unit_art_sheets_delete, 1) { return delete_list(c, c.ecx, g::unit_art_sheets_vtable, A(0)); }

// The animation's base's constructor (0x004036a0): its summary at 4, its
// list empty, its vtable and its state.
CIV3_THISCALL(animation_base_construct, 0) {
	const civ3::Animation a(c, c.ecx);
	civ3::call_method(c, civ3_animation_summary_construct, a.addr + civ3::Animation::summary_at);
	a.list_vtable() = g::animation_list_vtable;
	a.list_array() = nullptr;
	a.list_capacity() = 0;
	a.list_count() = 0;
	a.base_unknown_38() = 0;
	a.base_unknown_3c() = 0;
	a.vtable() = g::animation_base_vtable;
	a.base_unknown_34() = -1;
	a.base_unknown_40() = 1;
	return a.addr;
}

// The summary's constructor (0x00403c00, `this` the animation's 4): facing
// 3, the idle kind in direction 3, nothing queued, at 0, and its 0x2c 0.5.
// It leaves ecx 0 and edx 3.
CIV3_THISCALL(animation_summary_construct, 0) {
	const civ3::Animation a(c, c.ecx - civ3::Animation::summary_at);
	a.summary_vtable() = g::animation_summary_vtable;
	a.x() = 0;
	a.y() = 0;
	a.kind() = 1;
	a.unknown_20() = 3;
	a.to_x() = 0;
	a.to_y() = 0;
	a.tile_x() = 0;
	a.tile_y() = 0;
	a.queued_kind() = 0;
	a.direction() = 3;
	a.summary_unknown_2c() = 0.5f;
	const uint32_t self = c.ecx;
	c.ecx = 0;
	c.edx = 3;
	return self;
}

// The animations' info's base's constructor (0x00403cd0): its vtable.
CIV3_THISCALL(animation_info_base_construct, 0) {
	wr(c, c.ecx, g::animation_info_base_vtable);
	return c.ecx;
}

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
	const civ3::Animation a(c, self);
	wr(c, self, g::animation_base_vtable);
	a.list_vtable() = g::animation_list_vtable;
	if (const uint32_t array = a.list_array().get()) civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(array));
	a.list_array() = nullptr;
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
	if (const uint32_t held = civ3::AnimationInfo(c, self).path().get())
		civ3::direct_at<civ3::crt::operator_delete>(c, 0x14, civ3::gaddr<void>(held));
	return civ3::method_at(c, 0x14, civ3_animation_info_base_destruct, self);
}

// A tile's effect's destructor (0x004efb60): its animation's at 0xc, a tail
// call.
CIV3_THISCALL(tile_effect_destruct, 0) { return civ3::method_at(c, 0, civ3_animation_destruct, c.ecx + 0xc); }
