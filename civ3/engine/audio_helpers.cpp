// Shared folded methods and the static playlist proxy's lifetime.
#include "civ3/engine/debug_trace.h"
#include "civ3/engine/biq_record_destruct.h"
#include "civ3/engine/native/audio_helpers.h"
#include "civ3/crt/runtime.h"
#include "civ3/engine/native/audio.h"
#include "civ3/engine/audio.h"
#include "civ3/guest/override.h"


uint32_t civ3::engine::engine_noop_argument(rc::Cpu& c, Word) { (void)c; return 0; }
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

uint32_t civ3::engine::sound_fade_parameters(rc::Cpu& c, civ3::SoundProxy self, uint32_t target_volume, uint32_t start_volume, uint32_t duration) {
	const civ3::SoundProxy inner = *self.inner();
	return inner ? inner.set_fade_parameters(c, target_volume, start_volume, duration) : 0;
}
CIV3_ADAPTER(sound_fade_parameters, civ3::engine::sound_fade_parameters);
uint32_t civ3::engine::sound_amb_open(rc::Cpu& c, civ3::SoundProxy sound, gaddr<const char> filename, uint32_t flags) {
	if (flags & 1) sound.wave_flags() |= 2;
	return sound.load(c, filename);
}
CIV3_ADAPTER(sound_amb_open, civ3::engine::sound_amb_open);
uint32_t civ3::engine::sound_amb_release(rc::Cpu& c, SoundProxy self) {
	civ3::direct<civ3::engine::sound_proxy_unload>(c, self);
	return 0;
}
CIV3_ADAPTER(sound_amb_release, civ3::engine::sound_amb_release);
uint32_t civ3::engine::sound_stream_set_external_position(rc::Cpu& c, civ3::SoundProxy self, uint32_t position) {
	const civ3::SoundProxy inner = *self.inner();
	if (inner) inner.set_external_position(c, position);
	return 0;
}
CIV3_ADAPTER(sound_stream_set_external_position, civ3::engine::sound_stream_set_external_position);
uint32_t civ3::engine::sound_input_device_shutdown(rc::Cpu&, const civ3::SoundDevice device) {
	namespace snd = platform::host::snd;
	if (device.device().get() != snd::Device::none) {
		snd::shutdown_device(device.device().get());
		snd::delete_device(device.device().get());
		device.device() = snd::Device::none;
	}
	return 0;
}
CIV3_ADAPTER(sound_input_device_shutdown, civ3::engine::sound_input_device_shutdown);
civ3::SoundPlaylistProxy civ3::engine::sound_playlist_proxy_construct(rc::Cpu& c, const civ3::SoundPlaylistProxy playlist) {
	civ3::direct<civ3::engine::sound_wave_construct>(c, playlist.as<civ3::SoundProxy>());
	playlist.wave().vtable() = CIV3_VTABLE(sound_playlist_proxy_vtable);
	for (uint32_t i = 0; i < 40; ++i) playlist.tracks()[i] = nullptr;
	playlist.count() = 0;
	return playlist;
}
CIV3_ADAPTER(sound_playlist_proxy_construct, civ3::engine::sound_playlist_proxy_construct);
uint32_t civ3::engine::sound_playlist_proxy_destroy(rc::Cpu& c, const civ3::SoundPlaylistProxy playlist) {
	playlist.wave().vtable() = CIV3_VTABLE(sound_playlist_proxy_vtable);
	for (uint32_t i = 0; i < 40; ++i) {
		const gaddr<char> track = playlist.tracks()[i];
		if (track) {
			civ3::direct<civ3::crt::operator_delete>(c, track);
			playlist.tracks()[i] = nullptr;
		}
	}
	return civ3::direct<civ3::engine::sound_wave_destroy>(c, playlist.as<civ3::SoundProxy>());
}
CIV3_ADAPTER(sound_playlist_proxy_destroy, civ3::engine::sound_playlist_proxy_destroy);
