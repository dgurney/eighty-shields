// The animations' small methods (civ3/include/civ3/engine/animation.h), and
// those of a unit type's art that they ask.

#include "civ3/engine/native/animation.h"
#include "civ3/engine/native/audio.h"
#include "civ3/engine/unit_art.h"
#include "civ3/engine/pcx.h"
#include "civ3/guest/frame.h"

#include <bit>
#include "civ3/engine/native/sprites.h"
#include "civ3/guest/override.h"

namespace {
namespace source_literals {

CIV3_STRING(str_animation_disorder, "Art\\Animations\\Disorder\\Disorder.ini");
CIV3_STRING(str_animation_eruption, "Art\\Animations\\Eruption\\Eruption.ini");
CIV3_STRING(str_animation_fireworks, "Art\\Animations\\Fireworks\\Fireworks.ini");
CIV3_STRING(str_animation_hit, "Art\\Animations\\Trajectory\\Hit.ini");
CIV3_STRING(str_animation_hit2, "Art\\Animations\\Trajectory\\Hit2.ini");
CIV3_STRING(str_animation_hit3, "Art\\Animations\\Trajectory\\Hit3.ini");
CIV3_STRING(str_animation_hit5, "Art\\Animations\\Trajectory\\Hit5.ini");
CIV3_STRING(str_animation_miss, "Art\\Animations\\Trajectory\\Miss.ini");
CIV3_STRING(str_animation_plague, "Art\\Animations\\Plague\\Plague.ini");
CIV3_STRING(str_animation_smolder, "Art\\Animations\\Smolder\\Smolder.ini");
CIV3_STRING(str_animation_water_miss, "Art\\Animations\\Trajectory\\water Miss.ini");

} // namespace source_literals
} // namespace

#include "civ3/crt/runtime.h"
#include "civ3/engine/animation.h"
#include "civ3/engine/flc.h"
#include "civ3/game/player.h"
#include "civ3/guest/override.h"

namespace civ3::animations {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

} // namespace

void set_target(Animation self, int32_t x, int32_t y) {
	self.to_x() = static_cast<int32_t>(u32(x) + 0x40);
	self.to_y() = static_cast<int32_t>(u32(y) + 0x20);
}

int32_t art_frame_count(gaddr<UnitTypeArt> info, int32_t kind) {
	return static_cast<int32_t>(UnitTypeArt(info).frame_counts().array()[u32(kind)].get().integer());
}

uint32_t load_effect(UnitArt art, Animation animation, int32_t kind) {
	static const gaddr<const char> paths[] = {
		::source_literals::str_animation_disorder.ptr(),   ::source_literals::str_animation_fireworks.ptr(), ::source_literals::str_animation_hit.ptr(),
		::source_literals::str_animation_hit2.ptr(),       ::source_literals::str_animation_hit3.ptr(),      ::source_literals::str_animation_hit5.ptr(),
		::source_literals::str_animation_miss.ptr(),       ::source_literals::str_animation_water_miss.ptr(), ::source_literals::str_animation_smolder.ptr(),
		::source_literals::str_animation_eruption.ptr(),   ::source_literals::str_animation_plague.ptr(),
	};
	const uint32_t k = u32(kind) - 1;
	if (k >= std::size(paths)) return k;
	engine::unit_art_load_animation(art, paths[k], animation, 0, 0xffffffffu, 1, true);
	return 0u;
}

} // namespace civ3::animations

// The animation's small methods: where it is drawn (0x00403a50, as
// set_target, 64 and 32 more), where it goes made where it is (0x00403a90),
// its art given (0x00403000: its first player attached to the art's idle
// FLC, kind 1), and its owner's race set (0x00403030).
void civ3::engine::animation_set_position(civ3::Animation a, int32_t x, int32_t y) {
	a.x() = static_cast<int32_t>(static_cast<uint32_t>(x) + 0x40);
	a.y() = static_cast<int32_t>(static_cast<uint32_t>(y) + 0x20);
}
void civ3::engine::animation_hold_position(Animation animation) {
	animation.to_x() = animation.x();
	animation.to_y() = animation.y();
}
uint32_t civ3::engine::animation_set_info(Animation animation, UnitTypeArt info) {
	animation.unknown_e0() = 0;
	animation.info().set(info.ptr());
	flc_player_attach(animation.player(), *info.flcs().items<civ3::gaddr<civ3::Flc>>()[Animation::idle], 0);
	return 0;
}
void civ3::engine::animation_set_race(Animation animation, int32_t race) {
	animation.race() = race;
}
// ShowLaunch, ShowDrop and ShowAttackAnimOnce return the flag in AL.
// The original puts the art address in the rest of EAX, which the callers
// testing the flag do not read (the call sites of 0x004033f0–0x00403430).
uint32_t civ3::engine::animation_has_launch(Animation animation) {
	const UnitTypeArt art = animation.art();
	return static_cast<uint32_t>(art.show_launch() != 0);
}
uint32_t civ3::engine::animation_has_drop(Animation animation) {
	const UnitTypeArt art = animation.art();
	return static_cast<uint32_t>(art.show_drop() != 0);
}
uint32_t civ3::engine::animation_show_attack_once(Animation animation) {
	const UnitTypeArt art = animation.art();
	return static_cast<uint32_t>(art.show_attack_once() != 0);
}
// Whether a move has ended (0x00403c70, `this` its summary): where it is is
// where it goes, it faces as its kind plays and nothing is queued.
bool civ3::engine::animation_complete(AnimationSummary a) {
	return a.x() == a.to_x() && a.y() == a.to_y() && a.playing_direction() == a.direction() && a.queued_kind() == 0;
}
// A unit's art's methods of a kind (`this` the art): whether it has the
// kind's FLC (0x00405890, a bool in al over the upper bytes of the table's
// address, or 0 without a table), the seconds of a frame of the kind
// (0x004058c0, a float on the x87 stack), and the kind's FLC's frame's
// centre: half its trimmed width or height less half its width or height,
// each halved toward minus infinity, plus its origin, or 0 without an FLC
// (0x004058d0, 0x00405900).
uint32_t civ3::engine::unit_type_art_has(UnitTypeArt info, uint32_t kind) {
	return info.flcs().array() && info.flcs().items<gaddr<Flc>>()[kind] ? 1 : 0;
}
namespace civ3::animations {
double art_frame_length(UnitTypeArt info, int32_t kind) {
	return std::bit_cast<float>(info.frame_lengths().array()[static_cast<uint32_t>(kind)].get().integer());
}
} // namespace civ3::animations
namespace {
uint32_t centre(civ3::UnitTypeArt info, uint32_t animation_kind, bool vertical) {
	const civ3::Flc flc = *info.flcs().items<civ3::gaddr<civ3::Flc>>()[animation_kind];
	if (!flc) return 0;
	const civ3::Sprite sprite = flc.player().sprite();
	const int32_t trimmed = vertical ? sprite.trimmed_height().get() : sprite.trimmed_width().get();
	const int32_t whole = vertical ? sprite.height().get() : sprite.width().get();
	const int32_t origin = vertical ? sprite.origin_y().get() : sprite.origin_x().get();
	return static_cast<uint32_t>((trimmed >> 1) - (whole >> 1) + origin);
}
} // namespace
uint32_t civ3::engine::unit_type_art_centre_x(civ3::UnitTypeArt info, uint32_t animation_kind) { return centre(info, animation_kind, false); }
uint32_t civ3::engine::unit_type_art_centre_y(civ3::UnitTypeArt info, uint32_t animation_kind) { return centre(info, animation_kind, true); }
// Its kinds' sounds made from its art's sounds' paths (0x00402480): for each
// kind with a path, a sound made (an AMB's, sound_amb_construct) and loaded
// (its slot 0xc4), then, if it loaded, added to the sound mixer; where the
// art has the kind's FLC its position set to a frame's milliseconds of the
// FLC (the header's direction_ms / frames_per_direction, 0 without its data;
// a header of no frames divides by 0, as the original's `div`), else the
// sound taken out again and deleted. The kind's old sound, if any, is taken
// out and deleted, and the new one (or none) takes its place; a sound that
// did not load is deleted and the old one kept. The count of those set.
uint32_t civ3::engine::animation_load_sounds(Animation animation) {
	if (!animation.info().get()) return 0;
	const SoundDevice mixer = the_sound_wave_manager();
	uint32_t set = 0;
	for (uint32_t kind = 0; kind < 19; ++kind) {
		if (!animation.art().sound_paths()[kind]) continue;
		const gaddr<void> block = crt::operator_new(sizeof(SoundProxy::Layout));
		SoundProxy sound = SoundProxy(block.as<SoundProxy>());
		if (sound) sound = sound_amb_construct(sound);
		if (sound.open_amb_file(animation.art().sound_paths()[kind].get().as<const char>(), 1)) {
			sound.delete_sound(1);
			continue;
		}
		sound_mixer_add(mixer, 1, sound);
		const UnitTypeArt info = animation.art();
		if (static_cast<uint8_t>(unit_type_art_has(info, kind))) {
			const Flc flc = *info.flcs().items<civ3::gaddr<civ3::Flc>>()[kind];
			uint32_t position = 0;
			if (flc.data()) {
				const FlcHeader header = *flc.header();
				const uint32_t frames = header.frames_per_direction();
				if (!frames) divide_error("animation_load_sounds");
				position = header.direction_ms() / frames;
			}
			sound_set_stream_position(sound, position);
			++set;
		} else {
			sound_mixer_remove(mixer, sound);
			sound.delete_sound(1);
			sound = SoundProxy(0);
		}
		if (const SoundProxy old{animation.sounds()[kind]}) {
			sound_mixer_remove(mixer, old);
			if (const SoundProxy again{animation.sounds()[kind]}) again.delete_sound(1);
			animation.sounds()[kind] = 0;
		}
		animation.sounds()[kind] = sound;
	}
	return set;
}
// A move's end, a method of the animation's summary (its 0x4): the
// animation where the move goes, no kind queued, and its unknown_20 its
// direction.
void civ3::engine::animation_arrive(AnimationSummary a) {
	a.x() = a.to_x().get();
	a.y() = a.to_y().get();
	a.queued_kind() = 0;
	a.playing_direction() = a.direction().get();
}
// The animation's art's 19 sounds (0x138 on), each taken out of the sound
// mixer and deleted (its slot 0), and cleared.
void civ3::engine::animation_sounds_release(Animation animation) {
	const SoundDevice mixer = the_sound_wave_manager();
	for (uint32_t kind = 0; kind < animation.sounds().count; ++kind) {
		const SoundProxy sound(animation.sounds()[kind]);
		if (!sound) continue;
		sound_mixer_remove(mixer, sound);
		if (const SoundProxy held{animation.sounds()[kind]}) held.delete_sound(1);
		animation.sounds()[kind] = 0;
	}
}
// animation_player_palette(player): the palette of the animation's art for
// its kind (its info's 0x13c, its 0x78) given the player's colour scheme's
// first 0x40 entries (made first where it has none, its slot 0), through a
// buffer of RGB entries of the frame; returns that palette. A scheme's
// palette always has its jgl palette, which palette_construct (0x005fbfa0)
// gives it, so the buffer is always filled before it is used.
namespace {
CIV3_GLOBAL(player_palettes, player_palettes, civ3::gaddr<civ3::Palette>[32]);
}

civ3::Palette civ3::engine::animation_player_palette(Animation animation, int32_t player_id) {
	civ3::storage_t<uint8_t[0x300]> buffer_storage{};
	const Array<Field<uint8_t>, 0x300> buffer = civ3::local_view<uint8_t[0x300]>(buffer_storage);
	const int32_t scheme = player(player_id).colour();
	if (const JglPalette colours = drawing_palette(*player_palettes()[scheme]))
		colours.get_entries(buffer.ptr(), 0, 0x40);
	const auto art_palette = [&] {
		const Flc flc = *animation.art().flcs().items<civ3::gaddr<civ3::Flc>>()[animation.kind()];
		return *flc.own_palette();
	};
	const Palette palette = art_palette();
	if (!palette.jgl_palette()) palette.make_palette();
	drawing_palette(palette).set_entries(buffer.ptr().as<const uint8_t>(), 0, 0x40);
	return art_palette();
}
