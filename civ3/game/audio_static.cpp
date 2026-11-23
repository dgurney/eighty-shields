// The static sound headers and their CRT exit registrations. What the
// destructors return no caller reads (overrides.toml).
#include "civ3/crt/runtime.h"
#include "civ3/guest/override.h"

CIV3_HAND_WRITTEN(atexit);
CIV3_HAND_WRITTEN(sound_wave_construct);
CIV3_HAND_WRITTEN(sound_wave_destroy);
CIV3_HAND_WRITTEN(sound_playlist_proxy_construct);
CIV3_HAND_WRITTEN(sound_playlist_proxy_destroy);

CIV3_CDECL(unused_playlist_initialize) {
	civ3::call_method(c, civ3_sound_playlist_proxy_construct, civ3::globals::unused_playlist_proxy);
	return civ3::call(c, civ3_atexit, {civ3::entries::unused_playlist_destroy});
}
CIV3_CDECL(unused_playlist_destroy) {
	return civ3::call_method(c, civ3_sound_playlist_proxy_destroy, civ3::globals::unused_playlist_proxy);
}

CIV3_CDECL(menu_sound_initialize) {
	civ3::call_method(c, civ3_sound_wave_construct, civ3::globals::menu_music);
	return civ3::call(c, civ3_atexit, {civ3::entries::menu_sound_destroy});
}
CIV3_CDECL(menu_sound_destroy) {
	return civ3::call_method(c, civ3_sound_wave_destroy, civ3::globals::menu_music);
}

CIV3_CDECL(credits_sound_initialize) {
	civ3::call_method(c, civ3_sound_wave_construct, civ3::globals::credits_music);
	return civ3::call(c, civ3_atexit, {civ3::entries::credits_sound_destroy});
}
CIV3_CDECL(credits_sound_destroy) {
	return civ3::call_method(c, civ3_sound_wave_destroy, civ3::globals::credits_music);
}

CIV3_CDECL(unit_sounds_initialize) {
	civ3::direct<civ3::crt::eh_vector_constructor_iterator>(c, civ3::gaddr<void>{civ3::globals::unit_sounds}, 0x6c, 5,
		civ3::entries::sound_wave_construct, civ3::entries::sound_wave_destroy);
	return civ3::call(c, civ3_atexit, {civ3::entries::unit_sounds_destroy});
}
CIV3_CDECL(unit_sounds_destroy) {
	civ3::direct<civ3::crt::eh_vector_destructor_iterator>(c, civ3::gaddr<void>{civ3::globals::unit_sounds}, 0x6c, 5,
		civ3::entries::sound_wave_destroy);
	return 0;
}

CIV3_CDECL(interface_sounds_initialize) {
	civ3::direct<civ3::crt::eh_vector_constructor_iterator>(c, civ3::gaddr<void>{civ3::globals::interface_sounds}, 0x6c, 63,
		civ3::entries::sound_wave_construct, civ3::entries::sound_wave_destroy);
	return civ3::call(c, civ3_atexit, {civ3::entries::interface_sounds_destroy});
}
CIV3_CDECL(interface_sounds_destroy) {
	civ3::direct<civ3::crt::eh_vector_destructor_iterator>(c, civ3::gaddr<void>{civ3::globals::interface_sounds}, 0x6c, 63,
		civ3::entries::sound_wave_destroy);
	return 0;
}

CIV3_CDECL(diplomacy_sounds_initialize) {
	civ3::direct<civ3::crt::eh_vector_constructor_iterator>(c, civ3::gaddr<void>{civ3::globals::diplomacy_sounds}, 0x6c, 3,
		civ3::entries::sound_wave_construct, civ3::entries::sound_wave_destroy);
	return civ3::call(c, civ3_atexit, {civ3::entries::diplomacy_sounds_destroy});
}
CIV3_CDECL(diplomacy_sounds_destroy) {
	civ3::direct<civ3::crt::eh_vector_destructor_iterator>(c, civ3::gaddr<void>{civ3::globals::diplomacy_sounds}, 0x6c, 3,
		civ3::entries::sound_wave_destroy);
	return 0;
}

CIV3_CDECL(button_hover_sound_initialize) {
	civ3::call_method(c, civ3_sound_wave_construct, civ3::globals::button_hover_sound);
	return civ3::call(c, civ3_atexit, {civ3::entries::button_hover_sound_destroy});
}
CIV3_CDECL(button_hover_sound_destroy) {
	return civ3::call_method(c, civ3_sound_wave_destroy, civ3::globals::button_hover_sound);
}

CIV3_CDECL(ok_click_sound_initialize) {
	civ3::call_method(c, civ3_sound_wave_construct, civ3::globals::ok_click_sound);
	return civ3::call(c, civ3_atexit, {civ3::entries::ok_click_sound_destroy});
}
CIV3_CDECL(ok_click_sound_destroy) {
	return civ3::call_method(c, civ3_sound_wave_destroy, civ3::globals::ok_click_sound);
}

CIV3_CDECL(diplomacy_sound_initialize) {
	civ3::call_method(c, civ3_sound_wave_construct, civ3::globals::diplomacy_music);
	return civ3::call(c, civ3_atexit, {civ3::entries::diplomacy_sound_destroy});
}
CIV3_CDECL(diplomacy_sound_destroy) {
	return civ3::call_method(c, civ3_sound_wave_destroy, civ3::globals::diplomacy_music);
}

CIV3_CDECL(title_sound_initialize) {
	civ3::call_method(c, civ3_sound_wave_construct, civ3::globals::title_music);
	return civ3::call(c, civ3_atexit, {civ3::entries::title_sound_destroy});
}
CIV3_CDECL(title_sound_destroy) {
	return civ3::call_method(c, civ3_sound_wave_destroy, civ3::globals::title_music);
}

