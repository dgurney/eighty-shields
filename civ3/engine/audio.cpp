// Exe-side sound proxies and channel policy.
#include "civ3/engine/state.h"
#include "civ3/engine/audio.h"
#include "civ3/crt/runtime.h"
#include "civ3/guest/override.h"
#include "civ3/text.h"
#include "platform/audio.h"

#include <memory>
#include "platform/timer.h"

#include <algorithm>
#include <cstring>
#include <utility>

namespace {
namespace audio = platform::audio;
using audio::Device;
using civ3::SoundProxy;
using civ3::SoundDevice;
using civ3::SoundChannel;
using civ3::SoundMember;

CIV3_GLOBAL(sound_first, sound_first, SoundProxy*);
CIV3_GLOBAL(sound_last, sound_last, SoundProxy*);
CIV3_GLOBAL(sound_initialized, sound_initialized, uint32_t);
CIV3_GLOBAL(sound_module, sound_module, uint32_t);
// A block of the heap freed: a copy of a name, or an object of the sound's.
void release(const void* p) {
	civ3::crt::operator_delete(const_cast<void*>(p));
}
char* duplicate(const char* text) {
	const uint32_t n = static_cast<uint32_t>(std::strlen(text)) + 1;
	char* const out = static_cast<char*>(civ3::crt::operator_new(n));
	std::memcpy(out, text, n);
	return out;
}
audio::Sound& inner_of(SoundProxy* proxy) { return proxy->inner->library_sound(); }
template <auto Method, class... Args>
uint32_t forward(SoundProxy* proxy, uint32_t absent, Args... args) {
	SoundProxy* inner(proxy->inner);
	return inner ? (inner->library_sound().*Method)(args...) : absent;
}
void unlink(SoundProxy* sound, bool clear_owned) {
	if (!(sound->flags & 2)) return;
	SoundProxy* before = sound->previous, *after = sound->next;
	if (before) before->next = after;
	else sound_first() = after;
	if (after) after->previous = before;
	else sound_last() = before;
	sound->previous = 0;
	sound->next = 0;
	sound->flags &= clear_owned ? ~0x202u : ~2u;
}
uint32_t scaled_volume(uint32_t volume, uint32_t channel) {
	const double fraction = static_cast<double>(static_cast<int32_t>(volume)) * (1.0 / 127.0);
	const uint32_t channel_volume = civ3::the_sound_wave_manager().channel(channel)->volume;
	return static_cast<uint32_t>(civ3::ftol(fraction * static_cast<double>(channel_volume)));
}
void apply_volume(SoundProxy* sound) {
	if (sound->sound_type() == 8) {
		const uint32_t channel = sound->channel;
		const uint32_t volume = channel < 16 ? scaled_volume(static_cast<uint32_t>(sound->volume), channel) :
			static_cast<uint32_t>(sound->volume);
		static_cast<civ3::SoundPlaylist*>(sound)->set_music_volume(volume);
	} else sound->set_volume(static_cast<uint32_t>(sound->volume));
}
template<class F> void members(SoundChannel* channel, F visit) {
	channel->cursor = channel->first;
	while (SoundMember* at = channel->cursor) {
		SoundMember* member = at;
		SoundProxy* sound = member->sound;
		if (!sound) break;
		visit(sound);
		SoundMember* current = channel->cursor;
		if (!current) break;
		channel->cursor = current->next;
	}
}
}

uint32_t civ3::SoundDevice::mixer_set_volume(uint32_t index, uint32_t volume) {
	SoundDevice* self = this;
	if (index >= 16 || volume > 127) return 10;
	SoundChannel* channel = self->channel(index);
	channel->volume = volume;
	members(channel, [&](SoundProxy* sound) { apply_volume(sound); });
	return 0;
}
uint32_t civ3::SoundDevice::mixer_enable(uint32_t index) {
	SoundDevice* self = this;
	if (index >= 16) return 10;
	SoundChannel* channel = self->channel(index);
	if (!channel->enabled) {
		members(channel, [&](SoundProxy* sound) { sound->load(sound->filename); });
		channel->enabled = 1;
	}
	return 0;
}
uint32_t civ3::SoundDevice::mixer_pause(uint32_t index) {
	SoundDevice* self = this;
	if (index >= 16) return 10;
	SoundChannel* channel = self->channel(index);
	members(channel, [&](SoundProxy* sound) { sound->stop(); });
	channel->paused = 1;
	return 0;
}
uint32_t civ3::SoundDevice::mixer_unpause(uint32_t index) {
	SoundDevice* self = this;
	if (index >= 16) return 10;
	self->channel(index)->paused = 0;
	return 0;
}
uint32_t civ3::SoundDevice::mixer_disable(uint32_t index) {
	SoundDevice* self = this;
	if (index >= 16) return 10;
	SoundChannel* channel = self->channel(index);
	if (channel->enabled) {
		members(channel, [&](SoundProxy* sound) {
			if (sound->sound_type() == 8) sound->stop();
			else sound->unload();
		});
		channel->enabled = 0;
	}
	return 0;
}
uint32_t civ3::SoundDevice::mixer_disabled(uint32_t index) {
	SoundDevice* self = this;
	return index >= 16 || !self->channel(index)->enabled;
}
uint32_t civ3::SoundDevice::mixer_paused(uint32_t index) {
	SoundDevice* self = this;
	return index >= 16 || self->channel(index)->paused;
}
uint32_t civ3::engine::sound_unlink_owned(SoundProxy* proxy) {
	if (!proxy) return 10;
	unlink(proxy, true);
	return 0;
}
uint32_t civ3::SoundProxy::unlink_loaded_sound() {
	SoundProxy* sound = this;
	unlink(sound, false);
	return 0;
}
uint32_t civ3::SoundProxy::set_type(uint32_t type) {
	SoundProxy* sound = this;
	sound->type = type;
	uint32_t bits = 0;
	switch (type) {
	case 1: bits = 4; break;
	case 2: bits = 8; break;
	case 4: bits = 0x10; break;
	case 5: bits = 0x28; break;
	case 6: bits = 0x100; break;
	case 7: bits = 0x80; break;
	}
	sound->flags |= bits;
	return 0;
}
uint32_t civ3::SoundProxy::is_playing() {
	SoundProxy* self = this;
	return forward<&audio::Sound::is_playing>(self, 0);
}
uint32_t civ3::SoundProxy::stop() {
	SoundProxy* self = this;
	return forward<&audio::Sound::stop>(self, 0x14);
}
uint32_t civ3::SoundProxy::set_fade_duration(uint32_t duration) {
	SoundProxy* sound = this;
	if (!duration) return 10;
	sound->fade_time = duration;
	forward<&audio::Sound::set_fade_time>(sound, 0, duration);
	return 0;
}
uint32_t civ3::SoundProxy::fade_out(uint32_t duration) {
	SoundProxy* self = this;
	if (!self->set_fade_duration(duration)) return self->start_fade();
	return 0;
}
uint32_t civ3::SoundProxy::fade_in(uint32_t duration) {
	SoundProxy* self = this;
	if (!self->set_fade_up_duration(duration)) return self->start_fade();
	return 0;
}
uint32_t civ3::SoundProxy::set_pan(uint32_t requested_pan) {
	SoundProxy* sound = this;
	const int32_t pan = std::clamp(static_cast<int32_t>(requested_pan), -64, 63);
	sound->pan = pan;
	return forward<&audio::Sound::set_pan>(sound, 0, static_cast<uint32_t>(pan));
}
uint32_t civ3::SoundProxy::set_pitch(uint32_t requested_pitch) {
	SoundProxy* sound = this;
	const int32_t pitch = std::clamp(static_cast<int32_t>(requested_pitch), -1200, 1200);
	sound->pitch = pitch;
	forward<&audio::Sound::set_pitch>(sound, 0, static_cast<uint32_t>(pitch));
	return 0;
}
uint32_t civ3::SoundProxy::set_frequency(uint32_t frequency) {
	SoundProxy* self = this;
	self->frequency = frequency;
	return forward<&audio::Sound::set_frequency>(self, 0x14, frequency);
}
uint32_t civ3::SoundProxy::set_filename(const char* filename) {
	SoundProxy* sound = this;
	if (!filename) return 10;
	const char* const old = sound->filename;
	if (old) release(old);
	sound->filename = duplicate(filename);
	return 0;
}
uint32_t civ3::SoundProxy::set_stream_position(uint32_t position) {
	SoundProxy* sound = this;
	SoundProxy* inner = sound->inner;
	if (inner) inner->pitch = static_cast<int32_t>(position);
	sound->pitch = static_cast<int32_t>(position);
	return 0;
}
uint32_t civ3::SoundProxy::set_stream_loop(uint32_t loop) {
	SoundProxy* self = this;
	do {
		SoundProxy* sound = self;
		sound->wave_flags_byte() = static_cast<uint8_t>((sound->wave_flags_byte() & ~1u) | (loop & 1));
		self = sound->inner;
	} while (self);
	return 0;
}
uint32_t civ3::SoundProxy::playlist_set_volume(uint32_t requested_volume) {
	SoundProxy* sound = this;
	const uint32_t channel = sound->channel;
	const uint32_t volume = channel < 16 ? scaled_volume(requested_volume, channel) : requested_volume;
	return static_cast<civ3::SoundPlaylist*>(sound)->set_music_volume(volume);
}
uint32_t civ3::SoundProxy::stream_set_volume(uint32_t requested_volume) {
	SoundProxy* sound = this;
	const uint32_t volume = requested_volume & 127;
	sound->volume = static_cast<int32_t>(volume);
	const uint32_t channel = sound->channel;
	const uint32_t scaled = channel < 16 ? scaled_volume(volume, channel) : volume;
	return forward<&audio::Sound::set_volume>(sound, 0, scaled);
}
uint32_t civ3::SoundStream::play() {
	SoundProxy* sound = this;
	const uint32_t channel = sound->channel;
	if (channel < 16 && civ3::the_sound_wave_manager().channel(channel)->paused) return 0x14;
	return forward<&audio::Sound::play>(sound, 0x14);
}
uint32_t civ3::SoundWave::playback_flags() {
	SoundProxy* sound = this;
	uint32_t flags = forward<&audio::Sound::flags>(sound, 0);
	if (sound->loop) flags |= 2;
	const uint32_t wave_flags = sound->wave_flags;
	if (wave_flags & 1) flags |= 1;
	if (wave_flags & 8) flags |= 0x40;
	if (wave_flags & 2) flags |= 4;
	if (wave_flags & 4) flags |= 0x10;
	if (wave_flags & 0x10) flags |= 0x80;
	if (wave_flags & 0x20) flags |= 0x100;
	return flags;
}
uint32_t civ3::SoundProxy::link_loaded_sound() {
	SoundProxy* sound = this;
	if (!sound->next && !sound->previous) {
		SoundProxy* last = static_cast<SoundProxy*>(sound_last());
		sound->previous = last;
		if (last) last->next = sound;
		else sound_first() = sound;
		sound_last() = sound;
		sound->next = 0;
		sound->flags |= 2;
	}
	return 0;
}
uint32_t civ3::SoundProxy::loaded() {
	SoundProxy* self = this;
	return (self->flags & 1) ? 0xffffffffu : 0;
}
uint32_t civ3::SoundProxy::set_volume(uint32_t requested_volume) {
	SoundProxy* sound = this;
	uint32_t volume = requested_volume & 127;
	sound->volume = static_cast<int32_t>(volume);
	const uint32_t channel = sound->channel;
	if (channel < 16) volume = scaled_volume(volume, channel);
	// This base proxy stores the scaled volume a second time. The stream
	// override above deliberately retains the unscaled value instead.
	sound->volume = static_cast<int32_t>(volume & 127);
	return forward<&audio::Sound::set_volume>(sound, 0, volume);
}
uint32_t civ3::SoundProxy::set_loop(uint32_t loop) {
	SoundProxy* self = this;
	self->loop = loop;
	return forward<&audio::Sound::set_loop>(self, 0, loop);
}
uint32_t civ3::SoundProxy::set_start_delay(uint32_t delay) {
	SoundProxy* self = this;
	// Original sound.dll slot 19 (0x1005b84c) reaches the wave delay store at 0x1003c374.
	self->delay = delay;
	return forward<&audio::Sound::set_start_delay>(self, 0, delay);
}
uint32_t civ3::SoundProxy::set_fade_up_duration(uint32_t duration) {
	SoundProxy* self = this;
	if (!duration) return 10;
	self->fade_time = duration;
	forward<&audio::Sound::set_fade_up_time>(self, 0, duration);
	return 0;
}
uint32_t civ3::SoundProxy::start_fade() {
	SoundProxy* sound = this;
	return sound->fade_time ? forward<&audio::Sound::start_fade>(sound, 0x13) : 0x13;
}
uint32_t civ3::SoundProxy::set_flags(const uint32_t flags) {
	SoundProxy* sound = this;
	if (flags & 2) sound->loop = 1;
	if (flags & 1) sound->wave_flags |= 1;
	if (flags & 4) sound->wave_flags |= 2;
	if (flags & 0x40) sound->wave_flags |= 8;
	if (flags & 0x80) sound->wave_flags |= 0x10;
	if (!(flags & 4) && (flags & 0x10)) sound->wave_flags |= 4;
	if (!(flags & 4) && (flags & 0x100)) sound->wave_flags |= 0x20;
	if (flags & 0x400) sound->wave_flags |= 0x40;
	forward<&audio::Sound::set_flags>(sound, 0, flags);
	return 0;
}
// The device: no id, full volume, no device.
civ3::SoundDevice::SoundDevice() {
	SoundDevice* device = this;
	device->device_id = 0;
	device->volume = 127;
	device->reserved_c = 0;
	device->reserved_10 = 0;
	device->device = Device::none;
	device->reserved_18 = 0;
	device->reserved_1c = 0;
}
// The sound's base: full volume, centred, no properties, no loop.
civ3::SoundBase::SoundBase() {
	SoundBase* sound = this;
	sound->volume = 127;
	sound->pan = 0;
	for (uint32_t i = 0; i < 9; ++i) sound->properties[i] = 0;
	sound->loop = 0;
}
// The proxy: unlinked, no inner sound or file, a second's fade.
civ3::SoundProxy::SoundProxy() {
	SoundProxy* sound = this;
	sound->previous = 0;
	sound->next = 0;
	sound->inner = nullptr;
	sound->filename = nullptr;
	sound->flags = 0;
	sound->fade_time = 1000;
	sound->type = 0;
}
namespace {
uint32_t device_create(SoundDevice* device, Device kind) {
	if (device->device != Device::none) return 12;
	if (!sound_module()) return 0x14;
	const uint32_t error = audio::create_device(kind);
	if (!error) device->device = kind;
	return error;
}
uint32_t device_delete(SoundDevice* device) {
	const Device kind = device->device;
	if (kind == Device::none || !sound_module()) return 0x14;
	audio::delete_device(kind);
	device->device = Device::none;
	return 0;
}
uint32_t initialize_device(SoundDevice* device, Device kind) {
	const uint32_t error = device_create(device, kind);
	if (error) return error;
	const uint32_t result = audio::initialize_device(kind);
	if (result) device_delete(device);
	return result;
}
uint32_t shutdown_device(SoundDevice* device) {
	const Device kind = device->device;
	if (kind != Device::none) {
		audio::shutdown_device(kind);
		device_delete(device);
	}
	return 0;
}
}
civ3::SoundDevice* civ3::engine::sound_device_construct(SoundDevice* self) { return new (self) SoundDevice; }
// The wave manager: its device, then its 16 channels.
civ3::SoundWaveManager::SoundWaveManager() {
	civ3::crt::eh_vector_constructor_iterator(channel(0), sizeof(civ3::SoundChannel), 16, &civ3::engine::sound_channel_construct, &civ3::engine::sound_channel_destroy);
	reserved_20 = 0;
}
civ3::SoundMidiManager::SoundMidiManager() {}
civ3::SoundInputManager::SoundInputManager() {}
civ3::SoundDevice* civ3::engine::sound_wave_manager_construct(civ3::SoundDevice* device) { return new (device) SoundWaveManager; }
civ3::SoundDevice* civ3::engine::sound_midi_manager_construct(SoundDevice* self) { return new (self) SoundMidiManager; }
civ3::SoundDevice* civ3::engine::sound_input_manager_construct(SoundDevice* self) { return new (self) SoundInputManager; }
civ3::SoundChannel* civ3::engine::sound_channel_construct(civ3::SoundChannel* channel) {
	new (channel) SoundChannel;
	channel->first = channel->last = channel->cursor = 0;
	channel->count = 0;
	channel->volume = 127;
	channel->enabled = 1;
	return channel;
}
civ3::SoundProxy* civ3::engine::sound_base_construct(SoundProxy* self) {
	new (self) SoundBase;
	return self;
}
civ3::SoundProxy* civ3::engine::sound_proxy_construct(SoundProxy* self) { return new (self) SoundProxy; }
// The wave: no flags of its own, a wave's type, no pitch, a frequency of 1,
// no channel, length or play.
civ3::SoundWave::SoundWave() {
	wave_flags = 0;
	flags |= 4;
	type = 1;
	pitch = 0;
	frequency = 0x3f800000;
	channel = 16;
	length = 0;
	played_at = 0;
}
civ3::SoundProxy* civ3::engine::sound_wave_construct(civ3::SoundProxy* sound) { return new (sound) SoundWave; }
// The stream: streamed, no pitch.
civ3::SoundStream::SoundStream() {
	wave_flags_byte() = 1;
	flags |= 8;
	pitch = 0;
}
civ3::SoundProxy* civ3::engine::sound_stream_construct(civ3::SoundProxy* sound) { return new (sound) SoundStream; }
// The AMB set: streamed, no pitch, its flags and type.
civ3::SoundAmb::SoundAmb() {
	wave_flags_byte() = 1;
	pitch = 0;
	flags = 0x28;
	type = 5;
}
civ3::SoundProxy* civ3::engine::sound_amb_construct(civ3::SoundProxy* sound) { return new (sound) SoundAmb; }
uint32_t civ3::SoundWaveManager::create_device(uint32_t) {
	SoundDevice* self = this;
	return device_create(self, Device::wave);
}
uint32_t civ3::SoundWaveManager::delete_device() {
	SoundDevice* self = this;
	return ::device_delete(self);
}
uint32_t civ3::SoundDevice::midi_device_create(uint32_t) {
	SoundDevice* self = this;
	return device_create(self, Device::midi);
}
uint32_t civ3::SoundDevice::midi_device_delete() {
	SoundDevice* self = this;
	return ::device_delete(self);
}
uint32_t civ3::SoundWaveManager::initialize_device(uint32_t, uint32_t flags) {
	SoundDevice* self = this;
	const uint32_t error = self->create_device(flags);
	if (error) return error;
	const uint32_t result = audio::initialize_device(self->device);
	if (result) self->delete_device();
	return result;
}
uint32_t civ3::SoundMidiManager::initialize_device(uint32_t, uint32_t) {
	SoundDevice* self = this;
	return ::initialize_device(self, Device::midi);
}
uint32_t civ3::SoundWaveManager::shutdown_device() {
	SoundDevice* self = this;
	return ::shutdown_device(self);
}
uint32_t civ3::SoundMidiManager::shutdown_device() {
	SoundDevice* self = this;
	return ::shutdown_device(self);
}
void* civ3::SoundDevice::wave_device_direct_sound() {
	// The software mixer has no DirectSound interface.
	return nullptr;
}
uint32_t civ3::engine::sound_member_add(void* self, SoundProxy* sound) {
	// This method starts at the channel's list header, eight bytes in.
	SoundChannel* channel = static_cast<SoundChannel*>(static_cast<SoundMemberList*>(self));
	SoundMember* at = static_cast<SoundMember*>(civ3::crt::operator_new(sizeof(civ3::SoundMember)));
	SoundMember* member = at;
	member->previous = 0;
	member->next = 0;
	member->sound = sound;
	SoundMember* last = channel->last;
	if (last) {
		last->next = at;
		member->previous = last;
	} else channel->first = at;
	channel->last = at;
	channel->count += 1;
	return static_cast<uint32_t>(channel->count);
}
uint32_t civ3::SoundDevice::mixer_add(uint32_t index, civ3::SoundProxy* sound) {
	SoundDevice* self = this;
	if (index >= 16 || !sound) return 10;
	SoundChannel* channel = self->channel(index);
	SoundMember* at = static_cast<SoundMember*>(civ3::crt::operator_new(sizeof(civ3::SoundMember)));
	SoundMember* member = at;
	member->previous = channel->last;
	member->next = 0;
	member->sound = sound;
	SoundMember* last = channel->last;
	if (last) last->next = at;
	else channel->first = at;
	channel->last = at;
	channel->count += 1;
	sound->channel = index;
	apply_volume(sound);
	return 0;
}
uint32_t civ3::SoundDevice::mixer_remove(civ3::SoundProxy* sound) {
	SoundDevice* self = this;
	if (!sound) return 10;
	const uint32_t index = sound->channel;
	if (index >= 16) return 10;
	SoundChannel* channel = self->channel(index);
	SoundMember* at = channel->first;
	while (at && at->sound != sound) at = at->next;
	if (at) {
		SoundMember* member = at;
		SoundMember* before = member->previous, *after = member->next;
		if (before) before->next = after;
		else channel->first = after;
		if (after) after->previous = before;
		else channel->last = before;
		channel->cursor = after;
		release(at);
		channel->count -= 1;
	}
	sound->channel = 16;
	return 0;
}
namespace {
}

// The playlist is the one library object the game calls through its vtable:
// it is map music (map_music, map_music_previous) and a member of mixer
// channel 0, where the mixer's handlers dispatch on proxies and the playlist
// alike. The original's dispatches on it reach these slots and no others:
//   +0x10 load: SoundDevice::mixer_enable's member walk (0x005f9380).
//   +0x1c play: map_music_next_track (0x00535d80), AudioPreferences::enable_music (0x00588ec0).
//   +0x20 stop: SoundDevice::mixer_pause (0x005f93f0), SoundDevice::mixer_disable
//     (0x005f9480), SoundPlaylist::clear (0x005fb100), the victory screens
//     (0x004dfe30, 0x004e0130) and main_screen_cycle_keys (0x004f0e60).
//   +0x28 start_fade: initialize_map_music on the old playlist (0x00536080).
//   +0x34 fade: DiplomacyForm::open_form (0x00505bb0), DiplomacyForm::leave
//     (0x00505da0), the victory movie (0x004e2820).
//   +0x5c is_playing: map_music_next_track on map_music_previous.
//   +0x78 type: the type test of SoundDevice::mixer_add (0x005f9200),
//     SoundDevice::mixer_set_volume (0x005f9300) and SoundDevice::mixer_disable.
//   +0x84 queue_track: initialize_map_music, map_music_next_track.
//   +0x88 is_busy: map_music_poll (0x00535ea0).
//   +0x8c set_music_volume: SoundProxy::playlist_set_volume (0x005fb030), which
//     the mixer calls for a type-8 member.
// Every other dispatch on a sound has a proxy receiver: the loaded list that
// sound_shutdown walks is filled only by SoundProxy::link_loaded_sound, a proxy method.
namespace civ3::engine::library_playlist {
uint32_t load(SoundProxy* self, const char* filename) { return self->library_sound().load(civ3::host_text(filename)); }
uint32_t play(SoundProxy* self) { return self->library_sound().play(); }
uint32_t stop(SoundProxy* self) { return self->library_sound().stop(); }
uint32_t start_fade(SoundProxy* self) { return self->library_sound().start_fade(); }
uint32_t fade(SoundProxy* self, uint32_t target, uint32_t start, uint32_t ms) { return self->library_sound().fade(target, start, ms); }
uint32_t is_playing(SoundProxy* self) { return self->library_sound().is_playing(); }
uint32_t type(SoundProxy* self) { return self->library_sound().type(); }
uint32_t queue_track(SoundProxy* self, uint32_t index) { return self->library_sound().queue_track(index); }
uint32_t is_busy(SoundProxy* self) { return self->library_sound().is_busy(); }
uint32_t set_music_volume(SoundProxy* self, uint32_t volume) { return self->library_sound().set_music_volume(volume); }
}

namespace {
// The sound library's playlist, whose vtable has no address of the exe's.
civ3::Vtable playlist_vtable() {
	static const civ3::NativeTable table{0};
	return civ3::Vtable(&table);
}
// A wave or AMB set behind a proxy is called through its typed interface only.
civ3::Vtable inner_vtable() {
	static const civ3::NativeTable table{0};
	return civ3::Vtable(&table);
}
// The platform holds an aliasing shared_ptr to controls. The header and the
// track names it exposes therefore survive until the mixer releases the sound.
// Its fields start at 0; it is a playlist (type 8) or, called through its
// typed interface only, a wave or AMB set behind a proxy, as its creation
// finds. A slot outside those listed above is not reached.
struct LibrarySound final : civ3::SoundPlaylist {
	LibrarySound() : SoundPlaylist(Library{}) {}
	audio::Controls controls{
		volume, pan, pitch,
		loop, delay, fade_time, channel,
		flags, type, wave_flags,
		[this](uint32_t index) { return civ3::host_text(tracks[index]); }
	};
	std::unique_ptr<audio::Sound> handle;
	bool playlist = false;

	civ3::Vtable class_vtable() const override { return playlist ? playlist_vtable() : inner_vtable(); }
	[[noreturn]] void unreached(uint32_t slot) const {
		civ3::detail::vtable_dropped_trap(playlist ? "sound library playlist" : "sound library wave or AMB set", slot, "sound library playlist");
	}
	template <auto Method, class... A> uint32_t forwarded(uint32_t slot, A... args) {
		if (!playlist) unreached(slot);
		return Method(this, args...);
	}
	void delete_sound(uint32_t) override { unreached(0x0); }
	uint32_t set_fade_duration(uint32_t) override { unreached(0x4); }
	uint32_t load(const char* filename) override { return forwarded<&civ3::engine::library_playlist::load>(0x10, filename); }
	uint32_t unload() override { unreached(0x14); }
	uint32_t play() override { return forwarded<&civ3::engine::library_playlist::play>(0x1c); }
	uint32_t stop() override { return forwarded<&civ3::engine::library_playlist::stop>(0x20); }
	uint32_t start_fade() override { return forwarded<&civ3::engine::library_playlist::start_fade>(0x28); }
	uint32_t fade(uint32_t target, uint32_t start, uint32_t ms) override {
		return forwarded<&civ3::engine::library_playlist::fade>(0x34, target, start, ms);
	}
	uint32_t set_volume(uint32_t) override { unreached(0x40); }
	uint32_t set_loop(uint32_t) override { unreached(0x48); }
	uint32_t set_fade_up_duration(uint32_t) override { unreached(0x54); }
	uint32_t is_looping() override { unreached(0x58); }
	uint32_t is_playing() override { return forwarded<&civ3::engine::library_playlist::is_playing>(0x5c); }
	uint32_t playback_flags() override { unreached(0x70); }
	uint32_t sound_type() override { return forwarded<&civ3::engine::library_playlist::type>(0x78); }
	uint32_t link_loaded_sound() override { unreached(0x7c); }
	uint32_t unlink_loaded_sound() override { unreached(0x80); }
	uint32_t queue_track(uint32_t index) override { return forwarded<&civ3::engine::library_playlist::queue_track>(0x84, index); }
	// The slot gives a dword whose low byte is the answer.
	uint8_t is_busy() override { return static_cast<uint8_t>(forwarded<&civ3::engine::library_playlist::is_busy>(0x88)); }
	uint32_t set_music_volume(uint32_t volume) override {
		return forwarded<&civ3::engine::library_playlist::set_music_volume>(0x8c, volume);
	}
};
void close_library() {
	sound_initialized() = 0;
	sound_module() = 0;
}
uint32_t open_library() {
	sound_module() = 1;
	return 0;
}
uint32_t create_sound(SoundProxy** out, const char* filename, uint32_t type, uint32_t = 0) {
	if (!sound_initialized()) return 1;
	auto owner = std::make_shared<LibrarySound>();
	audio::Created created = audio::create({owner, &owner->controls}, civ3::host_text(filename), type);
	if (created.error) return created.error;
	owner->handle = std::move(created.sound);
	owner->playlist = owner->type == 8;
	if (out) (*out) = owner.get();
	return 0;
}
uint32_t delete_sound(SoundProxy* sound) {
	if (!sound_initialized()) return 1;
	return sound ? audio::destroy(sound->library_sound()) : 0;
}
}
platform::audio::Sound& civ3::SoundProxy::library_sound() {
	SoundProxy* sound = this;
	return *static_cast<LibrarySound*>(sound)->handle;
}
uint32_t civ3::engine::sound_library_load() { return open_library(); }
uint32_t civ3::engine::sound_library_unload() { close_library(); return 0; }
uint32_t civ3::engine::sound_exports_clear() {
	sound_module() = 0;
	return 0;
}
uint32_t civ3::engine::sound_timer_initialize(uint32_t, uint32_t flags) {
	if (!sound_module()) return 4;
	audio::start_timer(flags);
	return 0;
}
uint32_t civ3::engine::sound_version() { return sound_module() ? audio::version : 0; }
uint32_t civ3::engine::sound_object_create(SoundProxy** out, const char* filename, uint32_t type) { return create_sound(out, filename, type); }
uint32_t civ3::SoundProxy::delete_object() {
	SoundProxy* sound = this;
	return ::delete_sound(sound);
}
uint32_t civ3::engine::sound_open_device(uint32_t, uint32_t flags) {
	uint32_t result = open_library();
	if (result) return result;
	audio::start_timer(0);
	if (flags & 2) initialize_device(&civ3::the_sound_midi_manager(), Device::midi);
	SoundDevice* wave = &civ3::the_sound_wave_manager();
	result = wave->create_device(flags);
	if (!result) {
		result = audio::initialize_device(wave->device);
		if (result) wave->delete_device();
	}
	if (result) { close_library(); return result; }
	if (flags & 8) initialize_device(&civ3::the_sound_input_manager(), Device::input);
	sound_initialized() = 1;
	return 0;
}
uint32_t civ3::engine::sound_shutdown() {
	if (!sound_initialized()) return 1;
	audio::stop_timer();
	while (SoundProxy* at = static_cast<SoundProxy*>(sound_first())) {
		SoundProxy* sound = at;
		civ3::SoundProxy* inner = sound->inner;
		if (inner) { delete_sound(inner); sound->inner = nullptr; }
		const char* const filename = sound->filename;
		if (filename) { release(filename); sound->filename = nullptr; }
		if ((sound->flags & 0x202) == 0x202) {
			unlink(sound, true);
			delete_sound(at);
		} else at->unlink_loaded_sound();
	}
	shutdown_device(&civ3::the_sound_wave_manager());
	shutdown_device(&civ3::the_sound_midi_manager());
	shutdown_device(&civ3::the_sound_input_manager());
	close_library();
	return 0;
}
namespace {
uint32_t load_proxy(SoundProxy* sound, const char* filename, uint32_t depth = 0) {
	if (!sound_initialized()) return 1;
	civ3::SoundProxy* inner = sound->inner;
	if (!inner) {
		const uint32_t error = create_sound(&sound->inner, filename, 1, depth);
		if (error) return error;
		inner = sound->inner;
	} else if (inner->library_sound().is_loaded()) return 15;
	const uint32_t result = inner->library_sound().load(civ3::host_text(filename));
	if (!result) {
		if (!(sound->flags & 1)) {
			sound->flags |= 1;
			sound->link_loaded_sound();
			if (sound->loop) inner->library_sound().set_loop(1);
		}
	} else sound->flags &= ~1u;
	char* const copy = duplicate(filename);
	const char* const old = sound->filename;
	if (old) release(old);
	sound->filename = copy;
	return result;
}
uint32_t wave_flags(SoundProxy* sound, bool deferred) {
	const uint32_t flags = sound->wave_flags;
	uint32_t result = (flags & 1) != 0;
	if (sound->is_looping()) result |= 2;
	if (deferred && (flags & 4)) result |= 0x11;
	if (flags & 8) {
		result |= 0x40;
		if (deferred && !(flags & 0x20)) result |= 1;
	}
	if (flags & 0x10) result |= 0x80;
	if (deferred && (flags & 0x20)) result |= 0x100;
	if (flags & 0x40) result |= 0x400;
	if (!deferred && (flags & 2)) result |= 4;
	return result;
}
uint32_t wave_load(SoundProxy* sound, const char* filename, bool deferred) {
	if (deferred && !filename) return 8;
	if (!sound->inner) {
		const uint32_t error = create_sound(&sound->inner, filename, 1);
		if (error) return error;
	}
	const uint32_t flags = wave_flags(sound, deferred);
	inner_of(sound).set_flags(flags);
	if (deferred || !(sound->wave_flags & 2)) {
		const uint32_t result = load_proxy(sound, filename);
		if (result) {
			delete_sound(sound->inner);
			sound->inner = nullptr;
			return result;
		}
		sound->length = inner_of(sound).length_ms();
		if (!deferred) {
			inner_of(sound).set_volume(static_cast<uint32_t>(sound->volume));
			inner_of(sound).set_pitch(static_cast<uint32_t>(sound->pitch));
			inner_of(sound).set_pan(static_cast<uint32_t>(sound->pan));
		}
	}
	return 0;
}
uint32_t wave_unload(SoundProxy* sound, bool wave) {
	const uint32_t result = forward<&audio::Sound::unload>(sound, 0);
	if (wave) sound->inner = nullptr;
	if (!wave || !(sound->wave_flags & 2)) sound->unlink_loaded_sound();
	if (!wave) sound->inner = nullptr;
	sound->flags &= ~1u;
	return result;
}
}
uint32_t civ3::SoundProxy::load(const char* filename) {
	SoundProxy* self = this;
	return load_proxy(self, filename);
}
uint32_t civ3::SoundProxy::unload() {
	SoundProxy* self = this;
	return ::wave_unload(self, false);
}
uint32_t civ3::SoundProxy::wave_unload() {
	SoundProxy* self = this;
	return ::wave_unload(self, true);
}
uint32_t civ3::SoundWave::load(const char* filename) {
	SoundProxy* self = this;
	return wave_load(self, filename, false);
}
uint32_t civ3::SoundProxy::wave_deferred_load() {
	SoundProxy* sound = this;
	return wave_load(sound, sound->filename, true);
}
uint32_t civ3::SoundProxy::wave_play() {
	SoundProxy* sound = this;
	const uint32_t channel = sound->channel;
	const bool deferred = (sound->wave_flags & 0x10) != 0;
	if (channel < 16) {
		SoundChannel* ch = civ3::the_sound_wave_manager().channel(channel);
		if (!ch->enabled || ch->paused) return 0x14;
		if (deferred) sound->set_volume(static_cast<uint32_t>(sound->volume));
	}
	uint32_t result = 0;
	if (!sound->inner) {
		if (!deferred) result = 0x14;
		else {
			wave_load(sound, sound->filename, true);
			if (sound->inner) result = inner_of(sound).play();
		}
	} else result = inner_of(sound).play();
	if (deferred) {
		sound->played_at = platform::timer::milliseconds();
		sound->unlink_loaded_sound();
		sound->inner = nullptr;
	}
	return result;
}
uint32_t civ3::SoundProxy::wave_is_playing() {
	SoundProxy* sound = this;
	if (!sound->inner && (sound->wave_flags & 0x10)) {
		const uint32_t start = sound->played_at;
		return start && platform::timer::milliseconds() - start < sound->length;
	}
	return forward<&audio::Sound::is_playing>(sound, 0);
}
uint32_t civ3::SoundWave::prepare_open(const char* filename, uint32_t flags) {
	SoundProxy* sound = this;
	if ((flags & 4) && (flags & 0x90)) return 0;
	const char* const old = sound->filename;
	if (filename) {
		if (old) release(old);
		sound->filename = duplicate(filename);
	}
	sound->wave_flags = 0;
	if (flags & 4) {
		sound->wave_flags |= 2;
		if (!sound->inner) {
			if (!create_sound(&sound->inner, filename, 1)) {
				const uint32_t existing = sound->playback_flags();
				inner_of(sound).set_flags(existing);
				sound->link_loaded_sound();
			}
		}
		forward<&audio::Sound::set_flags>(sound, 0, flags);
	}
	if (flags & 1) sound->wave_flags |= 1;
	if ((flags & 0x10) && !(flags & 4)) sound->wave_flags |= 4;
	if (flags & 2) sound->set_loop(1);
	if (flags & 0x40) sound->wave_flags |= 8;
	if (flags & 0x80) sound->wave_flags |= 0x10;
	if (flags & 0x100) sound->wave_flags |= 0x20;
	if (flags & 0x400) sound->wave_flags |= 0x40;
	return 0;
}
uint32_t civ3::SoundProxy::wave_open(const char* filename, uint32_t flags) {
	SoundProxy* self = this;
	SoundWave* wave = static_cast<SoundWave*>(self);
	wave->prepare_open(filename, flags);
	return (flags & 4) ? 0 : wave->finish_open();
}
namespace {
void destroy_channel(SoundChannel* channel) {
	while (SoundMember* first = channel->first) {
		SoundMember* member = first;
		SoundMember* next = member->next;
		SoundProxy* sound = member->sound;
		channel->first = next;
		if (next) next->previous = 0;
		else channel->last = 0;
		release(first);
		channel->count -= 1;
		if (!sound) break;
	}
}
void destroy_device_base(SoundDevice* device) {
	const Device kind = device->device;
	if (kind != Device::none) audio::shutdown_device(kind);
}
void destroy_wave_manager(SoundDevice* device) {
	civ3::crt::eh_vector_destructor_iterator(device->channel(0), sizeof(civ3::SoundChannel), 16, &civ3::engine::sound_channel_destroy);
	destroy_device_base(device);
}
void destroy_proxy(SoundProxy* sound) {
	const char* const filename = sound->filename;
	if (filename) { release(filename); sound->filename = nullptr; }
	civ3::SoundProxy* inner = sound->inner;
	if (inner) { delete_sound(inner); sound->inner = nullptr; }
	unlink(sound, false);
}
void remove_channel(SoundProxy* sound) {
	const uint32_t index = sound->channel;
	if (index >= 16) return;
	SoundChannel* channel = civ3::the_sound_wave_manager().channel(index);
	SoundMember* at = channel->first;
	while (at && at->sound != sound) at = at->next;
	if (at) {
		SoundMember* member = at;
		SoundMember* before = member->previous, *after = member->next;
		if (before) before->next = after;
		else channel->first = after;
		if (after) after->previous = before;
		else channel->last = before;
		channel->cursor = after;
		release(at);
		channel->count -= 1;
	}
	sound->channel = 16;
}
void destroy_wave(SoundProxy* sound) {
	remove_channel(sound);
	const char* const filename = sound->filename;
	if (filename) release(filename);
	sound->filename = nullptr;
	unlink(sound, false);
	destroy_proxy(sound);
}
void destroy_stream(SoundProxy* sound) {
	const char* const filename = sound->filename;
	if (filename) release(filename);
	sound->filename = nullptr;
	civ3::SoundProxy* inner = sound->inner;
	if (inner) delete_sound(inner);
	sound->inner = nullptr;
	sound->pitch = 0;
	destroy_proxy(sound);
}
}
uint32_t civ3::engine::sound_channel_destroy(SoundChannel* self) { destroy_channel(self); return 0; }
uint32_t civ3::SoundDevice::device_destroy() {
	SoundDevice* self = this;
	destroy_device_base(self); return 0;
}
uint32_t civ3::SoundDevice::wave_manager_destroy() {
	SoundDevice* self = this;
	destroy_wave_manager(self); return 0;
}
uint32_t civ3::SoundDevice::midi_manager_destroy() {
	SoundDevice* self = this;
	destroy_device_base(self); return 0;
}
uint32_t civ3::SoundDevice::input_manager_destroy() {
	SoundDevice* self = this;
	destroy_device_base(self); return 0;
}
// The base's destructor, which only restores its vtable.
uint32_t civ3::SoundProxy::base_destroy() {
	return 0;
}
uint32_t civ3::SoundProxy::destroy() {
	SoundProxy* self = this;
	destroy_proxy(self); return 0;
}
uint32_t civ3::engine::sound_wave_destroy(SoundProxy* self) { destroy_wave(self); return 0; }
uint32_t civ3::SoundProxy::stream_destroy() {
	SoundProxy* self = this;
	destroy_stream(self); return 0;
}
uint32_t civ3::SoundProxy::amb_destroy() {
	SoundProxy* self = this;
	destroy_stream(self); return 0;
}
civ3::SoundDevice* civ3::SoundDevice::device_delete(uint32_t flags) {
	SoundDevice* self = this;
	destroy_device_base(self);
	if (flags & 1) release(self);
	return self;
}
civ3::SoundDevice* civ3::SoundDevice::wave_manager_delete(uint32_t flags) {
	SoundDevice* self = this;
	destroy_wave_manager(self);
	if (flags & 1) release(self);
	return self;
}
civ3::SoundDevice* civ3::SoundDevice::midi_manager_delete(uint32_t flags) {
	SoundDevice* self = this;
	destroy_device_base(self);
	if (flags & 1) release(self);
	return self;
}
civ3::SoundDevice* civ3::SoundDevice::input_manager_delete(uint32_t flags) {
	SoundDevice* self = this;
	destroy_device_base(self);
	if (flags & 1) release(self);
	return self;
}
void civ3::SoundProxy::delete_sound(uint32_t flags) {
	SoundProxy* self = this;
	destroy_proxy(self);
	if (flags & 1) release(self);
}
void civ3::SoundWave::delete_sound(uint32_t flags) {
	SoundProxy* self = this;
	destroy_wave(self);
	if (flags & 1) release(self);
}
void civ3::SoundStream::delete_sound(uint32_t flags) {
	SoundProxy* self = this;
	destroy_stream(self);
	if (flags & 1) release(self);
}
void civ3::SoundAmb::delete_sound(uint32_t flags) {
	SoundProxy* self = this;
	destroy_stream(self);
	if (flags & 1) release(self);
}
void civ3::SoundBase::delete_sound(uint32_t flags) {
	SoundProxy* self = static_cast<SoundProxy*>(this);
	if (flags & 1) release(self);
}
uint32_t civ3::SoundProxy::sound_type() {
	SoundProxy* self = this;
	return self->type;
}
uint32_t civ3::SoundProxy::play() {
	SoundProxy* self = this;
	return forward<&audio::Sound::play>(self, 0x14);
}
uint32_t civ3::SoundProxy::is_loaded() {
	SoundProxy* self = this;
	return forward<&audio::Sound::is_loaded>(self, 0);
}
uint32_t civ3::SoundProxy::is_looping() {
	SoundProxy* self = this;
	return forward<&audio::Sound::is_looping>(self, 0);
}
uint32_t civ3::SoundProxy::sound_length() {
	SoundProxy* self = this;
	return self->length;
}
uint32_t civ3::SoundProxy::wave_create(const char* filename) {
	SoundProxy* sound = this;
	if (sound->inner) return 12;
	const uint32_t error = create_sound(&sound->inner, filename, 1);
	if (!error) {
		const uint32_t flags = sound->playback_flags();
		inner_of(sound).set_flags(flags);
		sound->link_loaded_sound();
	}
	return error;
}
uint32_t civ3::SoundProxy::wave_preload() {
	SoundProxy* sound = this;
	const char* const filename = sound->filename;
	if (!filename) return 8;
	if (!sound->inner) {
		const uint32_t error = create_sound(&sound->inner, filename, 1);
		if (error) return error;
	}
	uint32_t flags = (sound->wave_flags & 1) != 0;
	if (sound->is_looping()) flags |= 2;
	inner_of(sound).set_flags(flags);
	const uint32_t result = inner_of(sound).load_from_stream();
	if (!result && !(sound->flags & 1)) {
		sound->flags |= 1;
		sound->link_loaded_sound();
		if (sound->loop) inner_of(sound).set_loop(1);
	}
	return result;
}
uint32_t civ3::SoundPlaylist::add(const char* filename) {
	SoundPlaylist* playlist = this;
	for (uint32_t i = 0; i < 40; ++i) {
		if (playlist->tracks[i]) continue;
		playlist->tracks[i] = duplicate(filename);
		return 0;
	}
	return 0x2b;
}
uint32_t civ3::SoundPlaylist::clear() {
	SoundPlaylist* playlist = this;
	static_cast<civ3::SoundProxy*>(playlist)->stop();
	for (uint32_t i = 0; i < 40; ++i) {
		char* const track = playlist->tracks[i];
		if (track) {
			release(track);
			playlist->tracks[i] = nullptr;
		}
	}
	return 0;
}
uint32_t civ3::SoundStream::unload() {
	SoundProxy* sound = this;
	uint32_t result = 0;
	civ3::SoundProxy* inner = sound->inner;
	if (inner) {
		if (!sound->is_playing()) {
			inner->library_sound().unload();
			::delete_sound(inner);
		} else result = inner->library_sound().unload();
		sound->inner = nullptr;
	}
	sound->unlink_loaded_sound();
	sound->flags &= ~1u;
	return result;
}
uint32_t civ3::SoundAmb::load(const char* path) {
	SoundProxy* sound = this;
	// Unloading can free the same name that the caller passes back in.
	// Keep the original's guest-local copy alive across those calls. The
	// original's copy is 0x100 bytes of its frame, which a resolved path of
	// up to 0x103 characters can run past; this one holds any.
	civ3::FixedString<0x104> name{};
	name.assign(path);
	constexpr uint32_t depth = 0x108;
	uint32_t result = 0;
	if (sound->inner) sound->unload();
	if (!sound->inner) result = create_sound(&sound->inner, name.ptr(), 5, depth);
	if (!result) {
		SoundProxy* inner(sound->inner);
		inner->wave_flags_byte() = static_cast<uint8_t>((inner->wave_flags_byte() & ~1u) | (sound->wave_flags & 1));
		result = load_proxy(sound, name.ptr(), depth);
		if (!result) {
			if (sound->wave_flags & 2) {
				inner->wave_flags_byte() |= 2;
				const int32_t position = sound->pitch;
				if (position) inner->pitch = position;
			}
			inner->library_sound().set_volume(static_cast<uint32_t>(sound->volume));
			inner->library_sound().set_pan(static_cast<uint32_t>(sound->pan));
		}
	}
	return result;
}
