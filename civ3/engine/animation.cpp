// The animations' small methods (civ3/include/civ3/engine/animation.h), and
// those of a unit type's art that they ask.

#include "civ3/crt/runtime.h"
#include "civ3/engine/animation.h"
#include "civ3/engine/flc.h"
#include "civ3/game/player.h"
#include "civ3/guest/override.h"

CIV3_HAND_WRITTEN(unit_art_load_animation);
CIV3_HAND_WRITTEN(sound_mixer_remove);

namespace civ3::animations {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

} // namespace

void set_target(rc::Cpu&, Animation self, int32_t x, int32_t y) {
	self.to_x() = static_cast<int32_t>(u32(x) + 0x40);
	self.to_y() = static_cast<int32_t>(u32(y) + 0x20);
}

int32_t art_frame_count(rc::Cpu& c, uint32_t info, int32_t kind) {
	return static_cast<int32_t>(UnitTypeArt(c, info).frame_counts().array()[u32(kind)].get());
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

// The animation's small methods: where it is drawn (0x00403a50, as
// set_target, 64 and 32 more), where it goes made where it is (0x00403a90),
// its art given (0x00403000: its first player attached to the art's idle
// FLC, kind 1), and its owner's race set (0x00403030).
CIV3_THISCALL(animation_set_position, 2) {
	const civ3::Animation a(c, c.ecx);
	a.x() = static_cast<int32_t>(A(0) + 0x40);
	a.y() = static_cast<int32_t>(A(1) + 0x20);
	c.edx = A(1) + 0x20;
	return A(0) + 0x40;
}
CIV3_THISCALL(animation_hold_position, 0) {
	const civ3::Animation a(c, c.ecx);
	a.to_x() = a.x().get();
	a.to_y() = a.y().get();
	c.edx = static_cast<uint32_t>(a.y().get());
	return static_cast<uint32_t>(a.x().get());
}
CIV3_HAND_WRITTEN(flc_player_attach);
CIV3_THISCALL(animation_set_info, 1) {
	const civ3::Animation a(c, c.ecx);
	a.unknown_e0() = 0;
	a.info().set(A(0));
	const civ3::UnitTypeArt info(c, A(0));
	civ3::call_method(c, civ3_flc_player_attach, a.addr + civ3::Animation::flc_at, {info.flcs().array()[1].get(), 0});
	return 0;
}
CIV3_THISCALL(animation_set_race, 1) {
	civ3::Animation(c, c.ecx).race() = static_cast<int32_t>(A(0));
	return A(0);
}

// Whether its art shows a launch, a drop and an attack once (its INI's
// ShowLaunch, ShowDrop and ShowAttackAnimOnce): a bool in al, over the upper
// bytes of the art's address, with ecx the bool and edx the INI's value.
namespace {
uint32_t art_flag(rc::Cpu& c, uint32_t at) {
	const uint32_t info = civ3::Animation(c, c.ecx).info().get();
	const uint32_t value = rc::rd32(c.mem, info + at);
	c.ecx = value != 0;
	c.edx = value;
	return (info & ~0xffu) | c.ecx;
}
} // namespace
CIV3_THISCALL(animation_has_launch, 0) { return art_flag(c, offsetof(civ3::UnitTypeArtLayout, show_launch)); }
CIV3_THISCALL(animation_has_drop, 0) { return art_flag(c, offsetof(civ3::UnitTypeArtLayout, show_drop)); }
CIV3_THISCALL(animation_show_attack_once, 0) { return art_flag(c, offsetof(civ3::UnitTypeArtLayout, show_attack_once)); }

// Whether a move has ended (0x00403c70, `this` its summary): where it is is
// where it goes, it faces as its kind plays and nothing is queued.
CIV3_THISCALL(animation_complete, 0) {
	const civ3::Animation a(c, c.ecx - civ3::Animation::summary_at);
	if (a.x() != a.to_x()) {
		c.edx = static_cast<uint32_t>(a.to_x().get());
		return 0;
	}
	if (a.y() != a.to_y()) {
		c.edx = static_cast<uint32_t>(a.y().get());
		return 0;
	}
	c.edx = static_cast<uint32_t>(a.direction().get());
	if (a.unknown_20() != a.direction()) return 0;
	return a.queued_kind() == 0 ? 1 : 0;
}

// A unit's art's methods of a kind (`this` the art): whether it has the
// kind's FLC (0x00405890, a bool in al over the upper bytes of the table's
// address, or 0 without a table), the seconds of a frame of the kind
// (0x004058c0, a float on the x87 stack), and the kind's FLC's frame's
// centre: half its trimmed width or height less half its width or height,
// each halved toward minus infinity, plus its origin, or 0 without an FLC
// (0x004058d0, 0x00405900).
CIV3_THISCALL(unit_type_art_has, 1) {
	const civ3::UnitTypeArt info(c, c.ecx);
	const uint32_t table = info.flcs().array().get();
	if (!table) return 0;
	c.ecx = A(0);
	return (table & ~0xffu) | (rc::rd32(c.mem, table + 4 * A(0)) != 0 ? 1u : 0u);
}
namespace civ3::animations {
double art_frame_length(rc::Cpu& c, UnitTypeArt info, int32_t kind) {
	return static_cast<double>(civ3::load<float>(c.mem, info.frame_lengths().array().get() + 4 * static_cast<uint32_t>(kind)));
}
} // namespace civ3::animations
CIV3_ADAPTER(unit_type_art_frame_length, civ3::animations::art_frame_length);
namespace {
uint32_t centre(rc::Cpu& c, uint32_t axis) {
	const civ3::UnitTypeArt info(c, c.ecx);
	const uint32_t flc = info.flcs().array()[A(0)].get();
	c.ecx = flc;
	if (!flc) return 0;
	const civ3::Sprite sprite = civ3::Flc(c, flc).player().sprite();
	const int32_t trimmed = axis ? sprite.trimmed_height().get() : sprite.trimmed_width().get();
	const int32_t whole = axis ? sprite.height().get() : sprite.width().get();
	const int32_t origin = axis ? sprite.origin_y().get() : sprite.origin_x().get();
	c.edx = static_cast<uint32_t>(origin);
	return static_cast<uint32_t>((trimmed >> 1) - (whole >> 1) + origin);
}
} // namespace
CIV3_THISCALL(unit_type_art_centre_x, 1) { return centre(c, 0); }
CIV3_THISCALL(unit_type_art_centre_y, 1) { return centre(c, 1); }

// Its kinds' sounds made from its art's sounds' paths (0x00402480): for each
// kind with a path, a sound made (an AMB's, sound_amb_construct) and loaded
// (its slot 0xc4), then, if it loaded, added to the sound mixer; where the
// art has the kind's FLC its position set to a frame's milliseconds of the
// FLC (the header's direction_ms / frames_per_direction, 0 without its data;
// a header of no frames divides by 0, as the original's `div`), else the
// sound taken out again and deleted. The kind's old sound, if any, is taken
// out and deleted, and the new one (or none) takes its place; a sound that
// did not load is deleted and the old one kept. The count of those set.
CIV3_HAND_WRITTEN(sound_amb_construct);
CIV3_HAND_WRITTEN(sound_mixer_add);
CIV3_HAND_WRITTEN(sound_set_stream_position);
CIV3_HAND_WRITTEN(unit_type_art_has);
CIV3_THISCALL(animation_load_sounds, 0) {
	const civ3::Animation a(c, c.ecx);
	if (!a.info().get()) return 0;
	const auto art = [&] { return civ3::UnitTypeArt(c, a.info().get()); };
	uint32_t set = 0;
	for (uint32_t k = 0; k < 19; ++k) {
		const uint32_t path = art().sound_paths()[k].get();
		if (!path) continue;
		const uint32_t block = civ3::direct<civ3::crt::operator_new>(c, 0x60).addr;
		uint32_t sound = block ? civ3::call_method(c, civ3_sound_amb_construct, block) : 0;
		if (civ3::call_virtual(c, sound, 0xc4, {art().sound_paths()[k].get(), 1})) {
			civ3::call_virtual(c, sound, 0, {1});
			continue;
		}
		civ3::call_method(c, civ3_sound_mixer_add, civ3::globals::sound_wave_manager, {1, sound});
		if (static_cast<uint8_t>(civ3::call_method(c, civ3_unit_type_art_has, art().addr, {k}))) {
			const civ3::Flc flc(c, art().flcs().array()[k].get());
			uint32_t position = 0;
			if (flc.data().get()) {
				const civ3::FlcHeader header = *flc.header();
				const uint32_t frames = header.frames_per_direction();
				if (!frames) civ3::divide_error(c, "animation_load_sounds");
				position = header.direction_ms() / frames;
			}
			civ3::call_method(c, civ3_sound_set_stream_position, sound, {position});
			++set;
		} else {
			civ3::call_method(c, civ3_sound_mixer_remove, civ3::globals::sound_wave_manager, {sound});
			civ3::call_virtual(c, sound, 0, {1});
			sound = 0;
		}
		if (const uint32_t old = a.sounds()[k]) {
			civ3::call_method(c, civ3_sound_mixer_remove, civ3::globals::sound_wave_manager, {old});
			if (const uint32_t again = a.sounds()[k]) civ3::call_virtual(c, again, 0, {1});
			a.sounds()[k] = 0;
		}
		a.sounds()[k] = sound;
	}
	return set;
}

CIV3_ADAPTER(animation_set_target, civ3::animations::set_target);
CIV3_ADAPTER(unit_type_art_frame_count, civ3::animations::art_frame_count);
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
