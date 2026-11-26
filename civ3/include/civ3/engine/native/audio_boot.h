#pragma once

#include "civ3/guest/native.h"

namespace civ3 {
struct SoundDevice;
}

namespace civ3::engine {

SoundDevice sound_wave_static_construct(rc::Cpu& c);
uint32_t sound_wave_static_destroy(rc::Cpu& c);
uint32_t sound_wave_register_exit(rc::Cpu& c);
uint32_t sound_wave_static_initialize(rc::Cpu& c);
SoundDevice sound_midi_static_construct(rc::Cpu& c);
uint32_t sound_midi_static_destroy(rc::Cpu& c);
uint32_t sound_midi_register_exit(rc::Cpu& c);
uint32_t sound_midi_static_initialize(rc::Cpu& c);
SoundDevice sound_input_static_construct(rc::Cpu& c);
uint32_t sound_input_static_destroy(rc::Cpu& c);
uint32_t sound_input_register_exit(rc::Cpu& c);
uint32_t sound_input_static_initialize(rc::Cpu& c);

} // namespace civ3::engine

CIV3_NATIVE(cdecl, civ3::engine::sound_wave_static_construct, sound_wave_static_construct);
CIV3_NATIVE(cdecl, civ3::engine::sound_wave_static_destroy, sound_wave_static_destroy);
CIV3_NATIVE(cdecl, civ3::engine::sound_wave_register_exit, sound_wave_register_exit);
CIV3_NATIVE(cdecl, civ3::engine::sound_wave_static_initialize, sound_wave_static_initialize);
CIV3_NATIVE(cdecl, civ3::engine::sound_midi_static_construct, sound_midi_static_construct);
CIV3_NATIVE(cdecl, civ3::engine::sound_midi_static_destroy, sound_midi_static_destroy);
CIV3_NATIVE(cdecl, civ3::engine::sound_midi_register_exit, sound_midi_register_exit);
CIV3_NATIVE(cdecl, civ3::engine::sound_midi_static_initialize, sound_midi_static_initialize);
CIV3_NATIVE(cdecl, civ3::engine::sound_input_static_construct, sound_input_static_construct);
CIV3_NATIVE(cdecl, civ3::engine::sound_input_static_destroy, sound_input_static_destroy);
CIV3_NATIVE(cdecl, civ3::engine::sound_input_register_exit, sound_input_register_exit);
CIV3_NATIVE(cdecl, civ3::engine::sound_input_static_initialize, sound_input_static_initialize);
