#pragma once

#include "civ3/engine/audio.h"
#include "civ3/guest/native.h"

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

