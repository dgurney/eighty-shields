// Shared folded methods and the static playlist proxy's lifetime.
#include "civ3/engine/debug_trace.h"
#include "civ3/engine/biq_record_destruct.h"
#include "civ3/engine/native/audio_helpers.h"
#include "civ3/crt/runtime.h"
#include "civ3/engine/native/audio.h"
#include "civ3/engine/audio.h"
#include "civ3/guest/override.h"

CIV3_HAND_WRITTEN(sound_wave_construct);
CIV3_HAND_WRITTEN(sound_wave_destroy);
CIV3_HAND_WRITTEN(operator_delete);
CIV3_HAND_WRITTEN(sound_proxy_unload);

uint32_t civ3::engine::engine_noop_argument(rc::Cpu& c, uint32_t) { (void)c; return 0; }
CIV3_ADAPTER(engine_noop_argument, civ3::engine::engine_noop_argument);
uint32_t civ3::engine::engine_zero_argument(rc::Cpu& c, uint32_t) { (void)c; return 0; }
CIV3_ADAPTER(engine_zero_argument, civ3::engine::engine_zero_argument);
uint32_t civ3::engine::engine_zero(rc::Cpu&) { return 0; }
CIV3_ADAPTER(engine_zero, civ3::engine::engine_zero);
uint32_t civ3::engine::engine_method_zero(rc::Cpu&) { return 0; }
CIV3_ADAPTER(engine_method_zero, civ3::engine::engine_method_zero);
uint32_t civ3::engine::debug_trace(rc::Cpu&) { return 0; }
CIV3_ADAPTER(debug_trace, civ3::engine::debug_trace);
uint32_t civ3::engine::biq_record_destruct(rc::Cpu&) { return 0; }
CIV3_ADAPTER(biq_record_destruct, civ3::engine::biq_record_destruct);

uint32_t civ3::engine::sound_fade_parameters(rc::Cpu& c, uint32_t self, uint32_t duration, uint32_t target, uint32_t flags) {
	const uint32_t inner = civ3::SoundProxy(c, self).inner();
	return inner ? civ3::SoundProxy(c, inner).set_fade_parameters(c, duration, target, flags) : 0;
}
CIV3_ADAPTER(sound_fade_parameters, civ3::engine::sound_fade_parameters);
uint32_t civ3::engine::sound_amb_open(rc::Cpu& c, civ3::SoundProxy sound, uint32_t filename, uint32_t arg_1) {
	if (arg_1 & 1) sound.wave_flags() |= 2;
	return sound.load(c, filename);
}
CIV3_ADAPTER(sound_amb_open, civ3::engine::sound_amb_open);
uint32_t civ3::engine::sound_amb_release(rc::Cpu& c, uint32_t self) {
	civ3::direct<civ3::engine::sound_proxy_unload>(c, self);
	return 0;
}
CIV3_ADAPTER(sound_amb_release, civ3::engine::sound_amb_release);
uint32_t civ3::engine::sound_stream_set_external_position(rc::Cpu& c, uint32_t self, uint32_t position) {
	const uint32_t inner = civ3::SoundProxy(c, self).inner();
	if (inner) civ3::SoundProxy(c, inner).set_external_position(c, position);
	return 0;
}
CIV3_ADAPTER(sound_stream_set_external_position, civ3::engine::sound_stream_set_external_position);
uint32_t civ3::engine::sound_input_device_shutdown(rc::Cpu& c, const civ3::SoundDevice device) {
	const uint32_t inner = device.inner();
	if (inner) {
		civ3::SoundDevice(c, inner).shutdown_device(c);
		const auto destroy = civ3::sound_ordinal<uint32_t()>(c, 10);
		if (destroy) destroy(c);
		device.inner() = 0;
	}
	return 0;
}
CIV3_ADAPTER(sound_input_device_shutdown, civ3::engine::sound_input_device_shutdown);
civ3::SoundPlaylistProxy civ3::engine::sound_playlist_proxy_construct(rc::Cpu& c, const civ3::SoundPlaylistProxy playlist) {
	civ3::direct<civ3::engine::sound_wave_construct>(c, civ3::SoundProxy(c, playlist.addr));
	playlist.wave().vtable() = CIV3_VTABLE(sound_playlist_proxy_vtable);
	for (uint32_t i = 0; i < 40; ++i) playlist.tracks()[i] = 0;
	playlist.count() = 0;
	return playlist;
}
CIV3_ADAPTER(sound_playlist_proxy_construct, civ3::engine::sound_playlist_proxy_construct);
uint32_t civ3::engine::sound_playlist_proxy_destroy(rc::Cpu& c, const civ3::SoundPlaylistProxy playlist) {
	playlist.wave().vtable() = CIV3_VTABLE(sound_playlist_proxy_vtable);
	for (uint32_t i = 0; i < 40; ++i) {
		const uint32_t track = playlist.tracks()[i];
		if (track) {
			civ3::direct<civ3::crt::operator_delete>(c, track);
			playlist.tracks()[i] = 0;
		}
	}
	return civ3::direct<civ3::engine::sound_wave_destroy>(c, playlist.addr);
}
CIV3_ADAPTER(sound_playlist_proxy_destroy, civ3::engine::sound_playlist_proxy_destroy);
