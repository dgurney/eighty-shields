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
using civ3::gaddr;

CIV3_GLOBAL(sound_first, sound_first, gaddr<SoundProxy>);
CIV3_GLOBAL(sound_last, sound_last, gaddr<SoundProxy>);
CIV3_GLOBAL(sound_initialized, sound_initialized, uint32_t);
CIV3_GLOBAL(sound_module, sound_module, uint32_t);
// A block of the heap freed: a copy of a name, or an object of the sound's.
void release(civ3::gaddr<const void> p) {
	civ3::crt::operator_delete(p.as<void>());
}
template <class V> requires requires { typename V::Layout; } void release(const V& object) {
	release(object.ptr());
}
civ3::gaddr<char> duplicate(civ3::gaddr<const char> text) {
	const uint32_t n = static_cast<uint32_t>(std::strlen(civ3::chars(text))) + 1;
	const civ3::gaddr<char> out = civ3::crt::operator_new(n).as<char>();
	std::memcpy(civ3::chars(out), civ3::chars(text), n);
	return out;
}
audio::Sound& inner_of(const SoundProxy& proxy) { return civ3::engine::library_sound(*proxy.inner()); }
template <auto Method, class... Args>
uint32_t forward(SoundProxy proxy, uint32_t absent, Args... args) {
	const SoundProxy inner(proxy.inner());
	return inner ? (civ3::engine::library_sound(inner).*Method)(args...) : absent;
}
void unlink(const SoundProxy& sound, bool clear_owned) {
	if (!(sound.flags().get() & 2)) return;
	const SoundProxy before = *sound.previous(), after = *sound.next();
	if (before) before.next() = after;
	else sound_first().set(after);
	if (after) after.previous() = before;
	else sound_last().set(before);
	sound.previous() = 0;
	sound.next() = 0;
	sound.flags() &= clear_owned ? ~0x202u : ~2u;
}
uint32_t scaled_volume(uint32_t volume, uint32_t channel) {
	const double fraction = static_cast<double>(static_cast<int32_t>(volume)) * (1.0 / 127.0);
	const uint32_t channel_volume = civ3::the_sound_wave_manager().channel(channel).volume();
	return static_cast<uint32_t>(civ3::ftol(fraction * static_cast<double>(channel_volume)));
}
void apply_volume(const SoundProxy& sound) {
	if (sound.sound_type() == 8) {
		const uint32_t channel = sound.channel();
		const uint32_t volume = channel < 16 ? scaled_volume(static_cast<uint32_t>(sound.volume().get()), channel) :
			static_cast<uint32_t>(sound.volume().get());
		sound.as<civ3::SoundPlaylist>().set_music_volume(volume);
	} else sound.set_volume(static_cast<uint32_t>(sound.volume().get()));
}
template<class F> void members(const SoundChannel& channel, F visit) {
	channel.cursor() = channel.first().get();
	while (const SoundMember at = *channel.cursor()) {
		const SoundMember member = at;
		const SoundProxy sound = *member.sound();
		if (!sound) break;
		visit(sound);
		const SoundMember current = *channel.cursor();
		if (!current) break;
		channel.cursor() = current.next().get();
	}
}
}

uint32_t civ3::engine::sound_mixer_set_volume(SoundDevice self, uint32_t index, uint32_t volume) {
	if (index >= 16 || volume > 127) return 10;
	const SoundChannel channel = self.channel(index);
	channel.volume() = volume;
	members(channel, [&](const SoundProxy& sound) { apply_volume(sound); });
	return 0;
}
uint32_t civ3::engine::sound_mixer_enable(SoundDevice self, uint32_t index) {
	if (index >= 16) return 10;
	const SoundChannel channel = self.channel(index);
	if (!channel.enabled()) {
		members(channel, [&](const SoundProxy& sound) { sound.load(sound.filename().get()); });
		channel.enabled() = 1;
	}
	return 0;
}
uint32_t civ3::engine::sound_mixer_pause(SoundDevice self, uint32_t index) {
	if (index >= 16) return 10;
	const SoundChannel channel = self.channel(index);
	members(channel, [&](const SoundProxy& sound) { sound.stop(); });
	channel.paused() = 1;
	return 0;
}
uint32_t civ3::engine::sound_mixer_unpause(SoundDevice self, uint32_t index) {
	if (index >= 16) return 10;
	self.channel(index).paused() = 0;
	return 0;
}
uint32_t civ3::engine::sound_mixer_disable(SoundDevice self, uint32_t index) {
	if (index >= 16) return 10;
	const SoundChannel channel = self.channel(index);
	if (channel.enabled()) {
		members(channel, [&](const SoundProxy& sound) {
			if (sound.sound_type() == 8) sound.stop();
			else sound.unload();
		});
		channel.enabled() = 0;
	}
	return 0;
}
uint32_t civ3::engine::sound_mixer_disabled(SoundDevice self, uint32_t index) { return index >= 16 || !self.channel(index).enabled(); }
uint32_t civ3::engine::sound_mixer_paused(SoundDevice self, uint32_t index) { return index >= 16 || self.channel(index).paused(); }
uint32_t civ3::engine::sound_unlink_owned(SoundProxy proxy) {
	if (!proxy) return 10;
	unlink(proxy, true);
	return 0;
}
uint32_t civ3::engine::sound_unlink(civ3::SoundProxy sound) {
	unlink(sound, false);
	return 0;
}
uint32_t civ3::engine::sound_set_type(civ3::SoundProxy sound, uint32_t type) {
	sound.type() = type;
	uint32_t bits = 0;
	switch (type) {
	case 1: bits = 4; break;
	case 2: bits = 8; break;
	case 4: bits = 0x10; break;
	case 5: bits = 0x28; break;
	case 6: bits = 0x100; break;
	case 7: bits = 0x80; break;
	}
	sound.flags() |= bits;
	return 0;
}
uint32_t civ3::engine::sound_proxy_is_playing(SoundProxy self) { return forward<&audio::Sound::is_playing>(self, 0); }
uint32_t civ3::engine::sound_proxy_stop(SoundProxy self) { return forward<&audio::Sound::stop>(self, 0x14); }
uint32_t civ3::engine::sound_set_fade_time(civ3::SoundProxy sound, uint32_t duration) {
	if (!duration) return 10;
	sound.fade_time() = duration;
	forward<&audio::Sound::set_fade_time>(sound, 0, duration);
	return 0;
}
uint32_t civ3::engine::sound_fade_out(civ3::SoundProxy self, uint32_t duration) {
	if (!self.set_fade_duration(duration)) return self.start_fade();
	return 0;
}
uint32_t civ3::engine::sound_fade_in(civ3::SoundProxy self, uint32_t duration) {
	if (!self.set_fade_up_duration(duration)) return self.start_fade();
	return 0;
}
uint32_t civ3::engine::sound_set_pan(civ3::SoundProxy sound, uint32_t requested_pan) {
	const int32_t pan = std::clamp(static_cast<int32_t>(requested_pan), -64, 63);
	sound.pan() = pan;
	return forward<&audio::Sound::set_pan>(sound, 0, static_cast<uint32_t>(pan));
}
uint32_t civ3::engine::sound_set_pitch(civ3::SoundProxy sound, uint32_t requested_pitch) {
	const int32_t pitch = std::clamp(static_cast<int32_t>(requested_pitch), -1200, 1200);
	sound.pitch() = pitch;
	forward<&audio::Sound::set_pitch>(sound, 0, static_cast<uint32_t>(pitch));
	return 0;
}
uint32_t civ3::engine::sound_set_frequency(SoundProxy self, uint32_t frequency) {
	self.frequency() = frequency;
	return forward<&audio::Sound::set_frequency>(self, 0x14, frequency);
}
uint32_t civ3::engine::sound_set_filename(civ3::SoundProxy sound, gaddr<const char> filename) {
	if (!filename) return 10;
	const civ3::gaddr<const char> old = sound.filename();
	if (old) release(old);
	sound.filename() = duplicate(filename);
	return 0;
}
uint32_t civ3::engine::sound_set_stream_position(civ3::SoundProxy sound, uint32_t position) {
	const SoundProxy inner = *sound.inner();
	if (inner) inner.pitch() = static_cast<int32_t>(position);
	sound.pitch() = static_cast<int32_t>(position);
	return 0;
}
uint32_t civ3::engine::sound_set_stream_loop(SoundProxy self, uint32_t loop) {
	do {
		const SoundProxy sound = self;
		sound.wave_flags_byte() = static_cast<uint8_t>((sound.wave_flags_byte().get() & ~1u) | (loop & 1));
		self = *sound.inner();
	} while (self);
	return 0;
}
uint32_t civ3::engine::sound_playlist_set_volume(civ3::SoundProxy sound, uint32_t requested_volume) {
	const uint32_t channel = sound.channel();
	const uint32_t volume = channel < 16 ? scaled_volume(requested_volume, channel) : requested_volume;
	return sound.as<civ3::SoundPlaylist>().set_music_volume(volume);
}
uint32_t civ3::engine::sound_stream_set_volume(civ3::SoundProxy sound, uint32_t requested_volume) {
	const uint32_t volume = requested_volume & 127;
	sound.volume() = static_cast<int32_t>(volume);
	const uint32_t channel = sound.channel();
	const uint32_t scaled = channel < 16 ? scaled_volume(volume, channel) : volume;
	return forward<&audio::Sound::set_volume>(sound, 0, scaled);
}
uint32_t civ3::engine::sound_stream_play(const civ3::SoundProxy sound) {
	const uint32_t channel = sound.channel();
	if (channel < 16 && civ3::the_sound_wave_manager().channel(channel).paused()) return 0x14;
	return forward<&audio::Sound::play>(sound, 0x14);
}
uint32_t civ3::engine::sound_flags(const civ3::SoundProxy sound) {
	uint32_t flags = forward<&audio::Sound::flags>(sound, 0);
	if (sound.loop()) flags |= 2;
	const uint32_t wave_flags = sound.wave_flags();
	if (wave_flags & 1) flags |= 1;
	if (wave_flags & 8) flags |= 0x40;
	if (wave_flags & 2) flags |= 4;
	if (wave_flags & 4) flags |= 0x10;
	if (wave_flags & 0x10) flags |= 0x80;
	if (wave_flags & 0x20) flags |= 0x100;
	return flags;
}
uint32_t civ3::engine::sound_mark_live(const civ3::SoundProxy sound) {
	if (!sound.next() && !sound.previous()) {
		const SoundProxy last = SoundProxy(sound_last().get());
		sound.previous() = last;
		if (last) last.next() = sound;
		else sound_first().set(sound);
		sound_last().set(sound);
		sound.next() = 0;
		sound.flags() |= 2;
	}
	return 0;
}
uint32_t civ3::engine::sound_loaded(SoundProxy self) { return (self.flags().get() & 1) ? 0xffffffffu : 0; }
uint32_t civ3::engine::sound_set_volume(civ3::SoundProxy sound, uint32_t requested_volume) {
	uint32_t volume = requested_volume & 127;
	sound.volume() = static_cast<int32_t>(volume);
	const uint32_t channel = sound.channel();
	if (channel < 16) volume = scaled_volume(volume, channel);
	// This base proxy stores the scaled volume a second time. The stream
	// override above deliberately retains the unscaled value instead.
	sound.volume() = static_cast<int32_t>(volume & 127);
	return forward<&audio::Sound::set_volume>(sound, 0, volume);
}
uint32_t civ3::engine::sound_set_loop(SoundProxy self, uint32_t loop) {
	self.loop() = loop;
	return forward<&audio::Sound::set_loop>(self, 0, loop);
}
uint32_t civ3::engine::sound_set_start_delay(SoundProxy self, uint32_t delay) {
	// Original sound.dll slot 19 (0x1005b84c) reaches the wave delay store at 0x1003c374.
	self.delay() = delay;
	return forward<&audio::Sound::set_start_delay>(self, 0, delay);
}
uint32_t civ3::engine::sound_set_fade_up_time(SoundProxy self, uint32_t duration) {
	if (!duration) return 10;
	self.fade_time() = duration;
	forward<&audio::Sound::set_fade_up_time>(self, 0, duration);
	return 0;
}
uint32_t civ3::engine::sound_start_fade(const civ3::SoundProxy sound) {
	return sound.fade_time() ? forward<&audio::Sound::start_fade>(sound, 0x13) : 0x13;
}
uint32_t civ3::engine::sound_set_flags(const civ3::SoundProxy sound, const uint32_t flags) {
	if (flags & 2) sound.loop() = 1;
	if (flags & 1) sound.wave_flags() |= 1;
	if (flags & 4) sound.wave_flags() |= 2;
	if (flags & 0x40) sound.wave_flags() |= 8;
	if (flags & 0x80) sound.wave_flags() |= 0x10;
	if (!(flags & 4) && (flags & 0x10)) sound.wave_flags() |= 4;
	if (!(flags & 4) && (flags & 0x100)) sound.wave_flags() |= 0x20;
	if (flags & 0x400) sound.wave_flags() |= 0x40;
	forward<&audio::Sound::set_flags>(sound, 0, flags);
	return 0;
}
namespace {
void device_base(const SoundDevice& device, civ3::Vtable vtable) {
	device.vtable() = vtable;
	device.device_id() = 0;
	device.volume() = 127;
	device.reserved_c() = 0;
	device.reserved_10() = 0;
	device.device() = Device::none;
	device.reserved_18() = 0;
	device.reserved_1c() = 0;
	}
void sound_base(const SoundProxy& sound) {
	sound.vtable() = CIV3_VTABLE(sound_base_vtable);
	sound.volume() = 127;
	sound.pan() = 0;
	for (uint32_t i = 0; i < 9; ++i) sound.properties()[i] = 0;
	sound.loop() = 0;
}
void proxy_base(const SoundProxy& sound) {
	sound_base(sound);
	sound.vtable() = CIV3_VTABLE(sound_proxy_vtable);
	sound.previous() = 0;
	sound.next() = 0;
	sound.inner() = nullptr;
	sound.filename() = nullptr;
	sound.flags() = 0;
	sound.fade_time() = 1000;
	sound.type() = 0;
}
uint32_t device_create(const SoundDevice& device, Device kind) {
	if (device.device().get() != Device::none) return 12;
	if (!sound_module().get()) return 0x14;
	const uint32_t error = audio::create_device(kind);
	if (!error) device.device() = kind;
	return error;
}
uint32_t device_delete(const SoundDevice& device) {
	const Device kind = device.device();
	if (kind == Device::none || !sound_module().get()) return 0x14;
	audio::delete_device(kind);
	device.device() = Device::none;
	return 0;
}
uint32_t initialize_device(const SoundDevice& device, Device kind) {
	const uint32_t error = device_create(device, kind);
	if (error) return error;
	const uint32_t result = audio::initialize_device(kind);
	if (result) device_delete(device);
	return result;
}
uint32_t shutdown_device(const SoundDevice& device) {
	const Device kind = device.device();
	if (kind != Device::none) {
		audio::shutdown_device(kind);
		device_delete(device);
	}
	return 0;
}
}
civ3::SoundDevice civ3::engine::sound_device_construct(SoundDevice self) { device_base(self, CIV3_VTABLE(sound_device_vtable)); return self; }
civ3::SoundDevice civ3::engine::sound_wave_manager_construct(const civ3::SoundDevice device) {
	device_base(device, CIV3_VTABLE(sound_wave_manager_vtable));
	civ3::crt::eh_vector_constructor_iterator(device.channel(0).ptr(), sizeof(civ3::SoundChannelLayout), 16, civ3::code_of<&civ3::engine::sound_channel_construct>(), civ3::code_of<&civ3::engine::sound_channel_destroy>());
	device.reserved_20() = 0;
	return device;
}
civ3::SoundDevice civ3::engine::sound_midi_manager_construct(SoundDevice self) { device_base(self, CIV3_VTABLE(sound_midi_manager_vtable)); return self; }
civ3::SoundDevice civ3::engine::sound_input_manager_construct(SoundDevice self) { device_base(self, CIV3_VTABLE(sound_input_manager_vtable)); return self; }
civ3::SoundChannel civ3::engine::sound_channel_construct(const civ3::SoundChannel channel) {
	channel.vtable() = CIV3_VTABLE(sound_member_vtable);
	channel.first() = channel.last() = channel.cursor() = 0;
	channel.count() = 0;
	channel.volume() = 127;
	channel.enabled() = 1;
	return channel;
}
civ3::SoundProxy civ3::engine::sound_base_construct(SoundProxy self) { sound_base(self); return self; }
civ3::SoundProxy civ3::engine::sound_proxy_construct(SoundProxy self) { proxy_base(self); return self; }
civ3::SoundProxy civ3::engine::sound_wave_construct(const civ3::SoundProxy sound) {
	proxy_base(sound);
	sound.vtable() = CIV3_VTABLE(sound_wave_vtable);
	sound.wave_flags() = 0;
	sound.flags() |= 4;
	sound.type() = 1;
	sound.pitch() = 0;
	sound.frequency() = 0x3f800000;
	sound.channel() = 16;
	sound.length() = 0;
	sound.played_at() = 0;
	return sound;
}
civ3::SoundProxy civ3::engine::sound_stream_construct(const civ3::SoundProxy sound) {
	proxy_base(sound);
	sound.vtable() = CIV3_VTABLE(sound_stream_vtable);
	sound.wave_flags_byte() = 1;
	sound.flags() |= 8;
	sound.pitch() = 0;
	return sound;
}
civ3::SoundProxy civ3::engine::sound_amb_construct(const civ3::SoundProxy sound) {
	proxy_base(sound);
	sound.vtable() = CIV3_VTABLE(sound_amb_vtable);
	sound.wave_flags_byte() = 1;
	sound.pitch() = 0;
	sound.flags() = 0x28;
	sound.type() = 5;
	return sound;
}
uint32_t civ3::engine::sound_wave_device_create(SoundDevice self, uint32_t) { return device_create(self, Device::wave); }
uint32_t civ3::engine::sound_wave_device_delete(SoundDevice self) { return device_delete(self); }
uint32_t civ3::engine::sound_midi_device_create(SoundDevice self, uint32_t) { return device_create(self, Device::midi); }
uint32_t civ3::engine::sound_midi_device_delete(SoundDevice self) { return device_delete(self); }
uint32_t civ3::engine::sound_wave_device_initialize(civ3::SoundDevice self, uint32_t, uint32_t flags) {
	const uint32_t error = self.create_device(flags);
	if (error) return error;
	const uint32_t result = audio::initialize_device(self.device().get());
	if (result) self.delete_device();
	return result;
}
uint32_t civ3::engine::sound_midi_device_initialize(SoundDevice self, uint32_t, uint32_t) { return initialize_device(self, Device::midi); }
uint32_t civ3::engine::sound_wave_device_shutdown(SoundDevice self) { return shutdown_device(self); }
uint32_t civ3::engine::sound_midi_device_shutdown(SoundDevice self) { return shutdown_device(self); }
civ3::gaddr<void> civ3::engine::sound_wave_device_direct_sound(SoundDevice) {
	// The software mixer has no DirectSound interface.
	return nullptr;
}
uint32_t civ3::engine::sound_member_add(gaddr<void> self, SoundProxy sound) {
	// This method starts at the channel's list header, eight bytes in.
	const SoundChannel channel((self.as<uint8_t>() - offsetof(civ3::SoundChannelLayout, vtable)).as<SoundChannel>());
	const SoundMember at = SoundMember(civ3::crt::operator_new(sizeof(civ3::SoundMemberLayout)).as<SoundMember>());
	const SoundMember member = at;
	member.previous() = 0;
	member.next() = 0;
	member.sound() = sound;
	const SoundMember last = *channel.last();
	if (last) {
		last.next() = at;
		member.previous() = last;
	} else channel.first() = at;
	channel.last() = at;
	channel.count() += 1;
	return static_cast<uint32_t>(channel.count().get());
}
uint32_t civ3::engine::sound_mixer_add(SoundDevice self, uint32_t index, civ3::SoundProxy sound) {
	if (index >= 16 || !sound) return 10;
	const SoundChannel channel = self.channel(index);
	const SoundMember at = SoundMember(civ3::crt::operator_new(sizeof(civ3::SoundMemberLayout)).as<SoundMember>());
	const SoundMember member = at;
	member.previous() = channel.last().get();
	member.next() = 0;
	member.sound() = sound;
	const SoundMember last = *channel.last();
	if (last) last.next() = at;
	else channel.first() = at;
	channel.last() = at;
	channel.count() += 1;
	sound.channel() = index;
	apply_volume(sound);
	return 0;
}
uint32_t civ3::engine::sound_mixer_remove(SoundDevice self, civ3::SoundProxy sound) {
	if (!sound) return 10;
	const uint32_t index = sound.channel();
	if (index >= 16) return 10;
	const SoundChannel channel = self.channel(index);
	SoundMember at = *channel.first();
	while (at && at.sound().get() != sound) at = *at.next();
	if (at) {
		const SoundMember member = at;
		const SoundMember before = *member.previous(), after = *member.next();
		if (before) before.next() = after;
		else channel.first() = after;
		if (after) after.previous() = before;
		else channel.last() = before;
		channel.cursor() = after;
		release(at);
		channel.count() -= 1;
	}
	sound.channel() = 16;
	return 0;
}
namespace {
// The platform holds an aliasing shared_ptr to controls. The header and the
// track names it exposes therefore survive until the mixer releases the sound.
struct LibrarySound : civ3::SoundPlaylistLayout {
	audio::Controls controls{
		sound.volume, sound.pan, sound.pitch,
		sound.loop, sound.delay, sound.fade_time, sound.channel,
		sound.flags, sound.type, sound.wave_flags,
		[this](uint32_t index) { return civ3::host_text(tracks[index]); }
	};
	std::unique_ptr<audio::Sound> handle;
};
}

// The playlist is the one library object the game calls through its vtable:
// it is map music (map_music, map_music_previous) and a member of mixer
// channel 0, where the mixer's handlers dispatch on proxies and the playlist
// alike. The original's dispatches on it reach these slots and no others:
//   +0x10 load: sound_mixer_enable's member walk (0x005f9380).
//   +0x1c play: map_music_next_track (0x00535d80), preferences_music (0x00588ec0).
//   +0x20 stop: sound_mixer_pause (0x005f93f0), sound_mixer_disable
//     (0x005f9480), sound_playlist_clear (0x005fb100), the victory screens
//     (0x004dfe30, 0x004e0130) and main_screen_cycle_keys (0x004f0e60).
//   +0x28 start_fade: initialize_map_music on the old playlist (0x00536080).
//   +0x34 fade: diplomacy_form_open (0x00505bb0), diplomacy_form_leave
//     (0x00505da0), the victory movie (0x004e2820).
//   +0x5c is_playing: map_music_next_track on map_music_previous.
//   +0x78 type: the type test of sound_mixer_add (0x005f9200),
//     sound_mixer_set_volume (0x005f9300) and sound_mixer_disable.
//   +0x84 queue_track: initialize_map_music, map_music_next_track.
//   +0x88 is_busy: map_music_poll (0x00535ea0).
//   +0x8c set_music_volume: sound_playlist_set_volume (0x005fb030), which
//     the mixer calls for a type-8 member.
// Every other dispatch on a sound has a proxy receiver: the loaded list that
// sound_shutdown walks is filled only by sound_mark_live, a proxy method.
namespace civ3::engine::library_playlist {
uint32_t load(SoundProxy self, gaddr<const char> filename) { return library_sound(self).load(civ3::host_text(filename)); }
uint32_t play(SoundProxy self) { return library_sound(self).play(); }
uint32_t stop(SoundProxy self) { return library_sound(self).stop(); }
uint32_t start_fade(SoundProxy self) { return library_sound(self).start_fade(); }
uint32_t fade(SoundProxy self, uint32_t target, uint32_t start, uint32_t ms) { return library_sound(self).fade(target, start, ms); }
uint32_t is_playing(SoundProxy self) { return library_sound(self).is_playing(); }
uint32_t type(SoundProxy self) { return library_sound(self).type(); }
uint32_t queue_track(SoundProxy self, uint32_t index) { return library_sound(self).queue_track(index); }
uint32_t is_busy(SoundProxy self) { return library_sound(self).is_busy(); }
uint32_t set_music_volume(SoundProxy self, uint32_t volume) { return library_sound(self).set_music_volume(volume); }
}

namespace {
civ3::Vtable playlist_vtable() {
#define UNREACHED CIV3_VDROPPED_IN(0, "sound library playlist")
	static constexpr civ3::VtableSlot slots[]{
		UNREACHED, UNREACHED, UNREACHED, UNREACHED, // 0x0
		CIV3_VSLOT_IN(civ3::engine::library_playlist::load), UNREACHED, UNREACHED, CIV3_VSLOT_IN(civ3::engine::library_playlist::play), // 0x10
		CIV3_VSLOT_IN(civ3::engine::library_playlist::stop), UNREACHED, CIV3_VSLOT_IN(civ3::engine::library_playlist::start_fade), UNREACHED, // 0x20
		UNREACHED, CIV3_VSLOT_IN(civ3::engine::library_playlist::fade), UNREACHED, UNREACHED, // 0x30
		UNREACHED, UNREACHED, UNREACHED, UNREACHED, // 0x40
		UNREACHED, UNREACHED, UNREACHED, CIV3_VSLOT_IN(civ3::engine::library_playlist::is_playing), // 0x50
		UNREACHED, UNREACHED, UNREACHED, UNREACHED, // 0x60
		UNREACHED, UNREACHED, CIV3_VSLOT_IN(civ3::engine::library_playlist::type), UNREACHED, // 0x70
		UNREACHED, CIV3_VSLOT_IN(civ3::engine::library_playlist::queue_track), CIV3_VSLOT_IN(civ3::engine::library_playlist::is_busy), CIV3_VSLOT_IN(civ3::engine::library_playlist::set_music_volume), // 0x80
	};
#undef UNREACHED
	static_assert(std::size(slots) == 36);
	static const civ3::NativeTable table{0, "sound library playlist", slots, nullptr, std::size(slots)};
	return civ3::Vtable(&table);
}
// A wave or AMB set behind a proxy is called through its typed interface only.
civ3::Vtable inner_vtable() {
	static const civ3::NativeTable table{0, "sound library wave or AMB set (typed calls only)", nullptr, nullptr, 0};
	return civ3::Vtable(&table);
}
void close_library() {
	sound_initialized() = 0;
	sound_module() = 0;
}
uint32_t open_library() {
	sound_module() = 1;
	return 0;
}
uint32_t create_sound(gaddr<gaddr<SoundProxy>> out, gaddr<const char> filename, uint32_t type, uint32_t = 0) {
	if (!sound_initialized()) return 1;
	auto owner = std::make_shared<LibrarySound>();
	audio::Created created = audio::create({owner, &owner->controls}, civ3::host_text(filename), type);
	if (created.error) return created.error;
	owner->handle = std::move(created.sound);
	owner->sound.vtable = owner->sound.type == 8 ? playlist_vtable() : inner_vtable();
	if (out) civ3::deref(out) = civ3::pointer_from_host<SoundProxy>(&owner->sound);
	return 0;
}
uint32_t delete_sound(SoundProxy sound) {
	if (!sound_initialized().get()) return 1;
	return sound ? audio::destroy(civ3::engine::library_sound(sound)) : 0;
}
}
platform::audio::Sound& civ3::engine::library_sound(SoundProxy sound) {
	return *static_cast<LibrarySound*>(reinterpret_cast<civ3::SoundPlaylistLayout*>(&sound.native()))->handle;
}
uint32_t civ3::engine::sound_library_load() { return open_library(); }
uint32_t civ3::engine::sound_library_unload() { close_library(); return 0; }
uint32_t civ3::engine::sound_exports_clear() {
	sound_module() = 0;
	return 0;
}
uint32_t civ3::engine::sound_timer_initialize(uint32_t, uint32_t flags) {
	if (!sound_module().get()) return 4;
	audio::start_timer(flags);
	return 0;
}
uint32_t civ3::engine::sound_version() { return sound_module().get() ? audio::version : 0; }
uint32_t civ3::engine::sound_object_create(gaddr<gaddr<SoundProxy>> out, gaddr<const char> filename, uint32_t type) { return create_sound(out, filename, type); }
uint32_t civ3::engine::sound_object_delete(SoundProxy sound) { return delete_sound(sound); }
uint32_t civ3::engine::sound_open_device(uint32_t, uint32_t flags) {
	uint32_t result = open_library();
	if (result) return result;
	audio::start_timer(0);
	if (flags & 2) initialize_device(civ3::the_sound_midi_manager(), Device::midi);
	const SoundDevice wave = civ3::the_sound_wave_manager();
	result = wave.create_device(flags);
	if (!result) {
		result = audio::initialize_device(wave.device().get());
		if (result) wave.delete_device();
	}
	if (result) { close_library(); return result; }
	if (flags & 8) initialize_device(civ3::the_sound_input_manager(), Device::input);
	sound_initialized() = 1;
	return 0;
}
uint32_t civ3::engine::sound_shutdown() {
	if (!sound_initialized().get()) return 1;
	audio::stop_timer();
	while (const SoundProxy at = SoundProxy(sound_first().get())) {
		const SoundProxy sound = at;
		const civ3::SoundProxy inner = *sound.inner();
		if (inner) { delete_sound(inner); sound.inner() = nullptr; }
		const civ3::gaddr<const char> filename = sound.filename();
		if (filename) { release(filename); sound.filename() = nullptr; }
		if ((sound.flags().get() & 0x202) == 0x202) {
			unlink(sound, true);
			delete_sound(at);
		} else at.unlink_loaded_sound();
	}
	shutdown_device(civ3::the_sound_wave_manager());
	shutdown_device(civ3::the_sound_midi_manager());
	shutdown_device(civ3::the_sound_input_manager());
	close_library();
	return 0;
}
namespace {
uint32_t load_proxy(const SoundProxy& sound, gaddr<const char> filename, uint32_t depth = 0) {
	if (!sound_initialized().get()) return 1;
	civ3::SoundProxy inner = *sound.inner();
	if (!inner) {
		const uint32_t error = create_sound(sound.inner().ptr(), filename, 1, depth);
		if (error) return error;
		inner = *sound.inner();
	} else if (civ3::engine::library_sound(inner).is_loaded()) return 15;
	const uint32_t result = civ3::engine::library_sound(inner).load(civ3::host_text(filename));
	if (!result) {
		if (!(sound.flags().get() & 1)) {
			sound.flags() |= 1;
			sound.link_loaded_sound();
			if (sound.loop()) civ3::engine::library_sound(inner).set_loop(1);
		}
	} else sound.flags() &= ~1u;
	const gaddr<char> copy = duplicate(filename);
	const civ3::gaddr<const char> old = sound.filename();
	if (old) release(old);
	sound.filename() = copy;
	return result;
}
uint32_t wave_flags(const SoundProxy& sound, bool deferred) {
	const uint32_t flags = sound.wave_flags();
	uint32_t result = (flags & 1) != 0;
	if (sound.is_looping()) result |= 2;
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
uint32_t wave_load(const SoundProxy& sound, gaddr<const char> filename, bool deferred) {
	if (deferred && !filename) return 8;
	if (!sound.inner()) {
		const uint32_t error = create_sound(sound.inner().ptr(), filename, 1);
		if (error) return error;
	}
	const uint32_t flags = wave_flags(sound, deferred);
	inner_of(sound).set_flags(flags);
	if (deferred || !(sound.wave_flags().get() & 2)) {
		const uint32_t result = load_proxy(sound, filename);
		if (result) {
			delete_sound(*sound.inner());
			sound.inner() = nullptr;
			return result;
		}
		sound.length() = inner_of(sound).length_ms();
		if (!deferred) {
			inner_of(sound).set_volume(static_cast<uint32_t>(sound.volume().get()));
			inner_of(sound).set_pitch(static_cast<uint32_t>(sound.pitch().get()));
			inner_of(sound).set_pan(static_cast<uint32_t>(sound.pan().get()));
		}
	}
	return 0;
}
uint32_t wave_unload(const SoundProxy& sound, bool wave) {
	const uint32_t result = forward<&audio::Sound::unload>(sound, 0);
	if (wave) sound.inner() = nullptr;
	if (!wave || !(sound.wave_flags().get() & 2)) sound.unlink_loaded_sound();
	if (!wave) sound.inner() = nullptr;
	sound.flags() &= ~1u;
	return result;
}
}
uint32_t civ3::engine::sound_proxy_load(SoundProxy self, gaddr<const char> filename) { return load_proxy(self, filename); }
uint32_t civ3::engine::sound_proxy_unload(SoundProxy self) { return wave_unload(self, false); }
uint32_t civ3::engine::sound_wave_unload(SoundProxy self) { return wave_unload(self, true); }
uint32_t civ3::engine::sound_wave_load(SoundProxy self, gaddr<const char> filename) { return wave_load(self, filename, false); }
uint32_t civ3::engine::sound_wave_deferred_load(const civ3::SoundProxy sound) {
	return wave_load(sound, sound.filename(), true);
}
uint32_t civ3::engine::sound_play(const civ3::SoundProxy sound) {
	const uint32_t channel = sound.channel();
	const bool deferred = (sound.wave_flags().get() & 0x10) != 0;
	if (channel < 16) {
		const SoundChannel ch = civ3::the_sound_wave_manager().channel(channel);
		if (!ch.enabled() || ch.paused()) return 0x14;
		if (deferred) sound.set_volume(static_cast<uint32_t>(sound.volume().get()));
	}
	uint32_t result = 0;
	if (!sound.inner()) {
		if (!deferred) result = 0x14;
		else {
			wave_load(sound, sound.filename(), true);
			if (sound.inner()) result = inner_of(sound).play();
		}
	} else result = inner_of(sound).play();
	if (deferred) {
		sound.played_at() = platform::timer::milliseconds();
		sound.unlink_loaded_sound();
		sound.inner() = nullptr;
	}
	return result;
}
uint32_t civ3::engine::sound_is_playing(const civ3::SoundProxy sound) {
	if (!sound.inner() && (sound.wave_flags().get() & 0x10)) {
		const uint32_t start = sound.played_at();
		return start && platform::timer::milliseconds() - start < sound.length().get();
	}
	return forward<&audio::Sound::is_playing>(sound, 0);
}
uint32_t civ3::engine::sound_wave_configure(civ3::SoundProxy sound, gaddr<const char> filename, uint32_t flags) {
	if ((flags & 4) && (flags & 0x90)) return 0;
	const civ3::gaddr<const char> old = sound.filename();
	if (filename) {
		if (old) release(old);
		sound.filename() = duplicate(filename);
	}
	sound.wave_flags() = 0;
	if (flags & 4) {
		sound.wave_flags() |= 2;
		if (!sound.inner()) {
			if (!create_sound(sound.inner().ptr(), filename, 1)) {
				const uint32_t existing = sound.playback_flags();
				inner_of(sound).set_flags(existing);
				sound.link_loaded_sound();
			}
		}
		forward<&audio::Sound::set_flags>(sound, 0, flags);
	}
	if (flags & 1) sound.wave_flags() |= 1;
	if ((flags & 0x10) && !(flags & 4)) sound.wave_flags() |= 4;
	if (flags & 2) sound.set_loop(1);
	if (flags & 0x40) sound.wave_flags() |= 8;
	if (flags & 0x80) sound.wave_flags() |= 0x10;
	if (flags & 0x100) sound.wave_flags() |= 0x20;
	if (flags & 0x400) sound.wave_flags() |= 0x40;
	return 0;
}
uint32_t civ3::engine::sound_wave_open(civ3::SoundProxy self, gaddr<const char> filename, uint32_t flags) {
	self.prepare_open(filename, flags);
	return (flags & 4) ? 0 : self.finish_open();
}
namespace {
void destroy_channel(const SoundChannel& channel) {
	channel.vtable() = CIV3_VTABLE(sound_member_vtable);
	while (const SoundMember first = *channel.first()) {
		const SoundMember member = first;
		const SoundMember next = *member.next();
		const SoundProxy sound = *member.sound();
		channel.first() = next;
		if (next) next.previous() = 0;
		else channel.last() = 0;
		release(first);
		channel.count() -= 1;
		if (!sound) break;
	}
}
void destroy_device_base(const SoundDevice& device) {
	device.vtable() = CIV3_VTABLE(sound_device_vtable);
	const Device kind = device.device();
	if (kind != Device::none) audio::shutdown_device(kind);
}
void destroy_wave_manager(const SoundDevice& device) {
	device.vtable() = CIV3_VTABLE(sound_wave_manager_vtable);
	civ3::crt::eh_vector_destructor_iterator(device.channel(0).ptr(), sizeof(civ3::SoundChannelLayout), 16, civ3::code_of<&civ3::engine::sound_channel_destroy>());
	destroy_device_base(device);
}
void destroy_proxy(const SoundProxy& sound) {
	sound.vtable() = CIV3_VTABLE(sound_proxy_vtable);
	const civ3::gaddr<const char> filename = sound.filename();
	if (filename) { release(filename); sound.filename() = nullptr; }
	const civ3::SoundProxy inner = *sound.inner();
	if (inner) { delete_sound(inner); sound.inner() = nullptr; }
	unlink(sound, false);
	sound.vtable() = CIV3_VTABLE(sound_base_vtable);
}
void remove_channel(const SoundProxy& sound) {
	const uint32_t index = sound.channel();
	if (index >= 16) return;
	const SoundChannel channel = civ3::the_sound_wave_manager().channel(index);
	SoundMember at = *channel.first();
	while (at && at.sound().get() != sound) at = *at.next();
	if (at) {
		const SoundMember member = at;
		const SoundMember before = *member.previous(), after = *member.next();
		if (before) before.next() = after;
		else channel.first() = after;
		if (after) after.previous() = before;
		else channel.last() = before;
		channel.cursor() = after;
		release(at);
		channel.count() -= 1;
	}
	sound.channel() = 16;
}
void destroy_wave(const SoundProxy& sound) {
	sound.vtable() = CIV3_VTABLE(sound_wave_vtable);
	remove_channel(sound);
	const civ3::gaddr<const char> filename = sound.filename();
	if (filename) release(filename);
	sound.filename() = nullptr;
	unlink(sound, false);
	destroy_proxy(sound);
}
void destroy_stream(const SoundProxy& sound) {
	sound.vtable() = CIV3_VTABLE(sound_stream_vtable);
	const civ3::gaddr<const char> filename = sound.filename();
	if (filename) release(filename);
	sound.filename() = nullptr;
	const civ3::SoundProxy inner = *sound.inner();
	if (inner) delete_sound(inner);
	sound.inner() = nullptr;
	sound.pitch() = 0;
	destroy_proxy(sound);
}
}
uint32_t civ3::engine::sound_channel_destroy(SoundChannel self) { destroy_channel(self); return 0; }
uint32_t civ3::engine::sound_device_destroy(SoundDevice self) { destroy_device_base(self); return 0; }
uint32_t civ3::engine::sound_wave_manager_destroy(SoundDevice self) { destroy_wave_manager(self); return 0; }
uint32_t civ3::engine::sound_midi_manager_destroy(SoundDevice self) { destroy_device_base(self); return 0; }
uint32_t civ3::engine::sound_input_manager_destroy(SoundDevice self) { destroy_device_base(self); return 0; }
uint32_t civ3::engine::sound_base_destroy(SoundProxy self) { self.vtable() = CIV3_VTABLE(sound_base_vtable); return 0; }
uint32_t civ3::engine::sound_proxy_destroy(SoundProxy self) { destroy_proxy(self); return 0; }
uint32_t civ3::engine::sound_wave_destroy(SoundProxy self) { destroy_wave(self); return 0; }
uint32_t civ3::engine::sound_stream_destroy(SoundProxy self) { destroy_stream(self); return 0; }
uint32_t civ3::engine::sound_amb_destroy(SoundProxy self) { destroy_stream(self); return 0; }
civ3::SoundDevice civ3::engine::sound_device_delete(SoundDevice self, uint32_t flags) {
	destroy_device_base(self);
	if (flags & 1) release(self);
	return self;
}
civ3::SoundDevice civ3::engine::sound_wave_manager_delete(SoundDevice self, uint32_t flags) {
	destroy_wave_manager(self);
	if (flags & 1) release(self);
	return self;
}
civ3::SoundDevice civ3::engine::sound_midi_manager_delete(SoundDevice self, uint32_t flags) {
	destroy_device_base(self);
	if (flags & 1) release(self);
	return self;
}
civ3::SoundDevice civ3::engine::sound_input_manager_delete(SoundDevice self, uint32_t flags) {
	destroy_device_base(self);
	if (flags & 1) release(self);
	return self;
}
civ3::SoundProxy civ3::engine::sound_proxy_delete(SoundProxy self, uint32_t flags) {
	destroy_proxy(self);
	if (flags & 1) release(self);
	return self;
}
civ3::SoundProxy civ3::engine::sound_wave_delete(SoundProxy self, uint32_t flags) {
	destroy_wave(self);
	if (flags & 1) release(self);
	return self;
}
civ3::SoundProxy civ3::engine::sound_stream_delete(SoundProxy self, uint32_t flags) {
	destroy_stream(self);
	if (flags & 1) release(self);
	return self;
}
civ3::SoundProxy civ3::engine::sound_amb_delete(SoundProxy self, uint32_t flags) {
	destroy_stream(self);
	if (flags & 1) release(self);
	return self;
}
civ3::SoundProxy civ3::engine::sound_base_delete(SoundProxy self, uint32_t flags) {
	self.vtable() = CIV3_VTABLE(sound_base_vtable);
	if (flags & 1) release(self);
	return self;
}
uint32_t civ3::engine::sound_type(SoundProxy self) { return self.type(); }
uint32_t civ3::engine::sound_proxy_play(SoundProxy self) { return forward<&audio::Sound::play>(self, 0x14); }
uint32_t civ3::engine::sound_proxy_is_loaded(SoundProxy self) { return forward<&audio::Sound::is_loaded>(self, 0); }
uint32_t civ3::engine::sound_loop(SoundProxy self) { return forward<&audio::Sound::is_looping>(self, 0); }
uint32_t civ3::engine::sound_length(SoundProxy self) { return self.length(); }
uint32_t civ3::engine::sound_wave_create(civ3::SoundProxy sound, gaddr<const char> filename) {
	if (sound.inner()) return 12;
	const uint32_t error = create_sound(sound.inner().ptr(), filename, 1);
	if (!error) {
		const uint32_t flags = sound.playback_flags();
		inner_of(sound).set_flags(flags);
		sound.link_loaded_sound();
	}
	return error;
}
uint32_t civ3::engine::sound_wave_preload(const civ3::SoundProxy sound) {
	const civ3::gaddr<const char> filename = sound.filename();
	if (!filename) return 8;
	if (!sound.inner()) {
		const uint32_t error = create_sound(sound.inner().ptr(), filename, 1);
		if (error) return error;
	}
	uint32_t flags = (sound.wave_flags().get() & 1) != 0;
	if (sound.is_looping()) flags |= 2;
	inner_of(sound).set_flags(flags);
	const uint32_t result = inner_of(sound).load_from_stream();
	if (!result && !(sound.flags().get() & 1)) {
		sound.flags() |= 1;
		sound.link_loaded_sound();
		if (sound.loop()) inner_of(sound).set_loop(1);
	}
	return result;
}
uint32_t civ3::engine::sound_playlist_add(civ3::SoundPlaylist playlist, gaddr<const char> filename) {
	for (uint32_t i = 0; i < 40; ++i) {
		if (playlist.tracks()[i]) continue;
		playlist.tracks()[i] = duplicate(filename);
		return 0;
	}
	return 0x2b;
}
uint32_t civ3::engine::sound_playlist_clear(const civ3::SoundPlaylist playlist) {
	playlist.as<civ3::SoundProxy>().stop();
	for (uint32_t i = 0; i < 40; ++i) {
		const civ3::gaddr<char> track = playlist.tracks()[i];
		if (track) {
			release(track);
			playlist.tracks()[i] = nullptr;
		}
	}
	return 0;
}
uint32_t civ3::engine::sound_stream_unload(const civ3::SoundProxy sound) {
	uint32_t result = 0;
	const civ3::SoundProxy inner = *sound.inner();
	if (inner) {
		if (!sound.is_playing()) {
			civ3::engine::library_sound(inner).unload();
			delete_sound(inner);
		} else result = civ3::engine::library_sound(inner).unload();
		sound.inner() = nullptr;
	}
	sound.unlink_loaded_sound();
	sound.flags() &= ~1u;
	return result;
}
uint32_t civ3::engine::sound_amb_load(civ3::SoundProxy sound, gaddr<const char> path) {
	// Unloading can free the same name that the caller passes back in.
	// Keep the original's guest-local copy alive across those calls. The
	// original's copy is 0x100 bytes of its frame, which a resolved path of
	// up to 0x103 characters can run past; this one holds any.
	civ3::FixedString<0x104> name{};
	name.assign(civ3::chars(path));
	constexpr uint32_t depth = 0x108;
	uint32_t result = 0;
	if (sound.inner()) sound.unload();
	if (!sound.inner()) result = create_sound(sound.inner().ptr(), name.ptr(), 5, depth);
	if (!result) {
		const SoundProxy inner(sound.inner());
		inner.wave_flags_byte() = static_cast<uint8_t>((inner.wave_flags_byte().get() & ~1u) | (sound.wave_flags().get() & 1));
		result = load_proxy(sound, name.ptr(), depth);
		if (!result) {
			if (sound.wave_flags().get() & 2) {
				inner.wave_flags_byte() |= 2;
				const int32_t position = sound.pitch();
				if (position) inner.pitch() = position;
			}
			civ3::engine::library_sound(inner).set_volume(static_cast<uint32_t>(sound.volume().get()));
			civ3::engine::library_sound(inner).set_pan(static_cast<uint32_t>(sound.pan().get()));
		}
	}
	return result;
}
