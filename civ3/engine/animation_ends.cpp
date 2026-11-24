// The making and the ends of the animations and their parts
// (civ3/include/civ3/engine/animation.h): the animation's, the FLC player's,
// the animation's base's, its summary's (C3X's AnimationSummary, at 4), its
// lists', and the base of the animations' info (C3X's Animation_Info, whose
// destructor, 0x00405c70, frees its data and ends with it).
#include "civ3/engine/native/animation_ends.h"
#include "civ3/engine/native/audio.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/crt/runtime.h"
#include "civ3/engine/animation.h"
#include "civ3/engine/flc.h"
#include "civ3/guest/override.h"

#include <bit>

namespace {

// A scalar deleting destructor's end: the object freed where `flags` asks;
// `self`.
uint32_t delete_if(rc::Cpu& c, uint32_t self, uint32_t flags) {
	if (flags & 1) civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(self));
	return self;
}

// An FLC player's end as the animation's destructor inlines
// flc_player_destruct: its vtable, its release, then its sprite's.
void end_player(rc::Cpu& c, civ3::FlcPlayer player) {
	player.vtable() = CIV3_VTABLE(flc_player_vtable);
	civ3::direct<civ3::engine::flc_player_release>(c, player);
	player.sprite().vtable() = CIV3_VTABLE(sprite_vtable);
	civ3::direct<civ3::engine::sprite_release>(c, player.sprite());
}

// The animation's random wait to its next idle fidget, of 90 to 189.9
// seconds: (rand() % 1000) * 0.1f + 90.0f, stored as a float.
float idle_wait(int32_t r) {
	return static_cast<float>(static_cast<double>(r % 1000) * static_cast<double>(0.1f) + 90.0);
}
} // namespace

// The animation's constructor (0x00402270): its base, its two FLC players,
// its vtable and its state, and its idle wait drawn from rand (the C
// runtime's, as the step's later waits are).
civ3::Animation civ3::engine::animation_construct(rc::Cpu& c, const civ3::Animation a) {
	civ3::direct<civ3::engine::animation_base_construct>(c, a);
	civ3::direct<civ3::engine::flc_player_construct>(c, a.player());
	civ3::direct<civ3::engine::flc_player_construct>(c, a.player2());
	a.vtable() = CIV3_VTABLE(animation_vtable).addr;
	for (uint32_t k = 0; k < 19; ++k) a.sounds()[k] = 0;
	a.info() = nullptr;
	a.frame_time() = 0.0f;
	a.move_x() = 0.0f;
	a.move_y() = 0.0f;
	const int32_t r = static_cast<int32_t>(civ3::direct<civ3::crt::rand>(c));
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
	a.idle_countdown() = idle_wait(r);
	return a;
}
CIV3_ADAPTER(animation_construct, civ3::engine::animation_construct);

// Its destructor (0x004023a0): its vtable, each kind's sound taken out of the
// sound mixer and deleted (its slot 0), its FLC players ended, then its base.
void civ3::engine::animation_destruct(rc::Cpu& c, Animation animation) {
	animation.vtable() = CIV3_VTABLE(animation_vtable).addr;
	const SoundDevice mixer = the_sound_wave_manager(c);
	for (uint32_t kind = 0; kind < animation.sounds().count; ++kind) {
		const SoundProxy sound(c, animation.sounds()[kind]);
		if (!sound) continue;
		direct<sound_mixer_remove>(c, mixer.addr, sound);
		if (const SoundProxy held{c, animation.sounds()[kind]}) held.delete_sound(c, 1);
		animation.sounds()[kind] = 0;
	}
	end_player(c, animation.player2());
	end_player(c, animation.player());
	direct<animation_base_destruct>(c, animation);
}
CIV3_ADAPTER(animation_destruct, civ3::engine::animation_destruct);

// The scalar deleting destructors (slot 0 of their vtables): the
// animation's, the FLC player's, the animation's base's and the animations'
// info's, each its destructor, then the block freed where the flags ask.
civ3::Animation civ3::engine::animation_delete(rc::Cpu& c, Animation self, uint32_t flags) {
	direct<animation_destruct>(c, self);
	delete_if(c, self.addr, flags);
	return self;
}
CIV3_ADAPTER(animation_delete, civ3::engine::animation_delete);
civ3::FlcPlayer civ3::engine::flc_player_delete(rc::Cpu& c, FlcPlayer self, uint32_t flags) {
	direct<flc_player_destruct>(c, self);
	delete_if(c, self.addr, flags);
	return self;
}
CIV3_ADAPTER(flc_player_delete, civ3::engine::flc_player_delete);
civ3::Animation civ3::engine::animation_base_delete(rc::Cpu& c, Animation self, uint32_t flags) {
	direct<animation_base_destruct>(c, self);
	delete_if(c, self.addr, flags);
	return self;
}
CIV3_ADAPTER(animation_base_delete, civ3::engine::animation_base_delete);
civ3::AnimationInfo civ3::engine::animation_info_delete(rc::Cpu& c, AnimationInfo self, uint32_t flags) {
	direct<animation_info_destruct>(c, self);
	delete_if(c, self.addr, flags);
	return self;
}
CIV3_ADAPTER(animation_info_delete, civ3::engine::animation_info_delete);

// The summary's and the animations' info's base's deleting destructors
// (their destructors inlined: the vtable) and the animation's lists' (the
// animation's own at 0x44, the units' art's palettes and sheets): the
// vtable, the array freed, then the block where the flags ask.
civ3::AnimationSummary civ3::engine::animation_summary_delete(rc::Cpu& c, AnimationSummary self, uint32_t flags) {
	self.vtable() = CIV3_VTABLE(animation_summary_vtable);
	delete_if(c, self.addr, flags);
	return self;
}
CIV3_ADAPTER(animation_summary_delete, civ3::engine::animation_summary_delete);
civ3::AnimationInfo civ3::engine::animation_info_base_delete(rc::Cpu& c, AnimationInfo self, uint32_t flags) {
	self.vtable() = CIV3_VTABLE(animation_info_base_vtable).addr;
	delete_if(c, self.addr, flags);
	return self;
}
CIV3_ADAPTER(animation_info_base_delete, civ3::engine::animation_info_base_delete);
namespace {
uint32_t delete_list(rc::Cpu& c, uint32_t self, civ3::Vtable vtable, uint32_t flags) {
	const civ3::DwordList list(c, self);
	list.vtable() = vtable.addr;
	if (const uint32_t array = list.array().get()) civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(array));
	list.array() = nullptr;
	return delete_if(c, self, flags);
}
} // namespace
uint32_t civ3::engine::animation_list_delete(rc::Cpu& c, const uint32_t self, const uint32_t flags) { return delete_list(c, self, CIV3_VTABLE(animation_list_vtable), flags); }
CIV3_ADAPTER(animation_list_delete, civ3::engine::animation_list_delete);
uint32_t civ3::engine::unit_art_palettes_delete(rc::Cpu& c, const uint32_t self, const uint32_t flags) { return delete_list(c, self, CIV3_VTABLE(unit_art_palettes_vtable), flags); }
CIV3_ADAPTER(unit_art_palettes_delete, civ3::engine::unit_art_palettes_delete);
uint32_t civ3::engine::unit_art_sheets_delete(rc::Cpu& c, const uint32_t self, const uint32_t flags) { return delete_list(c, self, CIV3_VTABLE(unit_art_sheets_vtable), flags); }
CIV3_ADAPTER(unit_art_sheets_delete, civ3::engine::unit_art_sheets_delete);

// The animation's base's constructor (0x004036a0): its summary at 4, its
// list empty, its vtable and its state.
civ3::Animation civ3::engine::animation_base_construct(rc::Cpu& c, const civ3::Animation a) {
	direct<animation_summary_construct>(c, a.summary());
	a.list_vtable() = CIV3_VTABLE(animation_list_vtable).addr;
	a.list_array() = nullptr;
	a.list_capacity() = 0;
	a.list_count() = 0;
	a.base_unknown_38() = 0;
	a.base_unknown_3c() = 0;
	a.vtable() = CIV3_VTABLE(animation_base_vtable).addr;
	a.base_unknown_34() = -1;
	a.base_unknown_40() = 1;
	return a;
}
CIV3_ADAPTER(animation_base_construct, civ3::engine::animation_base_construct);

// The summary's constructor (0x00403c00): facing 3, the idle kind in
// direction 3, nothing queued, at 0, and its 0x2c 0.5.
civ3::AnimationSummary civ3::engine::animation_summary_construct(rc::Cpu&, AnimationSummary summary) {
	summary.vtable() = CIV3_VTABLE(animation_summary_vtable);
	summary.x() = 0;
	summary.y() = 0;
	summary.kind() = Animation::idle;
	summary.playing_direction() = 3;
	summary.to_x() = 0;
	summary.to_y() = 0;
	summary.tile_x() = 0;
	summary.tile_y() = 0;
	summary.queued_kind() = 0;
	summary.direction() = 3;
	summary.unknown_2c() = 0.5f;
	return summary;
}
CIV3_ADAPTER(animation_summary_construct, civ3::engine::animation_summary_construct);

civ3::AnimationInfo civ3::engine::animation_info_base_construct(rc::Cpu&, AnimationInfo info) {
	info.vtable() = CIV3_VTABLE(animation_info_base_vtable).addr;
	return info;
}
CIV3_ADAPTER(animation_info_base_construct, civ3::engine::animation_info_base_construct);

// The FLC player's destructor (0x004034e0): its vtable, its release, then
// its sprite (the sprite's vtable and release).
void civ3::engine::flc_player_destruct(rc::Cpu& c, FlcPlayer player) { end_player(c, player); }
CIV3_ADAPTER(flc_player_destruct, civ3::engine::flc_player_destruct);

// The animation's base's destructor (0x00403700), which animation_destruct
// and the base's deleting destructor (0x004036e0) end with: its vtable and
// its list's (at 0x44), the list's array at 0x48 freed, then its
// summary's at 4 (a tail jump).
void civ3::engine::animation_base_destruct(rc::Cpu& c, Animation animation) {
	animation.vtable() = CIV3_VTABLE(animation_base_vtable).addr;
	animation.list_vtable() = CIV3_VTABLE(animation_list_vtable).addr;
	if (const uint32_t array = animation.list_array().get()) direct<crt::operator_delete>(c, gaddr<void>(array));
	animation.list_array() = nullptr;
	direct<animation_summary_destruct>(c, animation.summary());
}
CIV3_ADAPTER(animation_base_destruct, civ3::engine::animation_base_destruct);

void civ3::engine::animation_summary_destruct(rc::Cpu&, AnimationSummary summary) {
	summary.vtable() = CIV3_VTABLE(animation_summary_vtable);
}
CIV3_ADAPTER(animation_summary_destruct, civ3::engine::animation_summary_destruct);

void civ3::engine::animation_info_base_destruct(rc::Cpu&, AnimationInfo info) {
	info.vtable() = CIV3_VTABLE(animation_info_base_vtable).addr;
}
CIV3_ADAPTER(animation_info_base_destruct, civ3::engine::animation_info_base_destruct);

// An animation's info's destructor (0x00405c70) frees the INI path before
// returning to the base type.
void civ3::engine::animation_info_destruct(rc::Cpu& c, AnimationInfo info) {
	info.vtable() = CIV3_VTABLE(animation_info_vtable).addr;
	if (const uint32_t path = info.path().get()) direct_at<crt::operator_delete>(c, 0x14, gaddr<void>(path));
	direct_at<animation_info_base_destruct>(c, 0x14, info);
}
CIV3_ADAPTER(animation_info_destruct, civ3::engine::animation_info_destruct);

// The tile effect's destructor (0x004efb60) jumps to its animation's.
uint32_t civ3::engine::tile_effect_destruct(rc::Cpu& c, TileEffect effect) {
	direct<animation_destruct>(c, effect.animation());
	return previous_result(c);
}
CIV3_ADAPTER(tile_effect_destruct, civ3::engine::tile_effect_destruct);
