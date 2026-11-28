// The game's sounds, as the game uses them: a sound loaded, played, faded and
// stopped; a playlist of music tracks; an AMB sound set clocked by an
// animation. The engine behind it replaces the original sound.dll and keeps
// its observable state machine: when a sound starts and stops playing, which
// calls fail with which result, and what is destroyed when.
//
// Results are the original library's own values. The game relays and compares
// them, so they stay numbers: 0 is success unless a method says otherwise.
#pragma once

#include <cstdint>
#include <functional>
#include <memory>

namespace platform::audio {

// Results the game tests for or relays.
enum : uint32_t {
	ok = 0,
	disabled = 1,
	no_device = 3,
	file_error = 8,
	bad_parameter = 0xa,
	unsupported = 0xb,
	exists = 0xc,
	already_playing = 0xe,
	pending = 0xf,
	bad_wave = 0x12,
	not_loaded = 0x13,
	not_playing = 0x14,
	fade_idle = 0x15,
	empty_slot = 0x24,
	delete_pending = 0x28,
};

// The controls that both the game and the mixer change, by reference into the
// game's own object. The engine holds the object's owner through the
// shared_ptr given to create() until the mixer has released the sound, so a
// queued command never outlives what it refers to.
struct Controls {
	int32_t &volume, &pan, &pitch;
	uint32_t &loop, &delay, &fade_time, &channel, &flags, &type, &wave_flags;
	// A playlist's track names, owned by the game; null for an empty slot.
	std::function<const char*(uint32_t)> track;
};

// One sound of any kind. Every kind answers every method: where the original
// class had no behaviour of its own for a call, it returns what that class
// returned. Calls are made on the game's main thread.
//
// A Sound is a handle. It stays callable for as long as the owner of its
// Controls lives, also after destroy() or after the engine destroyed the
// sound on its own; it then answers as a released object does.
class Sound {
public:
	virtual ~Sound() = default;

	// The file. A playlist ignores load(); an AMB set reads its samples too.
	virtual uint32_t load(const char* filename) = 0;
	virtual uint32_t load_from_stream() = 0;
	virtual uint32_t unload() = 0;
	virtual uint32_t is_loaded() = 0;

	// Playing. Starting and stopping take effect at the engine's next tick.
	virtual uint32_t play() = 0;
	virtual uint32_t stop() = 0;
	virtual uint32_t is_playing() = 0;
	virtual uint32_t is_looping() = 0;
	virtual uint32_t length_ms() = 0;

	// Controls.
	virtual uint32_t set_volume(uint32_t volume) = 0;
	virtual uint32_t set_pan(uint32_t pan) = 0;
	virtual uint32_t set_pitch(uint32_t cents) = 0;
	virtual uint32_t set_frequency(uint32_t frequency) = 0;
	virtual uint32_t set_loop(uint32_t loop) = 0;
	virtual uint32_t set_start_delay(uint32_t ms) = 0;
	virtual uint32_t set_flags(uint32_t flags) = 0;
	virtual uint32_t flags() = 0;
	virtual uint32_t type() = 0;

	// Fades. start_fade() runs the fade last set up; fade() goes from one
	// volume to another over a time and keeps playing (-1: the current volume).
	virtual uint32_t set_fade_time(uint32_t ms) = 0;
	virtual uint32_t set_fade_up_time(uint32_t ms) = 0;
	virtual uint32_t start_fade() = 0;
	virtual uint32_t fade(uint32_t target, uint32_t start, uint32_t ms) = 0;

	// A playlist: the track that follows the current one, and the music volume.
	virtual uint32_t queue_track(uint32_t index) = 0;
	virtual uint32_t is_busy() = 0;
	virtual uint32_t set_music_volume(uint32_t volume) = 0;

	// An AMB set clocked by an animation: the frame the animation shows.
	virtual uint32_t set_frame(uint32_t frame) = 0;
};

// A sound of the original's type: 1 a wave, 5 an AMB set, 8 a playlist, 0 by
// the file's name. The type made is written to controls->type.
struct Created {
	uint32_t error = ok;
	std::unique_ptr<Sound> sound;
};
Created create(std::shared_ptr<Controls> controls, const char* filename, uint32_t type);
// Ends a sound: at the engine's next tick while its timer runs, at once otherwise.
uint32_t destroy(Sound& sound);

void start_timer(uint32_t flags);
void stop_timer();

enum class Device { none, wave, midi, input };
uint32_t create_device(Device device);
uint32_t initialize_device(Device device);
void shutdown_device(Device device);
void delete_device(Device device);
inline constexpr uint32_t version = 0x05000d01;

} // namespace platform::audio
