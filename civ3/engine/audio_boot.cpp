// Static sound managers are constructed before main and destroyed by atexit.
#include "civ3/guest/override.h"

CIV3_HAND_WRITTEN(atexit);
CIV3_HAND_WRITTEN(sound_wave_manager_construct);
CIV3_HAND_WRITTEN(sound_wave_manager_destroy);
CIV3_HAND_WRITTEN(sound_midi_manager_construct);
CIV3_HAND_WRITTEN(sound_midi_manager_destroy);
CIV3_HAND_WRITTEN(sound_input_manager_construct);
CIV3_HAND_WRITTEN(sound_input_manager_destroy);

CIV3_CDECL(sound_wave_static_construct) {
	return civ3::call_method(c, civ3_sound_wave_manager_construct, civ3::globals::sound_wave_manager);
}
CIV3_CDECL(sound_wave_static_destroy) {
	return civ3::call_method(c, civ3_sound_wave_manager_destroy, civ3::globals::sound_wave_manager);
}
CIV3_CDECL(sound_wave_register_exit) {
	return civ3::call(c, civ3_atexit, {civ3::entries::sound_wave_static_destroy});
}
CIV3_CDECL(sound_wave_static_initialize) {
	civ3::call_method(c, civ3_sound_wave_manager_construct, civ3::globals::sound_wave_manager);
	return civ3::call(c, civ3_atexit, {civ3::entries::sound_wave_static_destroy});
}
CIV3_CDECL(sound_midi_static_construct) {
	return civ3::call_method(c, civ3_sound_midi_manager_construct, civ3::globals::sound_midi_manager);
}
CIV3_CDECL(sound_midi_static_destroy) {
	return civ3::call_method(c, civ3_sound_midi_manager_destroy, civ3::globals::sound_midi_manager);
}
CIV3_CDECL(sound_midi_register_exit) {
	return civ3::call(c, civ3_atexit, {civ3::entries::sound_midi_static_destroy});
}
CIV3_CDECL(sound_midi_static_initialize) {
	civ3::call_method(c, civ3_sound_midi_manager_construct, civ3::globals::sound_midi_manager);
	return civ3::call(c, civ3_atexit, {civ3::entries::sound_midi_static_destroy});
}
CIV3_CDECL(sound_input_static_construct) {
	return civ3::call_method(c, civ3_sound_input_manager_construct, civ3::globals::sound_input_manager);
}
CIV3_CDECL(sound_input_static_destroy) {
	return civ3::call_method(c, civ3_sound_input_manager_destroy, civ3::globals::sound_input_manager);
}
CIV3_CDECL(sound_input_register_exit) {
	return civ3::call(c, civ3_atexit, {civ3::entries::sound_input_static_destroy});
}
CIV3_CDECL(sound_input_static_initialize) {
	civ3::call_method(c, civ3_sound_input_manager_construct, civ3::globals::sound_input_manager);
	return civ3::call(c, civ3_atexit, {civ3::entries::sound_input_static_destroy});
}
