#pragma once

#include "civ3/guest/native.h"

namespace civ3 {
struct SoundDevice;
}

namespace civ3::engine {

SoundDevice sound_wave_static_construct();
uint32_t sound_wave_static_destroy();
uint32_t sound_wave_register_exit();
uint32_t sound_wave_static_initialize();
SoundDevice sound_midi_static_construct();
uint32_t sound_midi_static_destroy();
uint32_t sound_midi_register_exit();
uint32_t sound_midi_static_initialize();
SoundDevice sound_input_static_construct();
uint32_t sound_input_static_destroy();
uint32_t sound_input_register_exit();
uint32_t sound_input_static_initialize();

} // namespace civ3::engine

