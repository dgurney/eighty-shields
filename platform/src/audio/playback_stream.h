// Opening SDL's default playback device without waiting on it forever.

#pragma once

#include <SDL3/SDL.h>

#include <string>

namespace platform::host {

// SDL_OpenAudioDeviceStream on the default playback device (the stream starts
// paused), or nullptr with the reason in *error. Gives up when the device has
// not opened within a short wait, and fails at once while such an abandoned
// open is still waiting. Close a successful open with close_playback_stream.
SDL_AudioStream* open_playback_stream(const SDL_AudioSpec& spec, SDL_AudioStreamCallback callback, void* userdata,
                                      std::string* error);

void close_playback_stream(SDL_AudioStream* stream);

} // namespace platform::host
