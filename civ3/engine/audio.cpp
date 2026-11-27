// Exe-side sound proxies and channel policy.
#include "civ3/guest/bytes.h"
#include "civ3/engine/native/audio.h"
#include "civ3/engine/audio.h"
#include "civ3/crt/runtime.h"
#include "civ3/guest/override.h"
#include "platform/sound.h"

#include <memory>
#include "platform/timer.h"

#include <algorithm>
#include <utility>


namespace {
namespace snd = platform::host::snd;
using snd::Device;
using civ3::SoundProxy;
using civ3::SoundDevice;
using civ3::SoundChannel;
using civ3::SoundMember;
using civ3::gaddr;
// A block of the heap freed: a copy of a name, or an object of the sound's.
void release(rc::Cpu& c, civ3::gaddr<const void> p, uint32_t depth = 0) {
	civ3::direct_at<civ3::crt::operator_delete>(c, depth, p.as<void>());
}
template <class V> requires requires { typename V::Layout; } void release(rc::Cpu& c, const V& object, uint32_t depth = 0) {
	release(c, object.ptr(), depth);
}
civ3::gaddr<char> duplicate(rc::Cpu& c, civ3::gaddr<const char> text, uint32_t depth = 0) {
	const uint32_t n = static_cast<uint32_t>(civ3::Bytes(c, text).str().size()) + 1;
	const civ3::gaddr<char> out = civ3::direct_at<civ3::crt::operator_new>(c, depth, n).as<char>();
	civ3::Bytes(c, out).copy_forward(c, civ3::Bytes(c, text), n);
	return out;
}
template <auto Method, class... Args>
uint32_t forward(rc::Cpu& c, SoundProxy proxy, uint32_t absent, Args... args) {
	const SoundProxy inner(c, proxy.inner());
	return inner ? (inner.*Method)(c, std::move(args)...) : absent;
}
void unlink(rc::Cpu& c, const SoundProxy& sound, bool clear_owned) {
	if (!(sound.flags().get() & 2)) return;
	const SoundProxy before = *sound.previous(), after = *sound.next();
	if (before) before.next() = after;
	else civ3::sound_first(c).set(after);
	if (after) after.previous() = before;
	else civ3::sound_last(c).set(before);
	sound.previous() = 0;
	sound.next() = 0;
	sound.flags() &= clear_owned ? ~0x202u : ~2u;
}
uint32_t scaled_volume(rc::Cpu& c, uint32_t volume, uint32_t channel) {
	const double fraction = static_cast<double>(static_cast<int32_t>(volume)) * (1.0 / 127.0);
	const uint32_t channel_volume = civ3::the_sound_wave_manager(c).channel(channel).volume();
	return static_cast<uint32_t>(civ3::ftol(fraction * static_cast<double>(channel_volume)));
}
void apply_volume(rc::Cpu& c, const SoundProxy& sound) {
	if (sound.sound_type(c) == 8) {
		const uint32_t channel = sound.channel();
		const uint32_t volume = channel < 16 ? scaled_volume(c, static_cast<uint32_t>(sound.volume().get()), channel) :
			static_cast<uint32_t>(sound.volume().get());
		sound.set_music_volume(c, volume);
	} else sound.set_volume(c, static_cast<uint32_t>(sound.volume().get()));
}
template<class F> void members(rc::Cpu&, const SoundChannel& channel, F visit) {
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

uint32_t civ3::engine::sound_mixer_set_volume(rc::Cpu& c, SoundDevice self, uint32_t index, uint32_t volume) {
	if (index >= 16 || volume > 127) return 10;
	const SoundChannel channel = self.channel(index);
	channel.volume() = volume;
	members(c, channel, [&](const SoundProxy& sound) { apply_volume(c, sound); });
	return 0;
}
CIV3_ADAPTER(sound_mixer_set_volume, civ3::engine::sound_mixer_set_volume);
uint32_t civ3::engine::sound_mixer_enable(rc::Cpu& c, SoundDevice self, uint32_t index) {
	if (index >= 16) return 10;
	const SoundChannel channel = self.channel(index);
	if (!channel.enabled()) {
		members(c, channel, [&](const SoundProxy& sound) { sound.load(c, sound.filename().get()); });
		channel.enabled() = 1;
	}
	return 0;
}
CIV3_ADAPTER(sound_mixer_enable, civ3::engine::sound_mixer_enable);
uint32_t civ3::engine::sound_mixer_pause(rc::Cpu& c, SoundDevice self, uint32_t index) {
	if (index >= 16) return 10;
	const SoundChannel channel = self.channel(index);
	members(c, channel, [&](const SoundProxy& sound) { sound.stop(c); });
	channel.paused() = 1;
	return 0;
}
CIV3_ADAPTER(sound_mixer_pause, civ3::engine::sound_mixer_pause);
uint32_t civ3::engine::sound_mixer_unpause(rc::Cpu&, SoundDevice self, uint32_t index) {
	if (index >= 16) return 10;
	self.channel(index).paused() = 0;
	return 0;
}
CIV3_ADAPTER(sound_mixer_unpause, civ3::engine::sound_mixer_unpause);
uint32_t civ3::engine::sound_mixer_disable(rc::Cpu& c, SoundDevice self, uint32_t index) {
	if (index >= 16) return 10;
	const SoundChannel channel = self.channel(index);
	if (channel.enabled()) {
		members(c, channel, [&](const SoundProxy& sound) {
			if (sound.sound_type(c) == 8) sound.stop(c);
			else sound.unload(c);
		});
		channel.enabled() = 0;
	}
	return 0;
}
CIV3_ADAPTER(sound_mixer_disable, civ3::engine::sound_mixer_disable);
uint32_t civ3::engine::sound_mixer_disabled(rc::Cpu&, SoundDevice self, uint32_t index) { return index >= 16 || !self.channel(index).enabled(); }
CIV3_ADAPTER(sound_mixer_disabled, civ3::engine::sound_mixer_disabled);
uint32_t civ3::engine::sound_mixer_paused(rc::Cpu&, SoundDevice self, uint32_t index) { return index >= 16 || self.channel(index).paused(); }
CIV3_ADAPTER(sound_mixer_paused, civ3::engine::sound_mixer_paused);

uint32_t civ3::engine::sound_unlink_owned(rc::Cpu& c, SoundProxy proxy) {
	if (!proxy) return 10;
	unlink(c, proxy, true);
	return 0;
}
CIV3_ADAPTER(sound_unlink_owned, civ3::engine::sound_unlink_owned);
uint32_t civ3::engine::sound_unlink(rc::Cpu& c, civ3::SoundProxy sound) {
	unlink(c, sound, false);
	return 0;
}
CIV3_ADAPTER(sound_unlink, civ3::engine::sound_unlink);
uint32_t civ3::engine::sound_set_type(rc::Cpu&, civ3::SoundProxy sound, uint32_t type) {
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
CIV3_ADAPTER(sound_set_type, civ3::engine::sound_set_type);
uint32_t civ3::engine::sound_proxy_is_playing(rc::Cpu& c, SoundProxy self) { return forward<&SoundProxy::is_playing<>>(c, self, 0); }
CIV3_ADAPTER(sound_proxy_is_playing, civ3::engine::sound_proxy_is_playing);
uint32_t civ3::engine::sound_proxy_stop(rc::Cpu& c, SoundProxy self) { return forward<&SoundProxy::stop<>>(c, self, 0x14); }
CIV3_ADAPTER(sound_proxy_stop, civ3::engine::sound_proxy_stop);
uint32_t civ3::engine::sound_set_fade_time(rc::Cpu& c, civ3::SoundProxy sound, uint32_t duration) {
	if (!duration) return 10;
	sound.fade_time() = duration;
	forward<&SoundProxy::set_fade_duration<uint32_t>>(c, sound, 0, duration);
	return 0;
}
CIV3_ADAPTER(sound_set_fade_time, civ3::engine::sound_set_fade_time);
uint32_t civ3::engine::sound_fade_out(rc::Cpu& c, civ3::SoundProxy self, uint32_t duration) {
	if (!self.set_fade_duration(c, duration)) return self.start_fade(c);
	return 0;
}
CIV3_ADAPTER(sound_fade_out, civ3::engine::sound_fade_out);
uint32_t civ3::engine::sound_fade_in(rc::Cpu& c, civ3::SoundProxy self, uint32_t duration) {
	if (!self.set_fade_up_duration(c, duration)) return self.start_fade(c);
	return 0;
}
CIV3_ADAPTER(sound_fade_in, civ3::engine::sound_fade_in);
uint32_t civ3::engine::sound_set_pan(rc::Cpu& c, civ3::SoundProxy sound, uint32_t requested_pan) {
	const int32_t pan = std::clamp(static_cast<int32_t>(requested_pan), -64, 63);
	sound.pan() = pan;
	return forward<&SoundProxy::set_pan<uint32_t>>(c, sound, 0, static_cast<uint32_t>(pan));
}
CIV3_ADAPTER(sound_set_pan, civ3::engine::sound_set_pan);
uint32_t civ3::engine::sound_set_pitch(rc::Cpu& c, civ3::SoundProxy sound, uint32_t requested_pitch) {
	const int32_t pitch = std::clamp(static_cast<int32_t>(requested_pitch), -1200, 1200);
	sound.pitch() = pitch;
	forward<&SoundProxy::set_pitch<uint32_t>>(c, sound, 0, static_cast<uint32_t>(pitch));
	return 0;
}
CIV3_ADAPTER(sound_set_pitch, civ3::engine::sound_set_pitch);
uint32_t civ3::engine::sound_set_frequency(rc::Cpu& c, SoundProxy self, uint32_t frequency) {
	self.frequency() = frequency;
	return forward<&SoundProxy::set_frequency<uint32_t>>(c, self, 0x14, frequency);
}
CIV3_ADAPTER(sound_set_frequency, civ3::engine::sound_set_frequency);
uint32_t civ3::engine::sound_set_filename(rc::Cpu& c, civ3::SoundProxy sound, gaddr<const char> filename) {
	if (!filename) return 10;
	const civ3::gaddr<const char> old = sound.filename();
	if (old) release(c, old);
	sound.filename() = duplicate(c, filename);
	return 0;
}
CIV3_ADAPTER(sound_set_filename, civ3::engine::sound_set_filename);
uint32_t civ3::engine::sound_set_stream_position(rc::Cpu&, civ3::SoundProxy sound, uint32_t position) {
	const SoundProxy inner = *sound.inner();
	if (inner) inner.pitch() = static_cast<int32_t>(position);
	sound.pitch() = static_cast<int32_t>(position);
	return 0;
}
CIV3_ADAPTER(sound_set_stream_position, civ3::engine::sound_set_stream_position);
uint32_t civ3::engine::sound_set_stream_loop(rc::Cpu&, SoundProxy self, uint32_t loop) {
	do {
		const SoundProxy sound = self;
		sound.wave_flags_byte() = static_cast<uint8_t>((sound.wave_flags_byte().get() & ~1u) | (loop & 1));
		self = *sound.inner();
	} while (self);
	return 0;
}
CIV3_ADAPTER(sound_set_stream_loop, civ3::engine::sound_set_stream_loop);
uint32_t civ3::engine::sound_playlist_set_volume(rc::Cpu& c, civ3::SoundProxy sound, uint32_t requested_volume) {
	const uint32_t channel = sound.channel();
	const uint32_t volume = channel < 16 ? scaled_volume(c, requested_volume, channel) : requested_volume;
	return sound.set_music_volume(c, volume);
}
CIV3_ADAPTER(sound_playlist_set_volume, civ3::engine::sound_playlist_set_volume);
uint32_t civ3::engine::sound_stream_set_volume(rc::Cpu& c, civ3::SoundProxy sound, uint32_t requested_volume) {
	const uint32_t volume = requested_volume & 127;
	sound.volume() = static_cast<int32_t>(volume);
	const uint32_t channel = sound.channel();
	const uint32_t scaled = channel < 16 ? scaled_volume(c, volume, channel) : volume;
	return forward<&SoundProxy::set_volume<uint32_t>>(c, sound, 0, scaled);
}
CIV3_ADAPTER(sound_stream_set_volume, civ3::engine::sound_stream_set_volume);
uint32_t civ3::engine::sound_stream_play(rc::Cpu& c, const civ3::SoundProxy sound) {
	const uint32_t channel = sound.channel();
	if (channel < 16 && civ3::the_sound_wave_manager(c).channel(channel).paused()) return 0x14;
	return forward<&SoundProxy::play<>>(c, sound, 0x14);
}
CIV3_ADAPTER(sound_stream_play, civ3::engine::sound_stream_play);
uint32_t civ3::engine::sound_flags(rc::Cpu& c, const civ3::SoundProxy sound) {
	uint32_t flags = forward<&SoundProxy::playback_flags<>>(c, sound, 0);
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
CIV3_ADAPTER(sound_flags, civ3::engine::sound_flags);

uint32_t civ3::engine::sound_mark_live(rc::Cpu& c, const civ3::SoundProxy sound) {
	if (!sound.next() && !sound.previous()) {
		const SoundProxy last = SoundProxy(c, civ3::sound_last(c).get());
		sound.previous() = last;
		if (last) last.next() = sound;
		else civ3::sound_first(c).set(sound);
		civ3::sound_last(c).set(sound);
		sound.next() = 0;
		sound.flags() |= 2;
	}
	return 0;
}
CIV3_ADAPTER(sound_mark_live, civ3::engine::sound_mark_live);
uint32_t civ3::engine::sound_loaded(rc::Cpu&, SoundProxy self) { return (self.flags().get() & 1) ? 0xffffffffu : 0; }
CIV3_ADAPTER(sound_loaded, civ3::engine::sound_loaded);
uint32_t civ3::engine::sound_set_volume(rc::Cpu& c, civ3::SoundProxy sound, uint32_t requested_volume) {
	uint32_t volume = requested_volume & 127;
	sound.volume() = static_cast<int32_t>(volume);
	const uint32_t channel = sound.channel();
	if (channel < 16) volume = scaled_volume(c, volume, channel);
	// This base proxy stores the scaled volume a second time. The stream
	// override above deliberately retains the unscaled value instead.
	sound.volume() = static_cast<int32_t>(volume & 127);
	return forward<&SoundProxy::set_volume<uint32_t>>(c, sound, 0, volume);
}
CIV3_ADAPTER(sound_set_volume, civ3::engine::sound_set_volume);
uint32_t civ3::engine::sound_set_loop(rc::Cpu& c, SoundProxy self, uint32_t loop) {
	self.loop() = loop;
	return forward<&SoundProxy::set_loop<uint32_t>>(c, self, 0, loop);
}
CIV3_ADAPTER(sound_set_loop, civ3::engine::sound_set_loop);
uint32_t civ3::engine::sound_set_start_delay(rc::Cpu& c, SoundProxy self, uint32_t delay) {
	// Original sound.dll slot 19 (0x1005b84c) reaches the wave delay store at 0x1003c374.
	self.delay() = delay;
	return forward<&SoundProxy::set_delay<uint32_t>>(c, self, 0, delay);
}
CIV3_ADAPTER(sound_set_start_delay, civ3::engine::sound_set_start_delay);
uint32_t civ3::engine::sound_set_fade_up_time(rc::Cpu& c, SoundProxy self, uint32_t duration) {
	if (!duration) return 10;
	self.fade_time() = duration;
	forward<&SoundProxy::set_fade_up_duration<uint32_t>>(c, self, 0, duration);
	return 0;
}
CIV3_ADAPTER(sound_set_fade_up_time, civ3::engine::sound_set_fade_up_time);
uint32_t civ3::engine::sound_start_fade(rc::Cpu& c, const civ3::SoundProxy sound) {
	return sound.fade_time() ? forward<&SoundProxy::start_fade<>>(c, sound, 0x13) : 0x13;
}
CIV3_ADAPTER(sound_start_fade, civ3::engine::sound_start_fade);
uint32_t civ3::engine::sound_set_flags(rc::Cpu& c, const civ3::SoundProxy sound, const uint32_t flags) {
	if (flags & 2) sound.loop() = 1;
	if (flags & 1) sound.wave_flags() |= 1;
	if (flags & 4) sound.wave_flags() |= 2;
	if (flags & 0x40) sound.wave_flags() |= 8;
	if (flags & 0x80) sound.wave_flags() |= 0x10;
	if (!(flags & 4) && (flags & 0x10)) sound.wave_flags() |= 4;
	if (!(flags & 4) && (flags & 0x100)) sound.wave_flags() |= 0x20;
	if (flags & 0x400) sound.wave_flags() |= 0x40;
	forward<&SoundProxy::set_playback_flags<uint32_t>>(c, sound, 0, flags);
	return 0;
}
CIV3_ADAPTER(sound_set_flags, civ3::engine::sound_set_flags);

namespace {
void device_base(rc::Cpu& c, const SoundDevice& device, civ3::Vtable vtable) {
	device.vtable() = vtable;
	device.device_id() = 0;
	device.volume() = 127;
	device.reserved_c() = 0;
	device.reserved_10() = 0;
	device.device() = Device::none;
	device.reserved_18() = 0;
	device.reserved_1c() = 0;
	(void)c;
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
uint32_t device_create(rc::Cpu& c, const SoundDevice& device, Device kind) {
	if (device.device().get() != Device::none) return 12;
	if (!civ3::sound_module(c).get()) return 0x14;
	const uint32_t error = snd::create_device(kind);
	if (!error) device.device() = kind;
	return error;
}
uint32_t device_delete(rc::Cpu& c, const SoundDevice& device) {
	const Device kind = device.device();
	if (kind == Device::none || !civ3::sound_module(c).get()) return 0x14;
	snd::delete_device(kind);
	device.device() = Device::none;
	return 0;
}
uint32_t initialize_device(rc::Cpu& c, const SoundDevice& device, Device kind) {
	const uint32_t error = device_create(c, device, kind);
	if (error) return error;
	const uint32_t result = snd::initialize_device(kind);
	if (result) device_delete(c, device);
	return result;
}
uint32_t shutdown_device(rc::Cpu& c, const SoundDevice& device) {
	const Device kind = device.device();
	if (kind != Device::none) {
		snd::shutdown_device(kind);
		device_delete(c, device);
	}
	return 0;
}
}
civ3::SoundDevice civ3::engine::sound_device_construct(rc::Cpu& c, SoundDevice self) { device_base(c, self, CIV3_VTABLE(sound_device_vtable)); return self; }
CIV3_ADAPTER(sound_device_construct, civ3::engine::sound_device_construct);
civ3::SoundDevice civ3::engine::sound_wave_manager_construct(rc::Cpu& c, const civ3::SoundDevice device) {
	device_base(c, device, CIV3_VTABLE(sound_wave_manager_vtable));
	civ3::direct<civ3::crt::eh_vector_constructor_iterator>(c, device.channel(0).ptr(), sizeof(civ3::SoundChannelLayout), 16,
		civ3::code_of<&civ3::engine::sound_channel_construct>(), civ3::code_of<&civ3::engine::sound_channel_destroy>());
	device.reserved_20() = 0;
	return device;
}
CIV3_ADAPTER(sound_wave_manager_construct, civ3::engine::sound_wave_manager_construct);
civ3::SoundDevice civ3::engine::sound_midi_manager_construct(rc::Cpu& c, SoundDevice self) { device_base(c, self, CIV3_VTABLE(sound_midi_manager_vtable)); return self; }
CIV3_ADAPTER(sound_midi_manager_construct, civ3::engine::sound_midi_manager_construct);
civ3::SoundDevice civ3::engine::sound_input_manager_construct(rc::Cpu& c, SoundDevice self) { device_base(c, self, CIV3_VTABLE(sound_input_manager_vtable)); return self; }
CIV3_ADAPTER(sound_input_manager_construct, civ3::engine::sound_input_manager_construct);
civ3::SoundChannel civ3::engine::sound_channel_construct(rc::Cpu&, const civ3::SoundChannel channel) {
	channel.vtable() = CIV3_VTABLE(sound_member_vtable);
	channel.first() = channel.last() = channel.cursor() = 0;
	channel.count() = 0;
	channel.volume() = 127;
	channel.enabled() = 1;
	return channel;
}
CIV3_ADAPTER(sound_channel_construct, civ3::engine::sound_channel_construct);
civ3::SoundProxy civ3::engine::sound_base_construct(rc::Cpu&, SoundProxy self) { sound_base(self); return self; }
CIV3_ADAPTER(sound_base_construct, civ3::engine::sound_base_construct);
civ3::SoundProxy civ3::engine::sound_proxy_construct(rc::Cpu&, SoundProxy self) { proxy_base(self); return self; }
CIV3_ADAPTER(sound_proxy_construct, civ3::engine::sound_proxy_construct);
civ3::SoundProxy civ3::engine::sound_wave_construct(rc::Cpu&, const civ3::SoundProxy sound) {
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
CIV3_ADAPTER(sound_wave_construct, civ3::engine::sound_wave_construct);
civ3::SoundProxy civ3::engine::sound_stream_construct(rc::Cpu&, const civ3::SoundProxy sound) {
	proxy_base(sound);
	sound.vtable() = CIV3_VTABLE(sound_stream_vtable);
	sound.wave_flags_byte() = 1;
	sound.flags() |= 8;
	sound.pitch() = 0;
	return sound;
}
CIV3_ADAPTER(sound_stream_construct, civ3::engine::sound_stream_construct);
civ3::SoundProxy civ3::engine::sound_amb_construct(rc::Cpu&, const civ3::SoundProxy sound) {
	proxy_base(sound);
	sound.vtable() = CIV3_VTABLE(sound_amb_vtable);
	sound.wave_flags_byte() = 1;
	sound.pitch() = 0;
	sound.flags() = 0x28;
	sound.type() = 5;
	return sound;
}
CIV3_ADAPTER(sound_amb_construct, civ3::engine::sound_amb_construct);
uint32_t civ3::engine::sound_wave_device_create(rc::Cpu& c, SoundDevice self, uint32_t) { return device_create(c, self, Device::wave); }
CIV3_ADAPTER(sound_wave_device_create, civ3::engine::sound_wave_device_create);
uint32_t civ3::engine::sound_wave_device_delete(rc::Cpu& c, SoundDevice self) { return device_delete(c, self); }
CIV3_ADAPTER(sound_wave_device_delete, civ3::engine::sound_wave_device_delete);
uint32_t civ3::engine::sound_midi_device_create(rc::Cpu& c, SoundDevice self, uint32_t) { return device_create(c, self, Device::midi); }
CIV3_ADAPTER(sound_midi_device_create, civ3::engine::sound_midi_device_create);
uint32_t civ3::engine::sound_midi_device_delete(rc::Cpu& c, SoundDevice self) { return device_delete(c, self); }
CIV3_ADAPTER(sound_midi_device_delete, civ3::engine::sound_midi_device_delete);
uint32_t civ3::engine::sound_wave_device_initialize(rc::Cpu& c, civ3::SoundDevice self, uint32_t, uint32_t flags) {
	const uint32_t error = self.create_device(c, flags);
	if (error) return error;
	const uint32_t result = snd::initialize_device(self.device().get());
	if (result) self.delete_device(c);
	return result;
}
CIV3_ADAPTER(sound_wave_device_initialize, civ3::engine::sound_wave_device_initialize);
uint32_t civ3::engine::sound_midi_device_initialize(rc::Cpu& c, SoundDevice self, uint32_t, uint32_t) { return initialize_device(c, self, Device::midi); }
CIV3_ADAPTER(sound_midi_device_initialize, civ3::engine::sound_midi_device_initialize);
uint32_t civ3::engine::sound_wave_device_shutdown(rc::Cpu& c, SoundDevice self) { return shutdown_device(c, self); }
CIV3_ADAPTER(sound_wave_device_shutdown, civ3::engine::sound_wave_device_shutdown);
uint32_t civ3::engine::sound_midi_device_shutdown(rc::Cpu& c, SoundDevice self) { return shutdown_device(c, self); }
CIV3_ADAPTER(sound_midi_device_shutdown, civ3::engine::sound_midi_device_shutdown);
civ3::gaddr<void> civ3::engine::sound_wave_device_direct_sound(rc::Cpu&, SoundDevice) {
	// The software mixer has no DirectSound interface.
	return nullptr;
}
CIV3_ADAPTER(sound_wave_device_direct_sound, civ3::engine::sound_wave_device_direct_sound);

uint32_t civ3::engine::sound_member_add(rc::Cpu& c, gaddr<void> self, SoundProxy sound) {
	// This method starts at the channel's list header, eight bytes in.
	const SoundChannel channel(c, (self.as<uint8_t>() - offsetof(civ3::SoundChannelLayout, vtable)).as<SoundChannel>());
	const SoundMember at = SoundMember(c, civ3::direct<civ3::crt::operator_new>(c, sizeof(civ3::SoundMemberLayout)).as<SoundMember>());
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
CIV3_ADAPTER(sound_member_add, civ3::engine::sound_member_add);
uint32_t civ3::engine::sound_mixer_add(rc::Cpu& c, SoundDevice self, uint32_t index, civ3::SoundProxy sound) {
	if (index >= 16 || !sound) return 10;
	const SoundChannel channel = self.channel(index);
	const SoundMember at = SoundMember(c, civ3::direct<civ3::crt::operator_new>(c, sizeof(civ3::SoundMemberLayout)).as<SoundMember>());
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
	apply_volume(c, sound);
	return 0;
}
CIV3_ADAPTER(sound_mixer_add, civ3::engine::sound_mixer_add);
uint32_t civ3::engine::sound_mixer_remove(rc::Cpu& c, SoundDevice self, civ3::SoundProxy sound) {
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
		release(c, at);
		channel.count() -= 1;
	}
	sound.channel() = 16;
	return 0;
}
CIV3_ADAPTER(sound_mixer_remove, civ3::engine::sound_mixer_remove);

namespace {
// The platform holds an aliasing shared_ptr to controls. The header and the
// track names it exposes therefore survive until the mixer releases the sound.
struct LibrarySound : civ3::SoundPlaylistLayout {
	snd::Sound controls{
		sound.volume, sound.pan, sound.pitch,
		sound.loop, sound.delay, sound.fade_time, sound.channel,
		sound.flags, sound.type, sound.wave_flags,
		[this](uint32_t index) { return civ3::host_text(tracks[index]); }
	};
};

template <auto Methods, size_t Slot>
uintptr_t sound_method(rc::Cpu&, uint32_t, std::span<const uintptr_t> values, bool) {
	auto& owner = *static_cast<LibrarySound*>(reinterpret_cast<civ3::SoundPlaylistLayout*>(values.front()));
	snd::MethodArgs args;
	if (values.size() > 1) {
		if constexpr (Slot == 4) args.filename = reinterpret_cast<const char*>(values[1]);
		else args.value = static_cast<uint32_t>(values[1]);
	}
	if (values.size() > 2) args.start = static_cast<uint32_t>(values[2]);
	if (values.size() > 3) args.duration = static_cast<uint32_t>(values[3]);
	return Methods()[Slot](owner.controls, args);
}

template <auto Methods, size_t... I>
civ3::Vtable sound_table(const char* name, std::index_sequence<I...>) {
	static const civ3::VtableSlot slots[]{
		{civ3::VtableSlotKind::function, name, 0, &sound_method<Methods, I>, nullptr}...
	};
	static const civ3::NativeTable table{0, name, slots, nullptr, sizeof...(I)};
	return civ3::Vtable(&table);
}
void close_library(rc::Cpu& c) {
	civ3::sound_initialized(c) = 0;
	civ3::sound_module(c) = 0;
}
uint32_t open_library(rc::Cpu& c) {
	civ3::sound_module(c) = 1;
	return 0;
}
uint32_t create_sound(rc::Cpu& c, gaddr<gaddr<SoundProxy>> out, gaddr<const char> filename, uint32_t type, uint32_t = 0) {
	if (!civ3::sound_initialized(c)) return 1;
	auto owner = std::make_shared<LibrarySound>();
	const uint32_t error = snd::create_sound({owner, &owner->controls}, civ3::host_text(c, filename), type);
	if (error) return error;
	switch (owner->sound.type) {
	case 1: owner->sound.vtable = sound_table<snd::wave_methods>("wave", std::make_index_sequence<61>{}); break;
	case 5: owner->sound.vtable = sound_table<snd::amb_methods>("ambient", std::make_index_sequence<78>{}); break;
	case 8: owner->sound.vtable = sound_table<snd::playlist_methods>("playlist", std::make_index_sequence<36>{}); break;
	}
	if (out) civ3::deref(c, out) = civ3::pointer_from_host<SoundProxy>(c, &owner->sound);
	return 0;
}
uint32_t delete_sound(rc::Cpu& c, SoundProxy sound) {
	if (!civ3::sound_initialized(c).get()) return 1;
	return sound ? snd::delete_sound(static_cast<LibrarySound*>(reinterpret_cast<civ3::SoundPlaylistLayout*>(&sound.native()))->controls) : 0;
}
}
uint32_t civ3::engine::sound_library_load(rc::Cpu& c) { return open_library(c); }
CIV3_ADAPTER(sound_library_load, civ3::engine::sound_library_load);
uint32_t civ3::engine::sound_library_unload(rc::Cpu& c) { close_library(c); return 0; }
CIV3_ADAPTER(sound_library_unload, civ3::engine::sound_library_unload);
uint32_t civ3::engine::sound_exports_clear(rc::Cpu& c) {
	civ3::sound_module(c) = 0;
	return 0;
}
CIV3_ADAPTER(sound_exports_clear, civ3::engine::sound_exports_clear);
uint32_t civ3::engine::sound_timer_initialize(rc::Cpu& c, uint32_t, uint32_t flags) {
	if (!civ3::sound_module(c).get()) return 4;
	snd::start_timer(flags);
	return 0;
}
CIV3_ADAPTER(sound_timer_initialize, civ3::engine::sound_timer_initialize);
uint32_t civ3::engine::sound_version(rc::Cpu& c) { return civ3::sound_module(c).get() ? snd::version : 0; }
CIV3_ADAPTER(sound_version, civ3::engine::sound_version);
uint32_t civ3::engine::sound_object_create(rc::Cpu& c, gaddr<gaddr<SoundProxy>> out, gaddr<const char> filename, uint32_t type) { return create_sound(c, out, filename, type); }
CIV3_ADAPTER(sound_object_create, civ3::engine::sound_object_create);
uint32_t civ3::engine::sound_object_delete(rc::Cpu& c, SoundProxy sound) { return delete_sound(c, sound); }
CIV3_ADAPTER(sound_object_delete, civ3::engine::sound_object_delete);
uint32_t civ3::engine::sound_open_device(rc::Cpu& c, uint32_t, uint32_t flags) {
	uint32_t result = open_library(c);
	if (result) return result;
	snd::start_timer(0);
	if (flags & 2) initialize_device(c, civ3::the_sound_midi_manager(c), Device::midi);
	const SoundDevice wave = civ3::the_sound_wave_manager(c);
	result = wave.create_device(c, flags);
	if (!result) {
		result = snd::initialize_device(wave.device().get());
		if (result) wave.delete_device(c);
	}
	if (result) { close_library(c); return result; }
	if (flags & 8) initialize_device(c, civ3::the_sound_input_manager(c), Device::input);
	civ3::sound_initialized(c) = 1;
	return 0;
}
CIV3_ADAPTER(sound_open_device, civ3::engine::sound_open_device);
uint32_t civ3::engine::sound_shutdown(rc::Cpu& c) {
	if (!civ3::sound_initialized(c).get()) return 1;
	snd::stop_timer();
	while (const SoundProxy at = SoundProxy(c, civ3::sound_first(c).get())) {
		const SoundProxy sound = at;
		const civ3::SoundProxy inner = *sound.inner();
		if (inner) { delete_sound(c, inner); sound.inner() = nullptr; }
		const civ3::gaddr<const char> filename = sound.filename();
		if (filename) { release(c, filename); sound.filename() = nullptr; }
		if ((sound.flags().get() & 0x202) == 0x202) {
			unlink(c, sound, true);
			delete_sound(c, at);
		} else at.unlink_loaded_sound(c);
	}
	shutdown_device(c, civ3::the_sound_wave_manager(c));
	shutdown_device(c, civ3::the_sound_midi_manager(c));
	shutdown_device(c, civ3::the_sound_input_manager(c));
	close_library(c);
	return 0;
}
CIV3_ADAPTER(sound_shutdown, civ3::engine::sound_shutdown);

namespace {
uint32_t load_proxy(rc::Cpu& c, const SoundProxy& sound, gaddr<const char> filename, uint32_t depth = 0) {
	if (!civ3::sound_initialized(c).get()) return 1;
	civ3::SoundProxy inner = *sound.inner();
	if (!inner) {
		const uint32_t error = create_sound(c, sound.inner().ptr(), filename, 1, depth);
		if (error) return error;
		inner = *sound.inner();
	} else if (inner.is_loaded_at(c, depth)) return 15;
	const uint32_t result = inner.load_at(c, depth, filename);
	if (!result) {
		if (!(sound.flags().get() & 1)) {
			sound.flags() |= 1;
			sound.link_loaded_sound_at(c, depth);
			if (sound.loop()) inner.set_loop_at(c, depth, 1);
		}
	} else sound.flags() &= ~1u;
	const gaddr<char> copy = duplicate(c, filename, depth);
	const civ3::gaddr<const char> old = sound.filename();
	if (old) release(c, old, depth);
	sound.filename() = copy;
	return result;
}
uint32_t wave_flags(rc::Cpu& c, const SoundProxy& sound, bool deferred) {
	const uint32_t flags = sound.wave_flags();
	uint32_t result = (flags & 1) != 0;
	if (sound.is_looping(c)) result |= 2;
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
uint32_t wave_load(rc::Cpu& c, const SoundProxy& sound, gaddr<const char> filename, bool deferred) {
	if (deferred && !filename) return 8;
	if (!sound.inner()) {
		const uint32_t error = create_sound(c, sound.inner().ptr(), filename, 1);
		if (error) return error;
	}
	const uint32_t flags = wave_flags(c, sound, deferred);
	civ3::SoundProxy(c, sound.inner()).set_playback_flags(c, flags);
	if (deferred || !(sound.wave_flags().get() & 2)) {
		const uint32_t result = load_proxy(c, sound, filename);
		if (result) {
			delete_sound(c, *sound.inner());
			sound.inner() = nullptr;
			return result;
		}
		sound.length() = civ3::SoundProxy(c, sound.inner()).length_ms(c);
		if (!deferred) {
			civ3::SoundProxy(c, sound.inner()).set_volume(c, static_cast<uint32_t>(sound.volume().get()));
			civ3::SoundProxy(c, sound.inner()).set_pitch(c, static_cast<uint32_t>(sound.pitch().get()));
			civ3::SoundProxy(c, sound.inner()).set_pan(c, static_cast<uint32_t>(sound.pan().get()));
		}
	}
	return 0;
}
uint32_t wave_unload(rc::Cpu& c, const SoundProxy& sound, bool wave) {
	const uint32_t result = forward<&SoundProxy::unload<>>(c, sound, 0);
	if (wave) sound.inner() = nullptr;
	if (!wave || !(sound.wave_flags().get() & 2)) sound.unlink_loaded_sound(c);
	if (!wave) sound.inner() = nullptr;
	sound.flags() &= ~1u;
	return result;
}
}
uint32_t civ3::engine::sound_proxy_load(rc::Cpu& c, SoundProxy self, gaddr<const char> filename) { return load_proxy(c, self, filename); }
CIV3_ADAPTER(sound_proxy_load, civ3::engine::sound_proxy_load);
uint32_t civ3::engine::sound_proxy_unload(rc::Cpu& c, SoundProxy self) { return wave_unload(c, self, false); }
CIV3_ADAPTER(sound_proxy_unload, civ3::engine::sound_proxy_unload);
uint32_t civ3::engine::sound_wave_unload(rc::Cpu& c, SoundProxy self) { return wave_unload(c, self, true); }
CIV3_ADAPTER(sound_wave_unload, civ3::engine::sound_wave_unload);
uint32_t civ3::engine::sound_wave_load(rc::Cpu& c, SoundProxy self, gaddr<const char> filename) { return wave_load(c, self, filename, false); }
CIV3_ADAPTER(sound_wave_load, civ3::engine::sound_wave_load);
uint32_t civ3::engine::sound_wave_deferred_load(rc::Cpu& c, const civ3::SoundProxy sound) {
	return wave_load(c, sound, sound.filename(), true);
}
CIV3_ADAPTER(sound_wave_deferred_load, civ3::engine::sound_wave_deferred_load);
uint32_t civ3::engine::sound_play(rc::Cpu& c, const civ3::SoundProxy sound) {
	const uint32_t channel = sound.channel();
	const bool deferred = (sound.wave_flags().get() & 0x10) != 0;
	if (channel < 16) {
		const SoundChannel ch = civ3::the_sound_wave_manager(c).channel(channel);
		if (!ch.enabled() || ch.paused()) return 0x14;
		if (deferred) sound.set_volume(c, static_cast<uint32_t>(sound.volume().get()));
	}
	uint32_t result = 0;
	if (!sound.inner()) {
		if (!deferred) result = 0x14;
		else {
			wave_load(c, sound, sound.filename(), true);
			if (sound.inner()) result = civ3::SoundProxy(c, sound.inner()).play(c);
		}
	} else result = civ3::SoundProxy(c, sound.inner()).play(c);
	if (deferred) {
		sound.played_at() = platform::timer::milliseconds(c);
		sound.unlink_loaded_sound(c);
		sound.inner() = nullptr;
	}
	return result;
}
CIV3_ADAPTER(sound_play, civ3::engine::sound_play);
uint32_t civ3::engine::sound_is_playing(rc::Cpu& c, const civ3::SoundProxy sound) {
	if (!sound.inner() && (sound.wave_flags().get() & 0x10)) {
		const uint32_t start = sound.played_at();
		return start && platform::timer::milliseconds(c) - start < sound.length().get();
	}
	return forward<&SoundProxy::is_playing<>>(c, sound, 0);
}
CIV3_ADAPTER(sound_is_playing, civ3::engine::sound_is_playing);
uint32_t civ3::engine::sound_wave_configure(rc::Cpu& c, civ3::SoundProxy sound, gaddr<const char> filename, uint32_t flags) {
	if ((flags & 4) && (flags & 0x90)) return 0;
	const civ3::gaddr<const char> old = sound.filename();
	if (filename) {
		if (old) release(c, old);
		sound.filename() = duplicate(c, filename);
	}
	sound.wave_flags() = 0;
	if (flags & 4) {
		sound.wave_flags() |= 2;
		if (!sound.inner()) {
			if (!create_sound(c, sound.inner().ptr(), filename, 1)) {
				const uint32_t existing = sound.playback_flags(c);
				civ3::SoundProxy(c, sound.inner()).set_playback_flags(c, existing);
				sound.link_loaded_sound(c);
			}
		}
		forward<&SoundProxy::set_playback_flags<uint32_t>>(c, sound, 0, flags);
	}
	if (flags & 1) sound.wave_flags() |= 1;
	if ((flags & 0x10) && !(flags & 4)) sound.wave_flags() |= 4;
	if (flags & 2) sound.set_loop(c, 1);
	if (flags & 0x40) sound.wave_flags() |= 8;
	if (flags & 0x80) sound.wave_flags() |= 0x10;
	if (flags & 0x100) sound.wave_flags() |= 0x20;
	if (flags & 0x400) sound.wave_flags() |= 0x40;
	return 0;
}
CIV3_ADAPTER(sound_wave_configure, civ3::engine::sound_wave_configure);
uint32_t civ3::engine::sound_wave_open(rc::Cpu& c, civ3::SoundProxy self, gaddr<const char> filename, uint32_t flags) {
	self.prepare_open(c, filename, flags);
	return (flags & 4) ? 0 : self.finish_open(c);
}
CIV3_ADAPTER(sound_wave_open, civ3::engine::sound_wave_open);

namespace {
void destroy_channel(rc::Cpu& c, const SoundChannel& channel) {
	channel.vtable() = CIV3_VTABLE(sound_member_vtable);
	while (const SoundMember first = *channel.first()) {
		const SoundMember member = first;
		const SoundMember next = *member.next();
		const SoundProxy sound = *member.sound();
		channel.first() = next;
		if (next) next.previous() = 0;
		else channel.last() = 0;
		release(c, first);
		channel.count() -= 1;
		if (!sound) break;
	}
}
void destroy_device_base(rc::Cpu&, const SoundDevice& device) {
	device.vtable() = CIV3_VTABLE(sound_device_vtable);
	const Device kind = device.device();
	if (kind != Device::none) snd::shutdown_device(kind);
}
void destroy_wave_manager(rc::Cpu& c, const SoundDevice& device) {
	device.vtable() = CIV3_VTABLE(sound_wave_manager_vtable);
	civ3::direct<civ3::crt::eh_vector_destructor_iterator>(c, device.channel(0).ptr(), sizeof(civ3::SoundChannelLayout), 16,
		civ3::code_of<&civ3::engine::sound_channel_destroy>());
	destroy_device_base(c, device);
}
void destroy_proxy(rc::Cpu& c, const SoundProxy& sound) {
	sound.vtable() = CIV3_VTABLE(sound_proxy_vtable);
	const civ3::gaddr<const char> filename = sound.filename();
	if (filename) { release(c, filename); sound.filename() = nullptr; }
	const civ3::SoundProxy inner = *sound.inner();
	if (inner) { delete_sound(c, inner); sound.inner() = nullptr; }
	unlink(c, sound, false);
	sound.vtable() = CIV3_VTABLE(sound_base_vtable);
}
void remove_channel(rc::Cpu& c, const SoundProxy& sound) {
	const uint32_t index = sound.channel();
	if (index >= 16) return;
	const SoundChannel channel = civ3::the_sound_wave_manager(c).channel(index);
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
		release(c, at);
		channel.count() -= 1;
	}
	sound.channel() = 16;
}
void destroy_wave(rc::Cpu& c, const SoundProxy& sound) {
	sound.vtable() = CIV3_VTABLE(sound_wave_vtable);
	remove_channel(c, sound);
	const civ3::gaddr<const char> filename = sound.filename();
	if (filename) release(c, filename);
	sound.filename() = nullptr;
	unlink(c, sound, false);
	destroy_proxy(c, sound);
}
void destroy_stream(rc::Cpu& c, const SoundProxy& sound) {
	sound.vtable() = CIV3_VTABLE(sound_stream_vtable);
	const civ3::gaddr<const char> filename = sound.filename();
	if (filename) release(c, filename);
	sound.filename() = nullptr;
	const civ3::SoundProxy inner = *sound.inner();
	if (inner) delete_sound(c, inner);
	sound.inner() = nullptr;
	sound.pitch() = 0;
	destroy_proxy(c, sound);
}
}
uint32_t civ3::engine::sound_channel_destroy(rc::Cpu& c, SoundChannel self) { destroy_channel(c, self); return 0; }
CIV3_ADAPTER(sound_channel_destroy, civ3::engine::sound_channel_destroy);
uint32_t civ3::engine::sound_device_destroy(rc::Cpu& c, SoundDevice self) { destroy_device_base(c, self); return 0; }
CIV3_ADAPTER(sound_device_destroy, civ3::engine::sound_device_destroy);
uint32_t civ3::engine::sound_wave_manager_destroy(rc::Cpu& c, SoundDevice self) { destroy_wave_manager(c, self); return 0; }
CIV3_ADAPTER(sound_wave_manager_destroy, civ3::engine::sound_wave_manager_destroy);
uint32_t civ3::engine::sound_midi_manager_destroy(rc::Cpu& c, SoundDevice self) { destroy_device_base(c, self); return 0; }
CIV3_ADAPTER(sound_midi_manager_destroy, civ3::engine::sound_midi_manager_destroy);
uint32_t civ3::engine::sound_input_manager_destroy(rc::Cpu& c, SoundDevice self) { destroy_device_base(c, self); return 0; }
CIV3_ADAPTER(sound_input_manager_destroy, civ3::engine::sound_input_manager_destroy);
uint32_t civ3::engine::sound_base_destroy(rc::Cpu&, SoundProxy self) { self.vtable() = CIV3_VTABLE(sound_base_vtable); return 0; }
CIV3_ADAPTER(sound_base_destroy, civ3::engine::sound_base_destroy);
uint32_t civ3::engine::sound_proxy_destroy(rc::Cpu& c, SoundProxy self) { destroy_proxy(c, self); return 0; }
CIV3_ADAPTER(sound_proxy_destroy, civ3::engine::sound_proxy_destroy);
uint32_t civ3::engine::sound_wave_destroy(rc::Cpu& c, SoundProxy self) { destroy_wave(c, self); return 0; }
CIV3_ADAPTER(sound_wave_destroy, civ3::engine::sound_wave_destroy);
uint32_t civ3::engine::sound_stream_destroy(rc::Cpu& c, SoundProxy self) { destroy_stream(c, self); return 0; }
CIV3_ADAPTER(sound_stream_destroy, civ3::engine::sound_stream_destroy);
uint32_t civ3::engine::sound_amb_destroy(rc::Cpu& c, SoundProxy self) { destroy_stream(c, self); return 0; }
CIV3_ADAPTER(sound_amb_destroy, civ3::engine::sound_amb_destroy);
civ3::SoundDevice civ3::engine::sound_device_delete(rc::Cpu& c, SoundDevice self, uint32_t flags) {
	destroy_device_base(c, self);
	if (flags & 1) release(c, self);
	return self;
}
CIV3_ADAPTER(sound_device_delete, civ3::engine::sound_device_delete);
civ3::SoundDevice civ3::engine::sound_wave_manager_delete(rc::Cpu& c, SoundDevice self, uint32_t flags) {
	destroy_wave_manager(c, self);
	if (flags & 1) release(c, self);
	return self;
}
CIV3_ADAPTER(sound_wave_manager_delete, civ3::engine::sound_wave_manager_delete);
civ3::SoundDevice civ3::engine::sound_midi_manager_delete(rc::Cpu& c, SoundDevice self, uint32_t flags) {
	destroy_device_base(c, self);
	if (flags & 1) release(c, self);
	return self;
}
CIV3_ADAPTER(sound_midi_manager_delete, civ3::engine::sound_midi_manager_delete);
civ3::SoundDevice civ3::engine::sound_input_manager_delete(rc::Cpu& c, SoundDevice self, uint32_t flags) {
	destroy_device_base(c, self);
	if (flags & 1) release(c, self);
	return self;
}
CIV3_ADAPTER(sound_input_manager_delete, civ3::engine::sound_input_manager_delete);
civ3::SoundProxy civ3::engine::sound_proxy_delete(rc::Cpu& c, SoundProxy self, uint32_t flags) {
	destroy_proxy(c, self);
	if (flags & 1) release(c, self);
	return self;
}
CIV3_ADAPTER(sound_proxy_delete, civ3::engine::sound_proxy_delete);
civ3::SoundProxy civ3::engine::sound_wave_delete(rc::Cpu& c, SoundProxy self, uint32_t flags) {
	destroy_wave(c, self);
	if (flags & 1) release(c, self);
	return self;
}
CIV3_ADAPTER(sound_wave_delete, civ3::engine::sound_wave_delete);
civ3::SoundProxy civ3::engine::sound_stream_delete(rc::Cpu& c, SoundProxy self, uint32_t flags) {
	destroy_stream(c, self);
	if (flags & 1) release(c, self);
	return self;
}
CIV3_ADAPTER(sound_stream_delete, civ3::engine::sound_stream_delete);
civ3::SoundProxy civ3::engine::sound_amb_delete(rc::Cpu& c, SoundProxy self, uint32_t flags) {
	destroy_stream(c, self);
	if (flags & 1) release(c, self);
	return self;
}
CIV3_ADAPTER(sound_amb_delete, civ3::engine::sound_amb_delete);
civ3::SoundProxy civ3::engine::sound_base_delete(rc::Cpu& c, SoundProxy self, uint32_t flags) {
	self.vtable() = CIV3_VTABLE(sound_base_vtable);
	if (flags & 1) release(c, self);
	return self;
}
CIV3_ADAPTER(sound_base_delete, civ3::engine::sound_base_delete);

uint32_t civ3::engine::sound_type(rc::Cpu&, SoundProxy self) { return self.type(); }
CIV3_ADAPTER(sound_type, civ3::engine::sound_type);
uint32_t civ3::engine::sound_proxy_play(rc::Cpu& c, SoundProxy self) { return forward<&SoundProxy::play<>>(c, self, 0x14); }
CIV3_ADAPTER(sound_proxy_play, civ3::engine::sound_proxy_play);
uint32_t civ3::engine::sound_proxy_is_loaded(rc::Cpu& c, SoundProxy self) { return forward<&SoundProxy::is_loaded<>>(c, self, 0); }
CIV3_ADAPTER(sound_proxy_is_loaded, civ3::engine::sound_proxy_is_loaded);
uint32_t civ3::engine::sound_loop(rc::Cpu& c, SoundProxy self) { return forward<&SoundProxy::is_looping<>>(c, self, 0); }
CIV3_ADAPTER(sound_loop, civ3::engine::sound_loop);
uint32_t civ3::engine::sound_length(rc::Cpu&, SoundProxy self) { return self.length(); }
CIV3_ADAPTER(sound_length, civ3::engine::sound_length);
uint32_t civ3::engine::sound_wave_create(rc::Cpu& c, civ3::SoundProxy sound, gaddr<const char> filename) {
	if (sound.inner()) return 12;
	const uint32_t error = create_sound(c, sound.inner().ptr(), filename, 1);
	if (!error) {
		const uint32_t flags = sound.playback_flags(c);
		civ3::SoundProxy(c, sound.inner()).set_playback_flags(c, flags);
		sound.link_loaded_sound(c);
	}
	return error;
}
CIV3_ADAPTER(sound_wave_create, civ3::engine::sound_wave_create);
uint32_t civ3::engine::sound_wave_preload(rc::Cpu& c, const civ3::SoundProxy sound) {
	const civ3::gaddr<const char> filename = sound.filename();
	if (!filename) return 8;
	if (!sound.inner()) {
		const uint32_t error = create_sound(c, sound.inner().ptr(), filename, 1);
		if (error) return error;
	}
	uint32_t flags = (sound.wave_flags().get() & 1) != 0;
	if (sound.is_looping(c)) flags |= 2;
	civ3::SoundProxy(c, sound.inner()).set_playback_flags(c, flags);
	const uint32_t result = civ3::SoundProxy(c, sound.inner()).load_from_stream(c);
	if (!result && !(sound.flags().get() & 1)) {
		sound.flags() |= 1;
		sound.link_loaded_sound(c);
		if (sound.loop()) civ3::SoundProxy(c, sound.inner()).set_loop(c, 1);
	}
	return result;
}
CIV3_ADAPTER(sound_wave_preload, civ3::engine::sound_wave_preload);
uint32_t civ3::engine::sound_playlist_add(rc::Cpu& c, civ3::SoundPlaylist playlist, gaddr<const char> filename) {
	for (uint32_t i = 0; i < 40; ++i) {
		if (playlist.tracks()[i]) continue;
		playlist.tracks()[i] = duplicate(c, filename);
		return 0;
	}
	return 0x2b;
}
CIV3_ADAPTER(sound_playlist_add, civ3::engine::sound_playlist_add);
uint32_t civ3::engine::sound_playlist_clear(rc::Cpu& c, const civ3::SoundPlaylist playlist) {
	playlist.as<civ3::SoundProxy>().stop(c);
	for (uint32_t i = 0; i < 40; ++i) {
		const civ3::gaddr<char> track = playlist.tracks()[i];
		if (track) {
			release(c, track);
			playlist.tracks()[i] = nullptr;
		}
	}
	return 0;
}
CIV3_ADAPTER(sound_playlist_clear, civ3::engine::sound_playlist_clear);
uint32_t civ3::engine::sound_stream_unload(rc::Cpu& c, const civ3::SoundProxy sound) {
	uint32_t result = 0;
	const civ3::SoundProxy inner = *sound.inner();
	if (inner) {
		if (!sound.is_playing(c)) {
			inner.unload(c);
			delete_sound(c, inner);
		} else result = inner.unload(c);
		sound.inner() = nullptr;
	}
	sound.unlink_loaded_sound(c);
	sound.flags() &= ~1u;
	return result;
}
CIV3_ADAPTER(sound_stream_unload, civ3::engine::sound_stream_unload);
uint32_t civ3::engine::sound_amb_load(rc::Cpu& c, civ3::SoundProxy sound, gaddr<const char> path) {
	// Unloading can free the same name that the caller passes back in.
	// Keep the original's guest-local copy alive across those calls.
	civ3::storage_t<char[0x100]> name_storage{};
	const auto name = civ3::local_view<char[0x100]>(name_storage);
	civ3::bytes_of(name).strcpy(civ3::Bytes(c, path));
	constexpr uint32_t depth = 0x108;
	uint32_t result = 0;
	if (sound.inner()) sound.unload_at(c, depth);
	if (!sound.inner()) result = create_sound(c, sound.inner().ptr(), name.ptr(), 5, depth);
	if (!result) {
		const SoundProxy inner(c, sound.inner());
		inner.wave_flags_byte() = static_cast<uint8_t>((inner.wave_flags_byte().get() & ~1u) | (sound.wave_flags().get() & 1));
		result = load_proxy(c, sound, name.ptr(), depth);
		if (!result) {
			if (sound.wave_flags().get() & 2) {
				inner.wave_flags_byte() |= 2;
				const int32_t position = sound.pitch();
				if (position) inner.pitch() = position;
			}
			inner.set_volume_at(c, depth, static_cast<uint32_t>(sound.volume().get()));
			inner.set_pan_at(c, depth, static_cast<uint32_t>(sound.pan().get()));
		}
	}
	return result;
}
CIV3_ADAPTER(sound_amb_load, civ3::engine::sound_amb_load);
