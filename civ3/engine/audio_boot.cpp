// Static sound managers are constructed before main and destroyed by atexit.
#include "platform/lifetime.h"
#include "civ3/engine/native/audio_boot.h"
#include "civ3/engine/native/audio.h"
#include "civ3/guest/code.h"
#include "civ3/guest/override.h"
#include "civ3/crt/host.h"

civ3::SoundDevice civ3::engine::sound_wave_static_construct() {
	return civ3::engine::sound_wave_manager_construct(civ3::the_sound_wave_manager());
}
uint32_t civ3::engine::sound_wave_static_destroy() {
	return civ3::engine::sound_wave_manager_destroy(civ3::the_sound_wave_manager());
}
uint32_t civ3::engine::sound_wave_register_exit() {
	return platform::lifetime::on_exit(&civ3::engine::sound_wave_static_destroy);
}
uint32_t civ3::engine::sound_wave_static_initialize() {
	civ3::engine::sound_wave_manager_construct(civ3::the_sound_wave_manager());
	return platform::lifetime::on_exit(&civ3::engine::sound_wave_static_destroy);
}
civ3::SoundDevice civ3::engine::sound_midi_static_construct() {
	return civ3::engine::sound_midi_manager_construct(civ3::the_sound_midi_manager());
}
uint32_t civ3::engine::sound_midi_static_destroy() {
	return civ3::engine::sound_midi_manager_destroy(civ3::the_sound_midi_manager());
}
uint32_t civ3::engine::sound_midi_register_exit() {
	return platform::lifetime::on_exit(&civ3::engine::sound_midi_static_destroy);
}
uint32_t civ3::engine::sound_midi_static_initialize() {
	civ3::engine::sound_midi_manager_construct(civ3::the_sound_midi_manager());
	return platform::lifetime::on_exit(&civ3::engine::sound_midi_static_destroy);
}
civ3::SoundDevice civ3::engine::sound_input_static_construct() {
	return civ3::engine::sound_input_manager_construct(civ3::the_sound_input_manager());
}
uint32_t civ3::engine::sound_input_static_destroy() {
	return civ3::engine::sound_input_manager_destroy(civ3::the_sound_input_manager());
}
uint32_t civ3::engine::sound_input_register_exit() {
	return platform::lifetime::on_exit(&civ3::engine::sound_input_static_destroy);
}
uint32_t civ3::engine::sound_input_static_initialize() {
	civ3::engine::sound_input_manager_construct(civ3::the_sound_input_manager());
	return platform::lifetime::on_exit(&civ3::engine::sound_input_static_destroy);
}
