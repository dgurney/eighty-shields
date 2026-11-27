// Shared folded methods and the static playlist proxy's lifetime.
#include "civ3/engine/debug_trace.h"
#include "civ3/engine/biq_record_destruct.h"
#include "civ3/engine/native/audio_helpers.h"
#include "civ3/crt/runtime.h"
#include "civ3/engine/native/audio.h"
#include "civ3/engine/audio.h"
#include "civ3/guest/override.h"

uint32_t civ3::engine::engine_noop_argument(Word) { return 0; }
uint32_t civ3::engine::engine_zero_argument(uint32_t) { return 0; }
uint32_t civ3::engine::engine_zero() { return 0; }
uint32_t civ3::engine::engine_method_zero() { return 0; }
uint32_t civ3::engine::debug_trace() { return 0; }
uint32_t civ3::engine::biq_record_destruct() { return 0; }
uint32_t civ3::engine::sound_fade_parameters(civ3::SoundProxy self, uint32_t target_volume, uint32_t start_volume, uint32_t duration) {
	const civ3::SoundProxy inner = *self.inner();
	return inner ? inner.set_fade_parameters(target_volume, start_volume, duration) : 0;
}
uint32_t civ3::engine::sound_amb_open(civ3::SoundProxy sound, gaddr<const char> filename, uint32_t flags) {
	if (flags & 1) sound.wave_flags() |= 2;
	return sound.load(filename);
}
uint32_t civ3::engine::sound_amb_release(SoundProxy self) {
	civ3::engine::sound_proxy_unload(self);
	return 0;
}
uint32_t civ3::engine::sound_stream_set_external_position(civ3::SoundProxy self, uint32_t position) {
	const civ3::SoundProxy inner = *self.inner();
	if (inner) inner.set_external_position(position);
	return 0;
}
uint32_t civ3::engine::sound_input_device_shutdown(const civ3::SoundDevice device) {
	namespace snd = platform::host::snd;
	if (device.device().get() != snd::Device::none) {
		snd::shutdown_device(device.device().get());
		snd::delete_device(device.device().get());
		device.device() = snd::Device::none;
	}
	return 0;
}
civ3::SoundPlaylistProxy civ3::engine::sound_playlist_proxy_construct(const civ3::SoundPlaylistProxy playlist) {
	civ3::engine::sound_wave_construct(playlist.as<civ3::SoundProxy>());
	playlist.wave().vtable() = CIV3_VTABLE(sound_playlist_proxy_vtable);
	for (uint32_t i = 0; i < 40; ++i) playlist.tracks()[i] = nullptr;
	playlist.count() = 0;
	return playlist;
}
uint32_t civ3::engine::sound_playlist_proxy_destroy(const civ3::SoundPlaylistProxy playlist) {
	playlist.wave().vtable() = CIV3_VTABLE(sound_playlist_proxy_vtable);
	for (uint32_t i = 0; i < 40; ++i) {
		const gaddr<char> track = playlist.tracks()[i];
		if (track) {
			civ3::crt::operator_delete(track);
			playlist.tracks()[i] = nullptr;
		}
	}
	return civ3::engine::sound_wave_destroy(playlist.as<civ3::SoundProxy>());
}
