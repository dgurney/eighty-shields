// Shared folded methods and the static playlist proxy's lifetime.
#include "civ3/engine/debug_trace.h"
#include "civ3/engine/biq_record_destruct.h"
#include "civ3/engine/audio.h"
#include "civ3/crt/runtime.h"
#include "civ3/guest/override.h"

uint32_t civ3::engine::engine_noop_argument(Word) { return 0; }
uint32_t civ3::engine::engine_zero_argument(uint32_t) { return 0; }
uint32_t civ3::engine::engine_zero() { return 0; }
uint32_t civ3::engine::engine_method_zero() { return 0; }
uint32_t civ3::engine::debug_trace() { return 0; }
uint32_t civ3::engine::biq_record_destruct() { return 0; }
uint32_t civ3::SoundProxy::fade(uint32_t target_volume, uint32_t start_volume, uint32_t duration) {
	SoundProxy* self = this;
	civ3::SoundProxy* inner = self->inner;
	return inner ? inner->library_sound().fade(target_volume, start_volume, duration) : 0;
}
uint32_t civ3::SoundAmb::open_amb_file(const char* filename, uint32_t flags) {
	SoundProxy* sound = this;
	if (flags & 1) sound->wave_flags |= 2;
	return sound->load(filename);
}
uint32_t civ3::SoundAmb::unload() {
	SoundProxy* self = this;
	self->SoundProxy::unload();
	return 0;
}
uint32_t civ3::SoundStream::set_external_position(uint32_t position) {
	SoundProxy* self = this;
	civ3::SoundProxy* inner = self->inner;
	if (inner) inner->library_sound().set_frame(position);
	return 0;
}
uint32_t civ3::SoundInputManager::shutdown_device() {
	SoundDevice* device = this;
	namespace audio = platform::audio;
	if (device->device != audio::Device::none) {
		audio::shutdown_device(device->device);
		audio::delete_device(device->device);
		device->device = audio::Device::none;
	}
	return 0;
}
// The playlist: a wave, no tracks.
civ3::SoundPlaylistProxy::SoundPlaylistProxy() {
	for (uint32_t i = 0; i < 40; ++i) tracks[i] = nullptr;
	count = 0;
}
civ3::SoundPlaylistProxy* civ3::engine::sound_playlist_proxy_construct(civ3::SoundPlaylistProxy* playlist) { return new (playlist) SoundPlaylistProxy; }
uint32_t civ3::SoundPlaylistProxy::destroy() {
	SoundPlaylistProxy* playlist = this;
	for (uint32_t i = 0; i < 40; ++i) {
		char* const track = playlist->tracks[i];
		if (track) {
			civ3::crt::operator_delete(track);
			playlist->tracks[i] = nullptr;
		}
	}
	return civ3::engine::sound_wave_destroy(static_cast<civ3::SoundProxy*>(playlist));
}
