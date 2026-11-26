// Guest headers shared by the exe's sound proxies and the platform mixer.
#pragma once

#include "civ3/guest/code.h"
#include "civ3/guest/override.h"
#include "civ3/guest/virtual.h"

namespace civ3 {

struct SoundProxyLayout {
	vptr vtable;
	int32_t volume;
	int32_t pan;
	uint32_t properties[9];
	uint32_t loop;
	uint32_t delay;
	uint32_t fade_time;
	uint32_t channel;
	gaddr<struct SoundProxy> inner;
	uint32_t flags;
	gaddr<SoundProxy> previous;
	gaddr<SoundProxy> next;
	gaddr<const char> filename;
	uint32_t type;
	uint32_t wave_flags;
	int32_t pitch;
	uint32_t frequency;
	uint32_t length;
	uint32_t played_at;
};
static_assert(offsetof(SoundProxyLayout, loop) == 0x30);
static_assert(offsetof(SoundProxyLayout, inner) == 0x40);
static_assert(offsetof(SoundProxyLayout, filename) == 0x50);
static_assert(sizeof(SoundProxyLayout) == 0x6c);
struct SoundProxy : View<SoundProxy, SoundProxyLayout> {
	using View::View;
	CIV3_FIELDS(vtable, volume, pan, properties, loop, delay, fade_time, channel, inner,
	            flags, previous, next, filename, type, wave_flags, pitch, frequency, length, played_at)
	Field<uint8_t> wave_flags_byte() const { return civ3::cast<Field<uint8_t>>(wave_flags()); }
	CIV3_VIRTUAL(delete_sound, 0x00, void(uint32_t))
	CIV3_VIRTUAL(open_amb_file, 0xc4, uint32_t(gaddr<const char>, uint32_t))
	CIV3_VIRTUAL(open_wave_file, 0x90, uint32_t(gaddr<const char>, uint32_t))
	CIV3_VIRTUAL(set_fade_duration, 0x04, uint32_t(uint32_t))
	CIV3_VIRTUAL(load, 0x10, uint32_t(gaddr<const char>))
	CIV3_VIRTUAL(unload, 0x14, uint32_t())
	CIV3_VIRTUAL(play, 0x1c, uint32_t())
	CIV3_VIRTUAL(stop, 0x20, uint32_t())
	CIV3_VIRTUAL(start_fade, 0x28, uint32_t())
	CIV3_VIRTUAL(set_fade_parameters, 0x34, uint32_t(uint32_t, uint32_t, uint32_t))
	CIV3_VIRTUAL(set_volume, 0x40, uint32_t(uint32_t))
	CIV3_VIRTUAL(set_pan, 0x44, uint32_t(uint32_t))
	CIV3_VIRTUAL(set_loop, 0x48, uint32_t(uint32_t))
	CIV3_VIRTUAL(set_delay, 0x4c, uint32_t(uint32_t))
	CIV3_VIRTUAL(set_fade_up_duration, 0x54, uint32_t(uint32_t))
	CIV3_VIRTUAL(is_looping, 0x58, uint32_t())
	CIV3_VIRTUAL(is_playing, 0x5c, uint32_t())
	CIV3_VIRTUAL(is_loaded, 0x60, uint32_t())
	CIV3_VIRTUAL(set_playback_flags, 0x6c, uint32_t(uint32_t))
	CIV3_VIRTUAL(playback_flags, 0x70, uint32_t())
	CIV3_VIRTUAL(sound_type, 0x78, uint32_t())
	CIV3_VIRTUAL(link_loaded_sound, 0x7c, uint32_t())
	CIV3_VIRTUAL(unlink_loaded_sound, 0x80, uint32_t())
	CIV3_VIRTUAL(load_from_stream, 0x84, uint32_t())
	CIV3_VIRTUAL(prepare_open, 0x88, uint32_t(gaddr<const char>, uint32_t))
	CIV3_VIRTUAL(set_music_volume, 0x8c, uint32_t(uint32_t))
	CIV3_VIRTUAL(set_pitch, 0x9c, uint32_t(uint32_t))
	CIV3_VIRTUAL(length_ms, 0xc8, uint32_t())
	CIV3_VIRTUAL(set_frequency, 0xec, uint32_t(uint32_t))
	CIV3_VIRTUAL(set_external_position, 0x130, uint32_t(uint32_t))
	CIV3_VIRTUAL(finish_open, 0x8c, uint32_t())
};

struct SoundMemberLayout {
	gaddr<struct SoundMember> previous;
	gaddr<struct SoundMember> next;
	gaddr<SoundProxy> sound;
};
static_assert(sizeof(SoundMemberLayout) == 12);
struct SoundMember : View<SoundMember, SoundMemberLayout> {
	using View::View;
	CIV3_FIELDS(previous, next, sound)
};

struct SoundChannelLayout {
	uint8_t enabled;
	uint8_t paused;
	uint16_t reserved;
	uint32_t volume;
	vptr vtable;
	gaddr<SoundMember> first;
	gaddr<SoundMember> last;
	gaddr<SoundMember> cursor;
	int32_t count;
};
static_assert(offsetof(SoundChannelLayout, first) == 0xc);
static_assert(sizeof(SoundChannelLayout) == 0x1c);
struct SoundChannel : View<SoundChannel, SoundChannelLayout> {
	using View::View;
	CIV3_FIELDS(enabled, paused, volume, vtable, first, last, cursor, count)
};

struct SoundDeviceLayout {
	vptr vtable;
	uint32_t device_id;
	uint32_t volume;
	uint32_t reserved_c;
	uint32_t reserved_10;
	gaddr<struct SoundDevice> inner;
	uint32_t reserved_18;
	uint32_t reserved_1c;
	uint32_t reserved_20;
	SoundChannelLayout channels[16];
};
static_assert(offsetof(SoundDeviceLayout, inner) == 0x14);
static_assert(offsetof(SoundDeviceLayout, channels) == 0x24);
static_assert(sizeof(SoundDeviceLayout) == 0x1e4);
struct SoundDevice : View<SoundDevice, SoundDeviceLayout> {
	using View::View;
	CIV3_FIELDS(vtable, device_id, volume, reserved_c, reserved_10, inner, reserved_18, reserved_1c, reserved_20, channels)
	SoundChannel channel(uint32_t i) const { return member_at<SoundChannel>(0x24 + i * 0x1c); }
	CIV3_VIRTUAL(create_device, 0x04, uint32_t(uint32_t))
	CIV3_VIRTUAL(delete_device, 0x08, uint32_t())
	CIV3_VIRTUAL(initialize_device, 0x10, uint32_t(uint32_t, uint32_t))
	CIV3_VIRTUAL(shutdown_device, 0x14, uint32_t())
	CIV3_VIRTUAL(direct_sound, 0x74, gaddr<void>())
};

} // namespace civ3

namespace civ3 {
struct SoundPlaylistLayout {
	uint8_t pad0[0x58];
	gaddr<char> tracks[40];
};
static_assert(offsetof(SoundPlaylistLayout, tracks) == 0x58);
static_assert(sizeof(SoundPlaylistLayout) == 0xf8);
struct SoundPlaylist : View<SoundPlaylist, SoundPlaylistLayout> {
	using View::View;
	CIV3_FIELDS(tracks)
	CIV3_VIRTUAL(select_track, 0x84, uint32_t(uint32_t))
	CIV3_VIRTUAL(track_playing, 0x88, uint8_t())
};
} // namespace civ3

namespace civ3 {
struct SoundPlaylistProxyLayout {
	embed<SoundProxy> wave;
	gaddr<char> tracks[40];
	uint32_t count;
};
static_assert(offsetof(SoundPlaylistProxyLayout, tracks) == 0x6c);
static_assert(sizeof(SoundPlaylistProxyLayout) == 0x110);
struct SoundPlaylistProxy : View<SoundPlaylistProxy, SoundPlaylistProxyLayout> {
	using View::View;
	CIV3_FIELDS(wave, tracks, count)
};
CIV3_GLOBAL(the_sound_wave_manager, sound_wave_manager, SoundDevice);
CIV3_GLOBAL(the_sound_midi_manager, sound_midi_manager, SoundDevice);
CIV3_GLOBAL(the_sound_input_manager, sound_input_manager, SoundDevice);
CIV3_GLOBAL(sound_first, sound_first, gaddr<SoundProxy>);
CIV3_GLOBAL(sound_last, sound_last, gaddr<SoundProxy>);
CIV3_GLOBAL(sound_exports, sound_exports, Code<void()>[11]);
CIV3_GLOBAL(sound_initialized, sound_initialized, uint32_t);
CIV3_GLOBAL(sound_module, sound_module, uint32_t);

// sound.dll exposes these handlers by ordinal. The game resolves every
// ordinal before using one and the HLE installs the same entries.
template <class Signature> Code<Signature> sound_ordinal(rc::Cpu& c, uint32_t ordinal) {
	return sound_exports(c)[ordinal - 1].get().template as<Signature>();
}

} // namespace civ3
