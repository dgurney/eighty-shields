// Shared folded methods and the static playlist proxy's lifetime.
#include "civ3/engine/audio.h"
#include "civ3/engine/biq_record_destruct.h"
#include "civ3/guest/override.h"

CIV3_HAND_WRITTEN(sound_wave_construct);
CIV3_HAND_WRITTEN(sound_wave_destroy);
CIV3_HAND_WRITTEN(operator_delete);
CIV3_HAND_WRITTEN(sound_proxy_unload);

CIV3_STDCALL(engine_noop_argument, 1) { (void)c; return 0; }
CIV3_STDCALL(engine_zero_argument, 1) { (void)c; return 0; }
CIV3_CDECL(engine_zero) { (void)c; return 0; }
CIV3_CDECL(engine_method_zero) { (void)c; return 0; }
CIV3_CDECL(debug_trace) { (void)c; return 0; }
uint32_t civ3::engine::biq_record_destruct(rc::Cpu&) { return 0; }
CIV3_ADAPTER(biq_record_destruct, civ3::engine::biq_record_destruct);

CIV3_THISCALL(sound_fade_parameters, 3) {
	const uint32_t inner = civ3::SoundProxy(c, c.ecx).inner();
	return inner ? civ3::call_virtual(c, inner, 0x34, {A(0), A(1), A(2)}) : 0;
}
CIV3_THISCALL(sound_amb_open, 2) {
	const civ3::SoundProxy sound(c, c.ecx);
	if (A(1) & 1) sound.wave_flags() |= 2;
	return civ3::call_virtual(c, sound.addr, 0x10, {A(0)});
}
CIV3_THISCALL(sound_amb_release, 0) {
	civ3::call_method(c, civ3_sound_proxy_unload, c.ecx);
	return 0;
}
CIV3_THISCALL(sound_stream_set_external_position, 1) {
	const uint32_t inner = civ3::SoundProxy(c, c.ecx).inner();
	if (inner) civ3::call_virtual(c, inner, 0x130, {A(0)});
	return 0;
}
CIV3_THISCALL(sound_input_device_shutdown, 0) {
	const civ3::SoundDevice device(c, c.ecx);
	const uint32_t inner = device.inner();
	if (inner) {
		civ3::call_virtual(c, inner, 0x14);
		const uint32_t destroy = rc::rd32(c.mem, civ3::globals::sound_exports + 9 * 4);
		if (destroy) civ3::call_indirect(c, destroy);
		device.inner() = 0;
	}
	return 0;
}
CIV3_THISCALL(sound_playlist_proxy_construct, 0) {
	const civ3::SoundPlaylistProxy playlist(c, c.ecx);
	civ3::call_method(c, civ3_sound_wave_construct, playlist.addr);
	playlist.wave().vtable() = civ3::globals::sound_playlist_proxy_vtable;
	for (uint32_t i = 0; i < 40; ++i) playlist.tracks()[i] = 0;
	playlist.count() = 0;
	return playlist.addr;
}
CIV3_THISCALL(sound_playlist_proxy_destroy, 0) {
	const civ3::SoundPlaylistProxy playlist(c, c.ecx);
	playlist.wave().vtable() = civ3::globals::sound_playlist_proxy_vtable;
	for (uint32_t i = 0; i < 40; ++i) {
		const uint32_t track = playlist.tracks()[i];
		if (track) {
			civ3::call(c, civ3_operator_delete, {track});
			playlist.tracks()[i] = 0;
		}
	}
	return civ3::call_method(c, civ3_sound_wave_destroy, playlist.addr);
}
