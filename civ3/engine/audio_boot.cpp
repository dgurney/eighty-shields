// Static sound managers are constructed before main and destroyed by atexit.
#include "civ3/engine/native/audio_boot.h"
#include "civ3/engine/native/audio.h"
#include "civ3/guest/code.h"
#include "civ3/guest/override.h"
#include "civ3/crt/host.h"

uint32_t civ3::engine::sound_wave_static_construct(rc::Cpu& c) {
	return civ3::direct<civ3::engine::sound_wave_manager_construct>(c,
		civ3::the_sound_wave_manager(c)).addr;
}
CIV3_ADAPTER(sound_wave_static_construct, civ3::engine::sound_wave_static_construct);
uint32_t civ3::engine::sound_wave_static_destroy(rc::Cpu& c) {
	return civ3::direct<civ3::engine::sound_wave_manager_destroy>(c, civ3::the_sound_wave_manager(c).addr);
}
CIV3_ADAPTER(sound_wave_static_destroy, civ3::engine::sound_wave_static_destroy);
uint32_t civ3::engine::sound_wave_register_exit(rc::Cpu& c) {
	return civ3::direct<civ3::crt::atexit>(c, civ3::Code<void()>(civ3::code_of<&civ3::engine::sound_wave_static_destroy>().addr));
}
CIV3_ADAPTER(sound_wave_register_exit, civ3::engine::sound_wave_register_exit);
uint32_t civ3::engine::sound_wave_static_initialize(rc::Cpu& c) {
	civ3::direct<civ3::engine::sound_wave_manager_construct>(c,
		civ3::the_sound_wave_manager(c));
	return civ3::direct<civ3::crt::atexit>(c, civ3::Code<void()>(civ3::code_of<&civ3::engine::sound_wave_static_destroy>().addr));
}
CIV3_ADAPTER(sound_wave_static_initialize, civ3::engine::sound_wave_static_initialize);
uint32_t civ3::engine::sound_midi_static_construct(rc::Cpu& c) {
	return civ3::direct<civ3::engine::sound_midi_manager_construct>(c, civ3::the_sound_midi_manager(c).addr);
}
CIV3_ADAPTER(sound_midi_static_construct, civ3::engine::sound_midi_static_construct);
uint32_t civ3::engine::sound_midi_static_destroy(rc::Cpu& c) {
	return civ3::direct<civ3::engine::sound_midi_manager_destroy>(c, civ3::the_sound_midi_manager(c).addr);
}
CIV3_ADAPTER(sound_midi_static_destroy, civ3::engine::sound_midi_static_destroy);
uint32_t civ3::engine::sound_midi_register_exit(rc::Cpu& c) {
	return civ3::direct<civ3::crt::atexit>(c, civ3::Code<void()>(civ3::code_of<&civ3::engine::sound_midi_static_destroy>().addr));
}
CIV3_ADAPTER(sound_midi_register_exit, civ3::engine::sound_midi_register_exit);
uint32_t civ3::engine::sound_midi_static_initialize(rc::Cpu& c) {
	civ3::direct<civ3::engine::sound_midi_manager_construct>(c, civ3::the_sound_midi_manager(c).addr);
	return civ3::direct<civ3::crt::atexit>(c, civ3::Code<void()>(civ3::code_of<&civ3::engine::sound_midi_static_destroy>().addr));
}
CIV3_ADAPTER(sound_midi_static_initialize, civ3::engine::sound_midi_static_initialize);
uint32_t civ3::engine::sound_input_static_construct(rc::Cpu& c) {
	return civ3::direct<civ3::engine::sound_input_manager_construct>(c, civ3::the_sound_input_manager(c).addr);
}
CIV3_ADAPTER(sound_input_static_construct, civ3::engine::sound_input_static_construct);
uint32_t civ3::engine::sound_input_static_destroy(rc::Cpu& c) {
	return civ3::direct<civ3::engine::sound_input_manager_destroy>(c, civ3::the_sound_input_manager(c).addr);
}
CIV3_ADAPTER(sound_input_static_destroy, civ3::engine::sound_input_static_destroy);
uint32_t civ3::engine::sound_input_register_exit(rc::Cpu& c) {
	return civ3::direct<civ3::crt::atexit>(c, civ3::Code<void()>(civ3::code_of<&civ3::engine::sound_input_static_destroy>().addr));
}
CIV3_ADAPTER(sound_input_register_exit, civ3::engine::sound_input_register_exit);
uint32_t civ3::engine::sound_input_static_initialize(rc::Cpu& c) {
	civ3::direct<civ3::engine::sound_input_manager_construct>(c, civ3::the_sound_input_manager(c).addr);
	return civ3::direct<civ3::crt::atexit>(c, civ3::Code<void()>(civ3::code_of<&civ3::engine::sound_input_static_destroy>().addr));
}
CIV3_ADAPTER(sound_input_static_initialize, civ3::engine::sound_input_static_initialize);
