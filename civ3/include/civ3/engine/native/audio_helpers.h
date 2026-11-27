#pragma once

#include "civ3/engine/audio.h"
#include "civ3/guest/native.h"
#include "civ3/guest/word.h"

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

