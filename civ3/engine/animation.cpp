// The animations' small methods that a city's animation uses
// (civ3/include/civ3/engine/animation.h).

#include "civ3/engine/animation.h"
#include "civ3/game/player.h"
#include "civ3/override.h"

CIV3_RECOMPILED(unit_art_load_animation);
CIV3_HAND_WRITTEN(sound_mixer_remove);

namespace civ3::animations {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

} // namespace

void set_target(rc::Cpu&, Animation self, int32_t x, int32_t y) {
	self.to_x() = static_cast<int32_t>(u32(x) + 0x40);
	self.to_y() = static_cast<int32_t>(u32(y) + 0x20);
}

int32_t info_frame_count(rc::Cpu& c, uint32_t info, int32_t kind) {
	return static_cast<int32_t>(rc::rd32(c.mem, rc::rd32(c.mem, info + 0x1e8) + u32(kind) * 4));
}

uint32_t load_effect(rc::Cpu& c, uint32_t art, Animation animation, int32_t kind) {
	static constexpr uint32_t paths[] = {
		globals::str_animation_disorder,   globals::str_animation_fireworks, globals::str_animation_hit,
		globals::str_animation_hit2,       globals::str_animation_hit3,      globals::str_animation_hit5,
		globals::str_animation_miss,       globals::str_animation_water_miss, globals::str_animation_smolder,
		globals::str_animation_eruption,   globals::str_animation_plague,
	};
	const uint32_t k = u32(kind) - 1;
	if (k >= std::size(paths)) return k;
	return call_method(c, civ3_unit_art_load_animation, art, {paths[k], animation.addr, 0, 0xffffffffu, 1, 1});
}

} // namespace civ3::animations

CIV3_ADAPTER(animation_set_target, civ3::animations::set_target);
CIV3_ADAPTER(animation_info_frame_count, civ3::animations::info_frame_count);
CIV3_ADAPTER(effect_animation_load, civ3::animations::load_effect);

// A move's end, a method of the animation's summary (its 0x4): the
// animation where the move goes, no kind queued, and its unknown_20 its
// direction.
CIV3_THISCALL(animation_arrive, 0) {
	const civ3::Animation a(c, c.ecx - offsetof(civ3::Animation::Layout, summary_vtable));
	a.x() = a.to_x().get();
	a.y() = a.to_y().get();
	a.queued_kind() = 0;
	a.unknown_20() = a.direction().get();
	return static_cast<uint32_t>(a.direction().get());
}

// The animation's art's 19 sounds (0x138 on), each taken out of the sound
// mixer and deleted (its slot 0), and cleared.
CIV3_THISCALL(animation_sounds_release, 0) {
	const uint32_t self = c.ecx;
	for (uint32_t k = 0; k < 0x13; ++k) {
		const uint32_t at = self + 0x138 + 4 * k;
		if (!rc::rd32(c.mem, at)) continue;
		civ3::method_at(c, 8, civ3_sound_mixer_remove, civ3::globals::sound_wave_manager, {rc::rd32(c.mem, at)});
		if (const uint32_t sound = rc::rd32(c.mem, at)) civ3::virtual_at(c, 8, sound, 0, {1});
		rc::wr32(c.mem, at, 0);
	}
	return c.eax;
}

// animation_player_palette(player): the palette of the animation's art for
// its kind (its info's 0x13c, its 0x78) given the player's colour scheme's
// first 0x40 entries (made first where it has none, its slot 0), through a
// buffer of RGB entries of the frame; returns that palette. A scheme's
// palette always has its jgl palette, which palette_construct (0x005fbfa0)
// gives it, so the buffer is always filled before it is used.
CIV3_THISCALL(animation_player_palette, 1) {
	constexpr uint32_t depth = 0x308;
	const civ3::Animation self(c, c.ecx);
	const uint32_t buffer = c.esp - 0x300;
	const int32_t scheme = civ3::player(c, A(0)).colour();
	const uint32_t entry = rc::rd32(c.mem, civ3::globals::player_palettes + 4 * static_cast<uint32_t>(scheme));
	if (const uint32_t jgl_palette = rc::rd32(c.mem, entry + 4)) civ3::virtual_at(c, depth, jgl_palette, 0x10, {buffer, 0, 0x40});
	const auto art = [&] {
		const uint32_t table = rc::rd32(c.mem, self.info().get() + 0x13c);
		return rc::rd32(c.mem, rc::rd32(c.mem, table + 4 * static_cast<uint32_t>(self.kind().get())) + 0x78);
	};
	const uint32_t palette = art();
	if (!rc::rd32(c.mem, palette + 4)) civ3::virtual_at(c, depth, palette, 0);
	civ3::virtual_at(c, depth, rc::rd32(c.mem, palette + 4), 0x14, {buffer, 0, 0x40});
	return art();
}
