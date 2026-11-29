#include "civ3/game/tile_effect.h"
#include "civ3/engine/state.h"
// The making and the ends of the animations and their parts
// (civ3/include/civ3/engine/animation.h): the animation's, the FLC player's,
// the animation's base's, its summary's (C3X's AnimationSummary, at 4), its
// lists', and the base of the animations' info (C3X's Animation_Info, whose
// destructor, 0x00405c70, frees its data and ends with it).
#include "civ3/engine/animation.h"
#include "civ3/engine/audio.h"
#include "civ3/engine/sprites.h"
#include "civ3/crt/runtime.h"
#include "civ3/engine/flc.h"
#include "civ3/guest/override.h"

#include <bit>

namespace {

// A scalar deleting destructor's end: the object freed where `flags` asks;
// `self`.
template <class V> V delete_if(V self, uint32_t flags) {
	if (flags & 1) civ3::crt::operator_delete(self.ptr());
	return self;
}

// An FLC player's end as the animation's destructor inlines
// flc_player_destruct: its vtable, its release, then its sprite's.
void end_player(civ3::FlcPlayer player) {
	player.vtable() = CIV3_VTABLE(flc_player_vtable);
	civ3::engine::flc_player_release(player);
	player.sprite().vtable() = CIV3_VTABLE(sprite_vtable);
	civ3::engine::sprite_release(player.sprite());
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
civ3::Animation civ3::engine::animation_construct(const civ3::Animation a) {
	civ3::engine::animation_base_construct(a);
	civ3::engine::flc_player_construct(a.player());
	civ3::engine::flc_player_construct(a.player2());
	a.vtable() = CIV3_VTABLE(animation_vtable);
	for (uint32_t k = 0; k < 19; ++k) a.sounds()[k] = 0;
	a.info() = nullptr;
	a.frame_time() = 0.0f;
	a.move_x() = 0.0f;
	a.move_y() = 0.0f;
	const int32_t r = static_cast<int32_t>(civ3::crt::rand());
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
// Its destructor (0x004023a0): its vtable, each kind's sound taken out of the
// sound mixer and deleted (its slot 0), its FLC players ended, then its base.
void civ3::engine::animation_destruct(Animation animation) {
	animation.vtable() = CIV3_VTABLE(animation_vtable);
	const SoundDevice mixer = the_sound_wave_manager();
	for (uint32_t kind = 0; kind < animation.sounds().count; ++kind) {
		const SoundProxy sound(animation.sounds()[kind]);
		if (!sound) continue;
		sound_mixer_remove(mixer, sound);
		if (const SoundProxy held{animation.sounds()[kind]}) held.delete_sound(1);
		animation.sounds()[kind] = 0;
	}
	end_player(animation.player2());
	end_player(animation.player());
	animation_base_destruct(animation);
}
// The scalar deleting destructors (slot 0 of their vtables): the
// animation's, the FLC player's, the animation's base's and the animations'
// info's, each its destructor, then the block freed where the flags ask.
civ3::Animation civ3::engine::animation_delete(Animation self, uint32_t flags) {
	animation_destruct(self);
	delete_if(self, flags);
	return self;
}
civ3::FlcPlayer civ3::engine::flc_player_delete(FlcPlayer self, uint32_t flags) {
	flc_player_destruct(self);
	delete_if(self, flags);
	return self;
}
civ3::Animation civ3::engine::animation_base_delete(Animation self, uint32_t flags) {
	animation_base_destruct(self);
	delete_if(self, flags);
	return self;
}
civ3::AnimationInfo civ3::engine::animation_info_delete(AnimationInfo self, uint32_t flags) {
	animation_info_destruct(self);
	delete_if(self, flags);
	return self;
}
// The summary's and the animations' info's base's deleting destructors
// (their destructors inlined: the vtable) and the animation's lists' (the
// animation's own at 0x44, the units' art's palettes and sheets): the
// vtable, the array freed, then the block where the flags ask.
civ3::AnimationSummary civ3::engine::animation_summary_delete(AnimationSummary self, uint32_t flags) {
	self.vtable() = CIV3_VTABLE(animation_summary_vtable);
	delete_if(self, flags);
	return self;
}
civ3::AnimationInfo civ3::engine::animation_info_base_delete(AnimationInfo self, uint32_t flags) {
	self.vtable() = CIV3_VTABLE(animation_info_base_vtable);
	delete_if(self, flags);
	return self;
}
namespace {
civ3::DwordList delete_list(civ3::DwordList self, civ3::Vtable vtable, uint32_t flags) {
	const civ3::DwordList list = self;
	list.vtable() = vtable;
	if (const civ3::gaddr<civ3::Word> array = list.array().get()) civ3::crt::operator_delete(array);
	list.array() = nullptr;
	return delete_if(self, flags);
}
} // namespace
civ3::DwordList civ3::engine::animation_list_delete(const civ3::DwordList self, const uint32_t flags) { return delete_list(self, CIV3_VTABLE(animation_list_vtable), flags); }
civ3::DwordList civ3::engine::unit_art_palettes_delete(const civ3::DwordList self, const uint32_t flags) { return delete_list(self, CIV3_VTABLE(unit_art_palettes_vtable), flags); }
civ3::DwordList civ3::engine::unit_art_sheets_delete(const civ3::DwordList self, const uint32_t flags) { return delete_list(self, CIV3_VTABLE(unit_art_sheets_vtable), flags); }
// The animation's base's constructor (0x004036a0): its summary at 4, its
// list empty, its vtable and its state.
civ3::Animation civ3::engine::animation_base_construct(const civ3::Animation a) {
	animation_summary_construct(a.summary());
	a.list_vtable() = CIV3_VTABLE(animation_list_vtable);
	a.list_array() = nullptr;
	a.list_capacity() = 0;
	a.list_count() = 0;
	a.base_unknown_38() = 0;
	a.base_unknown_3c() = 0;
	a.vtable() = CIV3_VTABLE(animation_base_vtable);
	a.base_unknown_34() = -1;
	a.base_unknown_40() = 1;
	return a;
}
// The summary's constructor (0x00403c00): facing 3, the idle kind in
// direction 3, nothing queued, at 0, and its 0x2c 0.5.
civ3::AnimationSummary civ3::engine::animation_summary_construct(AnimationSummary summary) {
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
civ3::AnimationInfo civ3::engine::animation_info_base_construct(AnimationInfo info) {
	info.vtable() = CIV3_VTABLE(animation_info_base_vtable);
	return info;
}
// The FLC player's destructor (0x004034e0): its vtable, its release, then
// its sprite (the sprite's vtable and release).
void civ3::engine::flc_player_destruct(FlcPlayer player) { end_player(player); }
// The animation's base's destructor (0x00403700), which animation_destruct
// and the base's deleting destructor (0x004036e0) end with: its vtable and
// its list's (at 0x44), the list's array at 0x48 freed, then its
// summary's at 4 (a tail jump).
void civ3::engine::animation_base_destruct(Animation animation) {
	animation.vtable() = CIV3_VTABLE(animation_base_vtable);
	animation.list_vtable() = CIV3_VTABLE(animation_list_vtable);
	if (const gaddr<uint32_t> array = animation.list_array().get()) crt::operator_delete(gaddr<void>(array));
	animation.list_array() = nullptr;
	animation_summary_destruct(animation.summary());
}
void civ3::engine::animation_summary_destruct(AnimationSummary summary) {
	summary.vtable() = CIV3_VTABLE(animation_summary_vtable);
}
void civ3::engine::animation_info_base_destruct(AnimationInfo info) {
	info.vtable() = CIV3_VTABLE(animation_info_base_vtable);
}
// An animation's info's destructor (0x00405c70) frees the INI path before
// returning to the base type.
void civ3::engine::animation_info_destruct(AnimationInfo info) {
	info.vtable() = CIV3_VTABLE(animation_info_vtable);
	if (const gaddr<int8_t> path = info.path().get()) crt::operator_delete(gaddr<void>(path));
	animation_info_base_destruct(info);
}
// The tile effect's destructor (0x004efb60) jumps to its animation's.
uint32_t civ3::engine::tile_effect_destruct(TileEffect effect) {
	animation_destruct(effect.animation());
	return 0u;
}
