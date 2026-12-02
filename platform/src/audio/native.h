#pragma once

#include "platform/audio.h"
#include "rust/cxx.h"

#include <string>

struct SDL_AudioStream;

namespace platform::host::snd::bridge {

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
void sound_effect();
void queue_virtual(rust::Slice<const float> samples);

} // namespace platform::host::snd::bridge
