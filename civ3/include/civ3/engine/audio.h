#pragma once

#include "platform/audio.h"
#include "civ3/exe_names.h"
#include "civ3/by_value.h"
#include "civ3/word.h"

// Sound proxy and mixer structures.
namespace civ3 {

struct SoundBase {
	SoundBase();
	// The base's destructor only restores its vtable. Virtual, so that the
	// deleting destructor ends the whole sound.
	virtual ~SoundBase() = default;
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
	// Slot 0, the scalar deleting destructor: the sound's own destructor, and
	// for `flags` bit 0 its free. Every class of the game's shares it.
	virtual void delete_sound(uint32_t);
	virtual uint32_t set_fade_duration(uint32_t);
};

struct SoundProxy : SoundBase {
	SoundProxy();
	explicit SoundProxy(Library l) : SoundBase(l) {}
	// Its name freed, its inner sound deleted and it taken off the loaded
	// sounds. The sound library's objects, which have none of those and are
	// never linked, pass through it unchanged.
	~SoundProxy() override;
	Vtable class_vtable() const override;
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

	// The sound library's object behind a guest pointer from sound_object_create:
	// a proxy's inner sound, or map music.
	platform::audio::Sound& library_sound();
	uint32_t set_flags(uint32_t flags);
	uint32_t wave_deferred_load();
	uint32_t wave_play();
	uint32_t wave_is_playing();
	uint32_t wave_preload();
	uint32_t set_type(uint32_t type);
	uint32_t fade_out(uint32_t duration);
	uint32_t fade_in(uint32_t duration);
	uint32_t set_pan(uint32_t requested_pan);
	uint32_t set_pitch(uint32_t requested_pitch);
	uint32_t set_frequency(uint32_t frequency);
	uint32_t set_filename(const char* filename);
	uint32_t set_stream_position(uint32_t position);
	uint32_t set_stream_loop(uint32_t loop);
	uint32_t playlist_set_volume(uint32_t requested_volume);
	uint32_t stream_set_volume(uint32_t requested_volume);
	uint32_t loaded();
	uint32_t set_start_delay(uint32_t delay);
	uint32_t delete_object();
	uint32_t wave_unload();
	uint32_t wave_open(const char* filename, uint32_t flags);
	uint32_t is_loaded();
	uint32_t sound_length();
	uint32_t wave_create(const char* filename);
};

struct SoundWave : SoundProxy {
	// Its constructor (0x005fa5c0) and destructor (0x005fa640): its channel
	// left, its name freed and it taken off the loaded sounds, then the
	// proxy's destructor.
	SoundWave();
	~SoundWave() override;
	Vtable class_vtable() const override;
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
	// Its name freed, its inner sound deleted and its position none, then the
	// proxy's destructor. An AMB set's is the same.
	~SoundStream() override;
	Vtable class_vtable() const override;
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

	// The fields its constructor (0x005f9560) sets, which only the wave
	// manager's channels get: no members, full volume, enabled.
	void start();
	// Its members' nodes freed from the first, up to one without a sound (its
	// destructor's work, 0x005f8e30, which only the wave manager's get).
	void release_members();
};

struct SoundDevice {
	SoundDevice();
	// Its device shut down where it has one.
	virtual ~SoundDevice();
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

	uint32_t mixer_set_volume(uint32_t index, uint32_t volume);
	uint32_t mixer_enable(uint32_t index);
	uint32_t mixer_pause(uint32_t index);
	uint32_t mixer_unpause(uint32_t index);
	uint32_t mixer_disable(uint32_t index);
	uint32_t mixer_disabled(uint32_t index);
	uint32_t mixer_paused(uint32_t index);
	uint32_t midi_device_create(uint32_t flags);
	uint32_t midi_device_delete();
	void* wave_device_direct_sound();
	uint32_t mixer_add(uint32_t index, civ3::SoundProxy* sound);
	uint32_t mixer_remove(civ3::SoundProxy* sound);
};

struct SoundWaveManager : SoundDevice {
	// Its device, then its 16 channels.
	SoundWaveManager();
	// Its channels ended, from the last, then the device's destructor.
	~SoundWaveManager() override;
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

	uint32_t clear();
	uint32_t add(const char* filename);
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

	// Its tracks' names freed, then the wave's destructor.
	~SoundPlaylistProxy() override;
};

} // namespace civ3

namespace civ3::engine {

uint32_t sound_library_load();
uint32_t sound_library_unload();
uint32_t sound_exports_clear();
uint32_t sound_version();
uint32_t sound_shutdown();

uint32_t sound_member_add(void* self, SoundProxy* sound);
uint32_t sound_timer_initialize(uint32_t window, uint32_t flags);
uint32_t sound_object_create(SoundProxy** out, const char* filename, uint32_t type);
uint32_t sound_open_device(uint32_t window, uint32_t flags);
uint32_t sound_unlink_owned(SoundProxy* proxy);

} // namespace civ3::engine

namespace civ3 {
struct SoundDevice;
}

namespace civ3::engine {

void sound_wave_static_destroy();
// Whether the wave manager is not (or no longer) constructed. The exit ends
// it before sounds, animations and unit art that still name it; what the
// original's mixer changes on the ended manager then (its channels' members)
// nothing reads again, so those ends leave it out.
bool sound_wave_manager_ended();
uint32_t sound_wave_static_initialize();
void sound_midi_static_destroy();
uint32_t sound_midi_static_initialize();
void sound_input_static_destroy();
uint32_t sound_input_static_initialize();

} // namespace civ3::engine

namespace civ3::engine {

uint32_t engine_noop_argument(Word unused_arg_0);
uint32_t engine_zero_argument(uint32_t unused_arg_0);

uint32_t engine_zero();
uint32_t engine_method_zero();

} // namespace civ3::engine
