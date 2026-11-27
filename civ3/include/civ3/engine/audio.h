#pragma once

#include "civ3/guest/code.h"
#include "platform/sound.h"
#include "civ3/guest/override.h"
#include "civ3/guest/virtual.h"
#include "civ3/guest/native.h"
#include "civ3/guest/word.h"

// Sound proxy and mixer structures.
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
// Original SoundMemberLayout size = 12.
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
	platform::host::snd::Device device;
	uint32_t reserved_18;
	uint32_t reserved_1c;
	uint32_t reserved_20;
	embed<SoundChannel> channels[16];
};
struct SoundDevice : View<SoundDevice, SoundDeviceLayout> {
	using View::View;
	CIV3_FIELDS(vtable, device_id, volume, reserved_c, reserved_10, device, reserved_18, reserved_1c, reserved_20, channels)
	SoundChannel channel(uint32_t i) const { return channels()[i]; }
	CIV3_VIRTUAL(create_device, 0x04, uint32_t(uint32_t))
	CIV3_VIRTUAL(delete_device, 0x08, uint32_t())
	CIV3_VIRTUAL(initialize_device, 0x10, uint32_t(uint32_t, uint32_t))
	CIV3_VIRTUAL(shutdown_device, 0x14, uint32_t())
	CIV3_VIRTUAL(direct_sound, 0x74, gaddr<void>())
};

} // namespace civ3

namespace civ3 {
struct SoundPlaylistLayout {
	SoundProxyLayout sound;
	gaddr<char> tracks[40];
};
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
struct SoundPlaylistProxy : View<SoundPlaylistProxy, SoundPlaylistProxyLayout> {
	using View::View;
	CIV3_FIELDS(wave, tracks, count)
};
CIV3_GLOBAL(the_sound_wave_manager, sound_wave_manager, SoundDevice);
CIV3_GLOBAL(the_sound_midi_manager, sound_midi_manager, SoundDevice);
CIV3_GLOBAL(the_sound_input_manager, sound_input_manager, SoundDevice);
CIV3_GLOBAL(sound_first, sound_first, gaddr<SoundProxy>);
CIV3_GLOBAL(sound_last, sound_last, gaddr<SoundProxy>);

CIV3_GLOBAL(sound_initialized, sound_initialized, uint32_t);
CIV3_GLOBAL(sound_module, sound_module, uint32_t);

} // namespace civ3

namespace civ3::engine {

uint32_t sound_stream_play(civ3::SoundProxy sound);
uint32_t sound_flags(civ3::SoundProxy sound);
uint32_t sound_mark_live(civ3::SoundProxy sound);
uint32_t sound_start_fade(civ3::SoundProxy sound);
uint32_t sound_set_flags(civ3::SoundProxy sound, uint32_t flags);
civ3::SoundDevice sound_wave_manager_construct(civ3::SoundDevice device);
civ3::SoundChannel sound_channel_construct(civ3::SoundChannel channel);
civ3::SoundProxy sound_wave_construct(civ3::SoundProxy sound);
civ3::SoundProxy sound_stream_construct(civ3::SoundProxy sound);
civ3::SoundProxy sound_amb_construct(civ3::SoundProxy sound);
uint32_t sound_library_load();
uint32_t sound_library_unload();
uint32_t sound_exports_clear();
uint32_t sound_version();
uint32_t sound_shutdown();
uint32_t sound_wave_deferred_load(civ3::SoundProxy sound);
uint32_t sound_play(civ3::SoundProxy sound);
uint32_t sound_is_playing(civ3::SoundProxy sound);
uint32_t sound_wave_preload(civ3::SoundProxy sound);
uint32_t sound_playlist_clear(civ3::SoundPlaylist playlist);
uint32_t sound_stream_unload(civ3::SoundProxy sound);

uint32_t sound_mixer_set_volume(SoundDevice self, uint32_t index, uint32_t volume);
uint32_t sound_mixer_enable(SoundDevice self, uint32_t index);
uint32_t sound_mixer_pause(SoundDevice self, uint32_t index);
uint32_t sound_mixer_unpause(SoundDevice self, uint32_t index);
uint32_t sound_mixer_disable(SoundDevice self, uint32_t index);
uint32_t sound_mixer_disabled(SoundDevice self, uint32_t index);
uint32_t sound_mixer_paused(SoundDevice self, uint32_t index);
uint32_t sound_unlink_owned(SoundProxy proxy);
uint32_t sound_set_type(civ3::SoundProxy sound, uint32_t type);
uint32_t sound_proxy_is_playing(SoundProxy self);
uint32_t sound_proxy_stop(SoundProxy self);
uint32_t sound_set_fade_time(civ3::SoundProxy sound, uint32_t duration);
uint32_t sound_fade_out(civ3::SoundProxy self, uint32_t duration);
uint32_t sound_fade_in(civ3::SoundProxy self, uint32_t duration);
uint32_t sound_set_pan(civ3::SoundProxy sound, uint32_t requested_pan);
uint32_t sound_set_pitch(civ3::SoundProxy sound, uint32_t requested_pitch);
uint32_t sound_set_frequency(SoundProxy self, uint32_t frequency);
uint32_t sound_set_filename(civ3::SoundProxy sound, gaddr<const char> filename);
uint32_t sound_set_stream_position(civ3::SoundProxy sound, uint32_t position);
uint32_t sound_set_stream_loop(SoundProxy self, uint32_t loop);
uint32_t sound_playlist_set_volume(civ3::SoundProxy sound, uint32_t requested_volume);
uint32_t sound_stream_set_volume(civ3::SoundProxy sound, uint32_t requested_volume);
uint32_t sound_loaded(SoundProxy self);
uint32_t sound_set_volume(civ3::SoundProxy sound, uint32_t requested_volume);
uint32_t sound_set_loop(SoundProxy self, uint32_t loop);
uint32_t sound_set_start_delay(SoundProxy self, uint32_t delay);
uint32_t sound_set_fade_up_time(SoundProxy self, uint32_t duration);
SoundDevice sound_device_construct(SoundDevice self);
SoundDevice sound_midi_manager_construct(SoundDevice self);
SoundDevice sound_input_manager_construct(SoundDevice self);
SoundProxy sound_base_construct(SoundProxy self);
SoundProxy sound_proxy_construct(SoundProxy self);
uint32_t sound_wave_device_create(SoundDevice self, uint32_t flags);
uint32_t sound_wave_device_delete(SoundDevice self);
uint32_t sound_midi_device_create(SoundDevice self, uint32_t flags);
uint32_t sound_midi_device_delete(SoundDevice self);
uint32_t sound_wave_device_initialize(civ3::SoundDevice self, uint32_t window, uint32_t flags);
uint32_t sound_midi_device_initialize(SoundDevice self, uint32_t window, uint32_t flags);
uint32_t sound_wave_device_shutdown(SoundDevice self);
uint32_t sound_midi_device_shutdown(SoundDevice self);
gaddr<void> sound_wave_device_direct_sound(SoundDevice self);
uint32_t sound_member_add(gaddr<void> self, SoundProxy sound);
uint32_t sound_mixer_add(SoundDevice self, uint32_t index, civ3::SoundProxy sound);
uint32_t sound_mixer_remove(SoundDevice self, civ3::SoundProxy sound);
uint32_t sound_timer_initialize(uint32_t window, uint32_t flags);
uint32_t sound_object_create(gaddr<gaddr<SoundProxy>> out, gaddr<const char> filename, uint32_t type);
uint32_t sound_object_delete(SoundProxy sound);
uint32_t sound_open_device(uint32_t window, uint32_t flags);
uint32_t sound_proxy_load(SoundProxy self, gaddr<const char> filename);
uint32_t sound_proxy_unload(SoundProxy self);
uint32_t sound_wave_unload(SoundProxy self);
uint32_t sound_wave_load(SoundProxy self, gaddr<const char> filename);
uint32_t sound_wave_configure(civ3::SoundProxy sound, gaddr<const char> filename, uint32_t flags);
uint32_t sound_wave_open(civ3::SoundProxy self, gaddr<const char> filename, uint32_t flags);
uint32_t sound_channel_destroy(SoundChannel self);
uint32_t sound_device_destroy(SoundDevice self);
uint32_t sound_wave_manager_destroy(SoundDevice self);
uint32_t sound_midi_manager_destroy(SoundDevice self);
uint32_t sound_input_manager_destroy(SoundDevice self);
uint32_t sound_base_destroy(SoundProxy self);
uint32_t sound_proxy_destroy(SoundProxy self);
uint32_t sound_wave_destroy(SoundProxy self);
uint32_t sound_stream_destroy(SoundProxy self);
uint32_t sound_amb_destroy(SoundProxy self);
SoundDevice sound_device_delete(SoundDevice self, uint32_t flags);
SoundDevice sound_wave_manager_delete(SoundDevice self, uint32_t flags);
SoundDevice sound_midi_manager_delete(SoundDevice self, uint32_t flags);
SoundDevice sound_input_manager_delete(SoundDevice self, uint32_t flags);
SoundProxy sound_proxy_delete(SoundProxy self, uint32_t flags);
SoundProxy sound_wave_delete(SoundProxy self, uint32_t flags);
SoundProxy sound_stream_delete(SoundProxy self, uint32_t flags);
SoundProxy sound_amb_delete(SoundProxy self, uint32_t flags);
SoundProxy sound_base_delete(SoundProxy self, uint32_t flags);
uint32_t sound_type(SoundProxy self);
uint32_t sound_proxy_play(SoundProxy self);
uint32_t sound_proxy_is_loaded(SoundProxy self);
uint32_t sound_loop(SoundProxy self);
uint32_t sound_length(SoundProxy self);
uint32_t sound_wave_create(civ3::SoundProxy sound, gaddr<const char> filename);
uint32_t sound_playlist_add(civ3::SoundPlaylist playlist, gaddr<const char> filename);
uint32_t sound_amb_load(civ3::SoundProxy sound, gaddr<const char> path);

uint32_t sound_unlink(civ3::SoundProxy sound);

} // namespace civ3::engine

namespace civ3 {
struct SoundDevice;
}

namespace civ3::engine {

SoundDevice sound_wave_static_construct();
uint32_t sound_wave_static_destroy();
uint32_t sound_wave_register_exit();
uint32_t sound_wave_static_initialize();
SoundDevice sound_midi_static_construct();
uint32_t sound_midi_static_destroy();
uint32_t sound_midi_register_exit();
uint32_t sound_midi_static_initialize();
SoundDevice sound_input_static_construct();
uint32_t sound_input_static_destroy();
uint32_t sound_input_register_exit();
uint32_t sound_input_static_initialize();

} // namespace civ3::engine

namespace civ3::engine {

uint32_t engine_noop_argument(Word unused_arg_0);
uint32_t engine_zero_argument(uint32_t unused_arg_0);
uint32_t sound_input_device_shutdown(civ3::SoundDevice device);
civ3::SoundPlaylistProxy sound_playlist_proxy_construct(civ3::SoundPlaylistProxy playlist);
uint32_t sound_playlist_proxy_destroy(civ3::SoundPlaylistProxy playlist);

uint32_t sound_fade_parameters(civ3::SoundProxy self, uint32_t target_volume, uint32_t start_volume, uint32_t duration);
uint32_t sound_amb_open(civ3::SoundProxy sound, gaddr<const char> filename, uint32_t flags);
uint32_t sound_amb_release(SoundProxy self);
uint32_t sound_stream_set_external_position(civ3::SoundProxy self, uint32_t position);

uint32_t engine_zero();
uint32_t engine_method_zero();

} // namespace civ3::engine
