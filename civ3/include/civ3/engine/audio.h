#pragma once

#include "civ3/guest/code.h"
#include "platform/audio.h"
#include "civ3/guest/override.h"
#include "civ3/guest/native.h"
#include "civ3/guest/word.h"

// Sound proxy and mixer structures.
namespace civ3 {

struct SoundBase {
	SoundBase();
	// The sound library's objects, whose fields start at 0.
	struct Library {};
	explicit SoundBase(Library)
	    : volume(), pan(), properties(), loop(), delay(), fade_time(), channel(), inner(), flags(), previous(), next(),
	      filename(), type(), wave_flags(), pitch(), frequency(), length(), played_at() {}
	virtual Vtable class_vtable() const;
	Vtable vtable() const { return class_vtable(); }
	int32_t volume;
	int32_t pan;
	uint32_t properties[9];
	uint32_t loop;
	uint32_t delay;
	uint32_t fade_time;
	uint32_t channel;
	struct SoundProxy* inner;
	uint32_t flags;
	SoundProxy* previous;
	SoundProxy* next;
	const char* filename;
	uint32_t type;
	uint32_t wave_flags;
	int32_t pitch;
	uint32_t frequency;
	uint32_t length;
	uint32_t played_at;
	CIV3_FIELDS(vtable, volume, pan, properties, loop, delay, fade_time, channel, inner,
	            flags, previous, next, filename, type, wave_flags, pitch, frequency, length, played_at)
	uint8_t& wave_flags_byte() { return *reinterpret_cast<uint8_t*>(&wave_flags); }
	virtual void delete_sound(uint32_t);
	virtual uint32_t set_fade_duration(uint32_t);
};

struct SoundProxy : SoundBase {
	SoundProxy();
	explicit SoundProxy(Library l) : SoundBase(l) {}
	Vtable class_vtable() const override;
	void delete_sound(uint32_t) override;
	uint32_t set_fade_duration(uint32_t) override;
	virtual uint32_t load(const char*);
	virtual uint32_t unload();
	virtual uint32_t play();
	virtual uint32_t stop();
	virtual uint32_t start_fade();
	virtual uint32_t fade(uint32_t, uint32_t, uint32_t);
	virtual uint32_t set_volume(uint32_t);
	virtual uint32_t set_loop(uint32_t);
	virtual uint32_t set_fade_up_duration(uint32_t);
	virtual uint32_t is_looping();
	virtual uint32_t is_playing();
	virtual uint32_t playback_flags();
	virtual uint32_t sound_type();
	virtual uint32_t link_loaded_sound();
	virtual uint32_t unlink_loaded_sound();
};

struct SoundWave : SoundProxy {
	SoundWave();
	Vtable class_vtable() const override;
	void delete_sound(uint32_t) override;
	virtual uint32_t open_wave_file(const char*, uint32_t);
	uint32_t load(const char*) override;
	uint32_t unload() override;
	uint32_t play() override;
	uint32_t set_volume(uint32_t) override;
	uint32_t is_playing() override;
	uint32_t playback_flags() override;
	virtual uint32_t prepare_open(const char*, uint32_t);
	virtual uint32_t finish_open();
};

struct SoundStream : SoundProxy {
	SoundStream();
	Vtable class_vtable() const override;
	void delete_sound(uint32_t) override;
	virtual uint32_t open_amb_file(const char*, uint32_t);
	uint32_t load(const char*) override;
	uint32_t unload() override;
	uint32_t play() override;
	uint32_t set_volume(uint32_t) override;
	uint32_t playback_flags() override;
	virtual uint32_t set_external_position(uint32_t);
};

struct SoundAmb : SoundStream {
	SoundAmb();
	Vtable class_vtable() const override;
	void delete_sound(uint32_t) override;
	uint32_t open_amb_file(const char*, uint32_t) override;
	uint32_t load(const char*) override;
	uint32_t unload() override;
};

struct SoundMember {
	struct SoundMember* previous;
	struct SoundMember* next;
	SoundProxy* sound;
	CIV3_FIELDS(previous, next, sound)
};
// Original SoundMember* size = 12.

// A mixer channel: its state, then its list of members, an object of its
// own at 0x08 (sound_member_vtable, whose one slot nothing reaches).
struct SoundChannelState {
	uint8_t enabled;
	uint8_t paused;
	uint16_t reserved;
	uint32_t volume;
};
struct SoundMemberList {
	virtual Vtable class_vtable() const;
	Vtable vtable() const { return class_vtable(); }
	SoundMember* first;
	SoundMember* last;
	SoundMember* cursor;
	int32_t count;
};
struct SoundChannel : SoundChannelState, SoundMemberList {
	CIV3_FIELDS(enabled, paused, volume, vtable, first, last, cursor, count)
};

struct SoundDevice {
	SoundDevice();
	virtual Vtable class_vtable() const;
	Vtable vtable() const { return class_vtable(); }
	uint32_t device_id;
	uint32_t volume;
	uint32_t reserved_c;
	uint32_t reserved_10;
	platform::audio::Device device;
	uint32_t reserved_18;
	uint32_t reserved_1c;
	uint32_t reserved_20;
	SoundChannel channels[16];
	CIV3_FIELDS(vtable, device_id, volume, reserved_c, reserved_10, device, reserved_18, reserved_1c, reserved_20, channels)
	SoundChannel* channel(uint32_t i) { return &channels[static_cast<int32_t>(i)]; }
	virtual uint32_t create_device(uint32_t);
	virtual uint32_t delete_device();
	virtual uint32_t initialize_device(uint32_t, uint32_t);
	virtual uint32_t shutdown_device();
};

struct SoundWaveManager : SoundDevice {
	SoundWaveManager();
	Vtable class_vtable() const override;
	uint32_t create_device(uint32_t) override;
	uint32_t delete_device() override;
	uint32_t initialize_device(uint32_t, uint32_t) override;
	uint32_t shutdown_device() override;
	virtual void* direct_sound();
};

struct SoundMidiManager : SoundDevice {
	SoundMidiManager();
	Vtable class_vtable() const override;
	uint32_t initialize_device(uint32_t, uint32_t) override;
	uint32_t shutdown_device() override;
};

struct SoundInputManager : SoundDevice {
	SoundInputManager();
	Vtable class_vtable() const override;
	uint32_t initialize_device(uint32_t, uint32_t) override;
	uint32_t shutdown_device() override;
};

} // namespace civ3

namespace civ3 {
// The sound library's playlist, map music: a proxy's slots and its own
// after them, which the library's object implements.
struct SoundPlaylist : SoundProxy {
	explicit SoundPlaylist(Library l) : SoundProxy(l), tracks() {}
	char* tracks[40];
	CIV3_FIELDS(tracks)
	// The sound library's playlist methods the game calls on map music.
	virtual uint32_t queue_track(uint32_t index) = 0;
	virtual uint8_t is_busy() = 0;
	virtual uint32_t set_music_volume(uint32_t volume) = 0;
};

} // namespace civ3

namespace civ3 {
struct SoundPlaylistProxy : SoundWave {
	SoundPlaylistProxy();
	Vtable class_vtable() const override;
	void delete_sound(uint32_t) override;
	// The wave base.
	const SoundBase& wave() const { return *this; }
	char* tracks[40];
	uint32_t count;
	CIV3_FIELDS(wave, tracks, count)
};

} // namespace civ3

namespace civ3::engine {

// The sound library's object behind a guest pointer from sound_object_create:
// a proxy's inner sound, or map music.
platform::audio::Sound& library_sound(civ3::SoundProxy* sound);

uint32_t sound_stream_play(civ3::SoundProxy* sound);
uint32_t sound_flags(civ3::SoundProxy* sound);
uint32_t sound_mark_live(civ3::SoundProxy* sound);
uint32_t sound_start_fade(civ3::SoundProxy* sound);
uint32_t sound_set_flags(civ3::SoundProxy* sound, uint32_t flags);
civ3::SoundDevice* sound_wave_manager_construct(civ3::SoundDevice* device);
civ3::SoundChannel* sound_channel_construct(civ3::SoundChannel* channel);
civ3::SoundProxy* sound_wave_construct(civ3::SoundProxy* sound);
civ3::SoundProxy* sound_stream_construct(civ3::SoundProxy* sound);
civ3::SoundProxy* sound_amb_construct(civ3::SoundProxy* sound);
uint32_t sound_library_load();
uint32_t sound_library_unload();
uint32_t sound_exports_clear();
uint32_t sound_version();
uint32_t sound_shutdown();
uint32_t sound_wave_deferred_load(civ3::SoundProxy* sound);
uint32_t sound_play(civ3::SoundProxy* sound);
uint32_t sound_is_playing(civ3::SoundProxy* sound);
uint32_t sound_wave_preload(civ3::SoundProxy* sound);
uint32_t sound_playlist_clear(civ3::SoundPlaylist* playlist);
uint32_t sound_stream_unload(civ3::SoundProxy* sound);

uint32_t sound_mixer_set_volume(SoundDevice* self, uint32_t index, uint32_t volume);
uint32_t sound_mixer_enable(SoundDevice* self, uint32_t index);
uint32_t sound_mixer_pause(SoundDevice* self, uint32_t index);
uint32_t sound_mixer_unpause(SoundDevice* self, uint32_t index);
uint32_t sound_mixer_disable(SoundDevice* self, uint32_t index);
uint32_t sound_mixer_disabled(SoundDevice* self, uint32_t index);
uint32_t sound_mixer_paused(SoundDevice* self, uint32_t index);
uint32_t sound_unlink_owned(SoundProxy* proxy);
uint32_t sound_set_type(civ3::SoundProxy* sound, uint32_t type);
uint32_t sound_proxy_is_playing(SoundProxy* self);
uint32_t sound_proxy_stop(SoundProxy* self);
uint32_t sound_set_fade_time(civ3::SoundProxy* sound, uint32_t duration);
uint32_t sound_fade_out(civ3::SoundProxy* self, uint32_t duration);
uint32_t sound_fade_in(civ3::SoundProxy* self, uint32_t duration);
uint32_t sound_set_pan(civ3::SoundProxy* sound, uint32_t requested_pan);
uint32_t sound_set_pitch(civ3::SoundProxy* sound, uint32_t requested_pitch);
uint32_t sound_set_frequency(SoundProxy* self, uint32_t frequency);
uint32_t sound_set_filename(civ3::SoundProxy* sound, const char* filename);
uint32_t sound_set_stream_position(civ3::SoundProxy* sound, uint32_t position);
uint32_t sound_set_stream_loop(SoundProxy* self, uint32_t loop);
uint32_t sound_playlist_set_volume(civ3::SoundProxy* sound, uint32_t requested_volume);
uint32_t sound_stream_set_volume(civ3::SoundProxy* sound, uint32_t requested_volume);
uint32_t sound_loaded(SoundProxy* self);
uint32_t sound_set_volume(civ3::SoundProxy* sound, uint32_t requested_volume);
uint32_t sound_set_loop(SoundProxy* self, uint32_t loop);
uint32_t sound_set_start_delay(SoundProxy* self, uint32_t delay);
uint32_t sound_set_fade_up_time(SoundProxy* self, uint32_t duration);
SoundDevice* sound_device_construct(SoundDevice* self);
SoundDevice* sound_midi_manager_construct(SoundDevice* self);
SoundDevice* sound_input_manager_construct(SoundDevice* self);
SoundProxy* sound_base_construct(SoundProxy* self);
SoundProxy* sound_proxy_construct(SoundProxy* self);
uint32_t sound_wave_device_create(SoundDevice* self, uint32_t flags);
uint32_t sound_wave_device_delete(SoundDevice* self);
uint32_t sound_midi_device_create(SoundDevice* self, uint32_t flags);
uint32_t sound_midi_device_delete(SoundDevice* self);
uint32_t sound_wave_device_initialize(civ3::SoundDevice* self, uint32_t window, uint32_t flags);
uint32_t sound_midi_device_initialize(SoundDevice* self, uint32_t window, uint32_t flags);
uint32_t sound_wave_device_shutdown(SoundDevice* self);
uint32_t sound_midi_device_shutdown(SoundDevice* self);
void* sound_wave_device_direct_sound(SoundDevice* self);
uint32_t sound_member_add(void* self, SoundProxy* sound);
uint32_t sound_mixer_add(SoundDevice* self, uint32_t index, civ3::SoundProxy* sound);
uint32_t sound_mixer_remove(SoundDevice* self, civ3::SoundProxy* sound);
uint32_t sound_timer_initialize(uint32_t window, uint32_t flags);
uint32_t sound_object_create(SoundProxy** out, const char* filename, uint32_t type);
uint32_t sound_object_delete(SoundProxy* sound);
uint32_t sound_open_device(uint32_t window, uint32_t flags);
uint32_t sound_proxy_load(SoundProxy* self, const char* filename);
uint32_t sound_proxy_unload(SoundProxy* self);
uint32_t sound_wave_unload(SoundProxy* self);
uint32_t sound_wave_load(SoundProxy* self, const char* filename);
uint32_t sound_wave_configure(civ3::SoundProxy* sound, const char* filename, uint32_t flags);
uint32_t sound_wave_open(civ3::SoundProxy* self, const char* filename, uint32_t flags);
uint32_t sound_channel_destroy(SoundChannel* self);
uint32_t sound_device_destroy(SoundDevice* self);
uint32_t sound_wave_manager_destroy(SoundDevice* self);
uint32_t sound_midi_manager_destroy(SoundDevice* self);
uint32_t sound_input_manager_destroy(SoundDevice* self);
uint32_t sound_base_destroy(SoundProxy* self);
uint32_t sound_proxy_destroy(SoundProxy* self);
uint32_t sound_wave_destroy(SoundProxy* self);
uint32_t sound_stream_destroy(SoundProxy* self);
uint32_t sound_amb_destroy(SoundProxy* self);
SoundDevice* sound_device_delete(SoundDevice* self, uint32_t flags);
SoundDevice* sound_wave_manager_delete(SoundDevice* self, uint32_t flags);
SoundDevice* sound_midi_manager_delete(SoundDevice* self, uint32_t flags);
SoundDevice* sound_input_manager_delete(SoundDevice* self, uint32_t flags);
SoundProxy* sound_proxy_delete(SoundProxy* self, uint32_t flags);
SoundProxy* sound_wave_delete(SoundProxy* self, uint32_t flags);
SoundProxy* sound_stream_delete(SoundProxy* self, uint32_t flags);
SoundProxy* sound_amb_delete(SoundProxy* self, uint32_t flags);
SoundProxy* sound_base_delete(SoundProxy* self, uint32_t flags);
uint32_t sound_type(SoundProxy* self);
uint32_t sound_proxy_play(SoundProxy* self);
uint32_t sound_proxy_is_loaded(SoundProxy* self);
uint32_t sound_loop(SoundProxy* self);
uint32_t sound_length(SoundProxy* self);
uint32_t sound_wave_create(civ3::SoundProxy* sound, const char* filename);
uint32_t sound_playlist_add(civ3::SoundPlaylist* playlist, const char* filename);
uint32_t sound_amb_load(civ3::SoundProxy* sound, const char* path);

uint32_t sound_unlink(civ3::SoundProxy* sound);

} // namespace civ3::engine

namespace civ3 {
struct SoundDevice;
}

namespace civ3::engine {

SoundDevice* sound_wave_static_construct();
uint32_t sound_wave_static_destroy();
uint32_t sound_wave_register_exit();
uint32_t sound_wave_static_initialize();
SoundDevice* sound_midi_static_construct();
uint32_t sound_midi_static_destroy();
uint32_t sound_midi_register_exit();
uint32_t sound_midi_static_initialize();
SoundDevice* sound_input_static_construct();
uint32_t sound_input_static_destroy();
uint32_t sound_input_register_exit();
uint32_t sound_input_static_initialize();

} // namespace civ3::engine

namespace civ3::engine {

uint32_t engine_noop_argument(Word unused_arg_0);
uint32_t engine_zero_argument(uint32_t unused_arg_0);
uint32_t sound_input_device_shutdown(civ3::SoundDevice* device);
civ3::SoundPlaylistProxy* sound_playlist_proxy_construct(civ3::SoundPlaylistProxy* playlist);
uint32_t sound_playlist_proxy_destroy(civ3::SoundPlaylistProxy* playlist);

uint32_t sound_fade_parameters(civ3::SoundProxy* self, uint32_t target_volume, uint32_t start_volume, uint32_t duration);
uint32_t sound_amb_open(civ3::SoundProxy* sound, const char* filename, uint32_t flags);
uint32_t sound_amb_release(SoundProxy* self);
uint32_t sound_stream_set_external_position(civ3::SoundProxy* self, uint32_t position);

uint32_t engine_zero();
uint32_t engine_method_zero();

} // namespace civ3::engine
