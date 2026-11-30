// The animations' small methods (civ3/include/civ3/engine/animation.h), and
// those of a unit type's art that they ask.

#include "civ3/engine/animation.h"
#include "civ3/engine/state.h"
#include "civ3/engine/audio.h"
#include "civ3/engine/unit_art.h"
#include "civ3/engine/pcx.h"
#include "civ3/guest/global.h"

#include <bit>
#include "civ3/engine/sprites.h"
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
#include "civ3/engine/flc.h"
#include "civ3/game/player.h"
#include "civ3/game/state.h"

namespace civ3::animations {

} // namespace civ3::engine

void civ3::Animation::set_target(int32_t x, int32_t y) {
	Animation* self = this;
	self->to_x = static_cast<int32_t>(static_cast<uint32_t>(x) + 0x40);
	self->to_y = static_cast<int32_t>(static_cast<uint32_t>(y) + 0x20);
}

int32_t civ3::UnitTypeArt::frame_count(int32_t kind) {
	UnitTypeArt* info = this;
	return static_cast<int32_t>(static_cast<UnitTypeArt*>(info)->frame_counts.array[kind].integer());
}

uint32_t civ3::UnitArt::load_effect(Animation* animation, int32_t kind) {
	UnitArt* art = this;
	static const char* const paths[] = {
		::source_literals::str_animation_disorder.ptr(),   ::source_literals::str_animation_fireworks.ptr(), ::source_literals::str_animation_hit.ptr(),
		::source_literals::str_animation_hit2.ptr(),       ::source_literals::str_animation_hit3.ptr(),      ::source_literals::str_animation_hit5.ptr(),
		::source_literals::str_animation_miss.ptr(),       ::source_literals::str_animation_water_miss.ptr(), ::source_literals::str_animation_smolder.ptr(),
		::source_literals::str_animation_eruption.ptr(),   ::source_literals::str_animation_plague.ptr(),
	};
	const uint32_t k = static_cast<uint32_t>(kind) - 1;
	if (k >= std::size(paths)) return k;
	art->load_animation(paths[k], animation, 0, 0xffffffffu, 1, true);
	return 0u;
}

namespace civ3::engine {

} // namespace civ3::animations

// The animation's small methods: where it is drawn (0x00403a50, as
// set_target, 64 and 32 more), where it goes made where it is (0x00403a90),
// its art given (0x00403000: its first player attached to the art's idle
// FLC, kind 1), and its owner's race set (0x00403030).
void civ3::Animation::set_position(int32_t x, int32_t y) {
	Animation* a = this;
	a->x = static_cast<int32_t>(static_cast<uint32_t>(x) + 0x40);
	a->y = static_cast<int32_t>(static_cast<uint32_t>(y) + 0x20);
}
void civ3::Animation::hold_position() {
	Animation* animation = this;
	animation->to_x = animation->x;
	animation->to_y = animation->y;
}
uint32_t civ3::Animation::set_info(UnitTypeArt* info) {
	Animation* animation = this;
	animation->unknown_e0 = 0;
	animation->info = info;
	animation->player.FlcPlayer::attach(info->flcs.items<civ3::Flc*>()[Animation::idle], 0);
	return 0;
}
void civ3::Animation::set_race(int32_t race) {
	Animation* animation = this;
	animation->race = race;
}
// ShowLaunch, ShowDrop and ShowAttackAnimOnce return the flag in AL.
// The original puts the art address in the rest of EAX, which the callers
// testing the flag do not read (the call sites of 0x004033f0–0x00403430).
uint32_t civ3::Animation::has_launch() {
	Animation* animation = this;
	UnitTypeArt* art = animation->art();
	return static_cast<uint32_t>(art->show_launch != 0);
}
uint32_t civ3::Animation::has_drop() {
	Animation* animation = this;
	UnitTypeArt* art = animation->art();
	return static_cast<uint32_t>(art->show_drop != 0);
}
uint32_t civ3::Animation::show_attack_once() {
	Animation* animation = this;
	UnitTypeArt* art = animation->art();
	return static_cast<uint32_t>(art->show_attack_once != 0);
}
// Whether a move has ended (0x00403c70, `this` its summary): where it is is
// where it goes, it faces as its kind plays and nothing is queued.
bool civ3::AnimationSummary::complete() {
	AnimationSummary* a = this;
	return a->x == a->to_x && a->y == a->to_y && a->playing_direction == a->direction && a->queued_kind == 0;
}
// A unit's art's methods of a kind (`this` the art): whether it has the
// kind's FLC (0x00405890, a bool in al over the upper bytes of the table's
// address, or 0 without a table), the seconds of a frame of the kind
// (0x004058c0, a float on the x87 stack), and the kind's FLC's frame's
// centre: half its trimmed width or height less half its width or height,
// each halved toward minus infinity, plus its origin, or 0 without an FLC
// (0x004058d0, 0x00405900).
uint32_t civ3::UnitTypeArt::has(uint32_t kind) {
	UnitTypeArt* info = this;
	return info->flcs.array && info->flcs.items<Flc*>()[static_cast<int32_t>(kind)] ? 1 : 0;
}
namespace civ3::animations {
} // namespace civ3::engine

double civ3::UnitTypeArt::frame_length(int32_t kind) {
	UnitTypeArt* info = this;
	return std::bit_cast<float>(info->frame_lengths.array[kind].integer());
}

namespace civ3::engine {
} // namespace civ3::animations
namespace {
uint32_t centre(civ3::UnitTypeArt* info, uint32_t animation_kind, bool vertical) {
	civ3::Flc* flc = info->flcs.items<civ3::Flc*>()[static_cast<int32_t>(animation_kind)];
	if (!flc) return 0;
	civ3::Sprite* sprite = &flc->sprite;
	const int32_t trimmed = vertical ? sprite->trimmed_height : sprite->trimmed_width;
	const int32_t whole = vertical ? sprite->height : sprite->width;
	const int32_t origin = vertical ? sprite->origin_y : sprite->origin_x;
	return static_cast<uint32_t>((trimmed >> 1) - (whole >> 1) + origin);
}
} // namespace
uint32_t civ3::UnitTypeArt::centre_x(uint32_t animation_kind) {
	UnitTypeArt* info = this;
	return centre(info, animation_kind, false);
}
uint32_t civ3::UnitTypeArt::centre_y(uint32_t animation_kind) {
	UnitTypeArt* info = this;
	return centre(info, animation_kind, true);
}
// Its kinds' sounds made from its art's sounds' paths (0x00402480): for each
// kind with a path, a sound made (an AMB's, sound_amb_construct) and loaded
// (its slot 0xc4), then, if it loaded, added to the sound mixer; where the
// art has the kind's FLC its position set to a frame's milliseconds of the
// FLC (the header's direction_ms / frames_per_direction, 0 without its data;
// a header of no frames divides by 0, as the original's `div`), else the
// sound taken out again and deleted. The kind's old sound, if any, is taken
// out and deleted, and the new one (or none) takes its place; a sound that
// did not load is deleted and the old one kept. The count of those set.
uint32_t civ3::Animation::load_sounds() {
	Animation* animation = this;
	if (!animation->info) return 0;
	SoundDevice* mixer = &the_sound_wave_manager();
	uint32_t set = 0;
	for (uint32_t kind = 0; kind < 19; ++kind) {
		if (!animation->art()->sound_paths[kind]) continue;
		void* const block = crt::operator_new(sizeof(SoundProxy));
		SoundProxy* sound = static_cast<SoundProxy*>(block);
		if (sound) sound = engine::sound_amb_construct(sound);
		if (static_cast<civ3::SoundAmb*>(sound)->open_amb_file(reinterpret_cast<const char*>(animation->art()->sound_paths[kind]), 1)) {
			sound->delete_sound(1);
			continue;
		}
		mixer->mixer_add(1, sound);
		UnitTypeArt* info = animation->art();
		if (static_cast<uint8_t>(info->has(kind))) {
			Flc* flc = info->flcs.items<civ3::Flc*>()[kind];
			uint32_t position = 0;
			if (flc->data) {
				FlcHeader* header = flc->header;
				const uint32_t frames = header->frames_per_direction;
				if (!frames) divide_error("animation_load_sounds");
				position = header->direction_ms / frames;
			}
			sound->set_stream_position(position);
			++set;
		} else {
			mixer->mixer_remove(sound);
			sound->delete_sound(1);
			sound = nullptr;
		}
		if (SoundProxy* old{animation->sounds[kind]}) {
			mixer->mixer_remove(old);
			if (SoundProxy* again{animation->sounds[kind]}) again->delete_sound(1);
			animation->sounds[kind] = 0;
		}
		animation->sounds[kind] = sound;
	}
	return set;
}
// A move's end, a method of the animation's summary (its 0x4): the
// animation where the move goes, no kind queued, and its unknown_20 its
// direction.
void civ3::AnimationSummary::arrive() {
	AnimationSummary* a = this;
	a->x = a->to_x;
	a->y = a->to_y;
	a->queued_kind = 0;
	a->playing_direction = a->direction;
}
// The animation's art's 19 sounds (0x138 on), each taken out of the sound
// mixer and deleted (its slot 0), and cleared.
void civ3::Animation::sounds_release() {
	Animation* animation = this;
	SoundDevice* mixer = &the_sound_wave_manager();
	for (uint32_t kind = 0; kind < std::size(animation->sounds); ++kind) {
		SoundProxy* sound(animation->sounds[kind]);
		if (!sound) continue;
		mixer->mixer_remove(sound);
		if (SoundProxy* held{animation->sounds[kind]}) held->delete_sound(1);
		animation->sounds[kind] = 0;
	}
}
// animation_player_palette(player): the palette of the animation's art for
// its kind (its info's 0x13c, its 0x78) given the player's colour scheme's
// first 0x40 entries (made first where it has none, its slot 0), through a
// buffer of RGB entries of the frame; returns that palette. A scheme's
// palette always has its jgl palette, which palette_construct (0x005fbfa0)
// gives it, so the buffer is always filled before it is used.

civ3::Palette* civ3::Animation::player_palette(int32_t player_id) {
	Animation* animation = this;
	uint8_t buffer_storage[0x300]{};
	auto&& buffer = buffer_storage;
	const int32_t scheme = civ3::player(player_id)->colour;
	if (JglPalette* colours = drawing_palette(civ3::player_palettes()[scheme]))
		colours->get_entries(buffer, 0, 0x40);
	const auto art_palette = [&] {
		Flc* flc = animation->art()->flcs.items<civ3::Flc*>()[animation->kind];
		return flc->own_palette;
	};
	Palette* palette = art_palette();
	if (!palette->jgl_palette) palette->make_palette();
	drawing_palette(palette)->set_entries(static_cast<const uint8_t*>(buffer), 0, 0x40);
	return art_palette();
}
