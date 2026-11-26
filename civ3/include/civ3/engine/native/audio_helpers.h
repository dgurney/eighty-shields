#pragma once

#include "civ3/engine/audio.h"
#include "civ3/guest/native.h"
#include "civ3/guest/word.h"

namespace civ3::engine {

uint32_t engine_noop_argument(rc::Cpu& c, Word unused_arg_0);
uint32_t engine_zero_argument(rc::Cpu& c, uint32_t unused_arg_0);
uint32_t sound_input_device_shutdown(rc::Cpu& c, civ3::SoundDevice device);
civ3::SoundPlaylistProxy sound_playlist_proxy_construct(rc::Cpu& c, civ3::SoundPlaylistProxy playlist);
uint32_t sound_playlist_proxy_destroy(rc::Cpu& c, civ3::SoundPlaylistProxy playlist);

uint32_t sound_fade_parameters(rc::Cpu& c, civ3::SoundProxy self, uint32_t target_volume, uint32_t start_volume, uint32_t duration);
uint32_t sound_amb_open(rc::Cpu& c, civ3::SoundProxy sound, gaddr<const char> filename, uint32_t flags);
uint32_t sound_amb_release(rc::Cpu& c, SoundProxy self);
uint32_t sound_stream_set_external_position(rc::Cpu& c, civ3::SoundProxy self, uint32_t position);

uint32_t engine_zero(rc::Cpu& c);
uint32_t engine_method_zero(rc::Cpu& c);

} // namespace civ3::engine

CIV3_NATIVE(stdcall, civ3::engine::engine_noop_argument, engine_noop_argument);
CIV3_NATIVE(stdcall, civ3::engine::engine_zero_argument, engine_zero_argument);
CIV3_NATIVE(thiscall, civ3::engine::sound_input_device_shutdown, sound_input_device_shutdown);
CIV3_NATIVE(thiscall, civ3::engine::sound_playlist_proxy_construct, sound_playlist_proxy_construct);
CIV3_NATIVE(thiscall, civ3::engine::sound_playlist_proxy_destroy, sound_playlist_proxy_destroy);
CIV3_NATIVE(thiscall, civ3::engine::sound_fade_parameters, sound_fade_parameters);
CIV3_NATIVE(thiscall, civ3::engine::sound_amb_open, sound_amb_open);
CIV3_NATIVE(thiscall, civ3::engine::sound_amb_release, sound_amb_release);
CIV3_NATIVE(thiscall, civ3::engine::sound_stream_set_external_position, sound_stream_set_external_position);
CIV3_NATIVE(cdecl, civ3::engine::engine_zero, engine_zero);
CIV3_NATIVE(cdecl, civ3::engine::engine_method_zero, engine_method_zero);
