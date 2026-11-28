// Playback of a Bink movie into the game window.
#pragma once

#include <cstdint>

namespace platform::movie {

struct Playback;
// At (x, y) in the window.
Playback* open(const char* path, int32_t x, int32_t y);
void close(Playback* playback);
bool waiting(const Playback& playback);
// Decode and display the current frame. Returns whether another frame follows.
bool frame(Playback& playback);

} // namespace platform::movie
