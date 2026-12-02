#include "audio/playback_stream.h"

#include "audio/native.h"
#include "civ3-audio/src/bridge.rs.h"

#include <utility>

namespace platform::host::snd::bridge {

struct PlaybackRequest::Spec {
	SDL_AudioSpec format;
	SDL_AudioStreamCallback callback;
	void* userdata;
};

PlaybackRequest::~PlaybackRequest() = default;

PlaybackResult::~PlaybackResult() {
	if (stream) SDL_DestroyAudioStream(stream);
}

std::unique_ptr<PlaybackResult> open_sdl_playback(std::unique_ptr<PlaybackRequest> request) {
	const auto& [format, callback, userdata] = *request->spec;
	auto result = std::make_unique<PlaybackResult>();
	result->stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &format, callback, userdata);
	if (!result->stream) result->error = SDL_GetError(); // SDL's error is per thread
	return result;
}

} // namespace platform::host::snd::bridge

namespace platform::host {

SDL_AudioStream* open_playback_stream(const SDL_AudioSpec& spec, SDL_AudioStreamCallback callback, void* userdata,
                                      std::string* error) {
	if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
		*error = SDL_GetError();
		return nullptr;
	}
	auto request = std::make_unique<snd::bridge::PlaybackRequest>();
	request->spec = std::make_unique<snd::bridge::PlaybackRequest::Spec>(spec, callback, userdata);
	auto opened = snd::bridge::open_playback(std::move(request));
	if (!opened.result) {
		if (opened.timed_out) {
			// A pending SDL open can hold its device lock. Keep the subsystem
			// alive when the caller drops its reference, so it can return.
			SDL_InitSubSystem(SDL_INIT_AUDIO);
		}
		*error = std::string(opened.error);
		SDL_QuitSubSystem(SDL_INIT_AUDIO);
		return nullptr;
	}
	*error = std::move(opened.result->error);
	auto* stream = std::exchange(opened.result->stream, nullptr);
	if (!stream) SDL_QuitSubSystem(SDL_INIT_AUDIO);
	return stream;
}

void close_playback_stream(SDL_AudioStream* stream) {
	SDL_DestroyAudioStream(stream);
	SDL_QuitSubSystem(SDL_INIT_AUDIO);
}

} // namespace platform::host
