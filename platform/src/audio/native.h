#pragma once

#include "platform/audio.h"
#include "rust/cxx.h"

#include <string>

struct SDL_AudioStream;

namespace platform::host::snd::bridge {

enum class LogLevel : uint8_t;
struct TrackName;

struct ControlsOwner {
	std::shared_ptr<audio::Controls> controls;
	TrackName track(uint32_t index) const;
};

struct PlaybackRequest {
	struct Spec;
	std::unique_ptr<Spec> spec;
	~PlaybackRequest();
};

struct PlaybackResult {
	SDL_AudioStream* stream;
	std::string error;
	~PlaybackResult();
};

std::unique_ptr<PlaybackResult> open_sdl_playback(std::unique_ptr<PlaybackRequest> request);
rust::Vec<uint8_t> host_path(rust::Slice<const uint8_t> path);
rust::Vec<uint8_t> guest_absolute(rust::Slice<const uint8_t> path);
void sound_effect();
bool log_enabled(LogLevel level);
void log_message(LogLevel level, rust::Str message);
void queue_virtual(rust::Slice<const float> samples);

} // namespace platform::host::snd::bridge
