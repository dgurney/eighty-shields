// Exe-side sound proxies and channel policy (docs/re/engine-audio.md).
#include "civ3/engine/audio.h"
#include "civ3/crt/runtime.h"
#include "civ3/override.h"
#include "platform/module.h"
#include "platform/timer.h"

#include <algorithm>
#include <cstring>

CIV3_HAND_WRITTEN(operator_new);
CIV3_HAND_WRITTEN(operator_delete);

namespace {
namespace g = civ3::globals;
using civ3::SoundProxy;
using civ3::SoundDevice;
using civ3::SoundChannel;
using civ3::SoundMember;
using civ3::call_virtual;
uint32_t rd(const rc::Cpu& c, uint32_t p) { return rc::rd32(c.mem, p); }
void wr(rc::Cpu& c, uint32_t p, uint32_t v) { rc::wr32(c.mem, p, v); }
void release(rc::Cpu& c, uint32_t p) { civ3::call(c, civ3_operator_delete, {p}); }
uint32_t duplicate(rc::Cpu& c, uint32_t text) {
	const uint32_t n = static_cast<uint32_t>(std::strlen(civ3::ptr(c, text))) + 1;
	const uint32_t out = civ3::call(c, civ3_operator_new, {n});
	civ3::copy_forward(c, out, text, n);
	return out;
}
uint32_t forward(rc::Cpu& c, uint32_t self, uint32_t slot, uint32_t absent,
                 std::initializer_list<uint32_t> args = {}) {
	const SoundProxy proxy(c, self);
	const uint32_t inner = proxy.inner();
	return inner ? call_virtual(c, inner, slot, args) : absent;
}
void unlink(rc::Cpu& c, const SoundProxy& sound, bool clear_owned) {
	if (!(sound.flags().get() & 2)) return;
	const uint32_t before = sound.previous(), after = sound.next();
	if (before) SoundProxy(c, before).next() = after;
	else wr(c, g::sound_first, after);
	if (after) SoundProxy(c, after).previous() = before;
	else wr(c, g::sound_last, before);
	sound.previous() = 0;
	sound.next() = 0;
	sound.flags() &= clear_owned ? ~0x202u : ~2u;
}
uint32_t scaled_volume(rc::Cpu& c, uint32_t volume, uint32_t channel) {
	const double fraction = rc::fop(c, static_cast<double>(static_cast<int32_t>(volume)), 1.0 / 127.0, '*');
	const uint32_t channel_volume = SoundDevice(c, g::sound_wave_manager).channel(channel).volume();
	return static_cast<uint32_t>(rc::fist_trunc<int64_t>(c, rc::fop(c, fraction, static_cast<double>(channel_volume), '*')));
}
void apply_volume(rc::Cpu& c, const SoundProxy& sound) {
	if (call_virtual(c, sound.addr, 0x78) == 8) {
		const uint32_t channel = sound.channel();
		const uint32_t volume = channel < 16 ? scaled_volume(c, static_cast<uint32_t>(sound.volume().get()), channel) :
			static_cast<uint32_t>(sound.volume().get());
		call_virtual(c, sound.addr, 0x8c, {volume});
	} else call_virtual(c, sound.addr, 0x40, {static_cast<uint32_t>(sound.volume().get())});
}
template<class F> void members(rc::Cpu& c, const SoundChannel& channel, F visit) {
	channel.cursor() = channel.first().get();
	while (const uint32_t at = channel.cursor()) {
		const SoundMember member(c, at);
		const uint32_t sound = member.sound();
		if (!sound) break;
		visit(SoundProxy(c, sound));
		const uint32_t current = channel.cursor();
		if (!current) break;
		channel.cursor() = SoundMember(c, current).next().get();
	}
}
}

CIV3_THISCALL(sound_mixer_set_volume, 2) {
	if (A(0) >= 16 || A(1) > 127) return 10;
	const SoundChannel channel = SoundDevice(c, c.ecx).channel(A(0));
	channel.volume() = A(1);
	members(c, channel, [&](const SoundProxy& sound) { apply_volume(c, sound); });
	return 0;
}
CIV3_THISCALL(sound_mixer_enable, 1) {
	if (A(0) >= 16) return 10;
	const SoundChannel channel = SoundDevice(c, c.ecx).channel(A(0));
	if (!channel.enabled()) {
		members(c, channel, [&](const SoundProxy& sound) { call_virtual(c, sound.addr, 0x10, {sound.filename().get()}); });
		channel.enabled() = 1;
	}
	return 0;
}
CIV3_THISCALL(sound_mixer_pause, 1) {
	if (A(0) >= 16) return 10;
	const SoundChannel channel = SoundDevice(c, c.ecx).channel(A(0));
	members(c, channel, [&](const SoundProxy& sound) { call_virtual(c, sound.addr, 0x20); });
	channel.paused() = 1;
	return 0;
}
CIV3_THISCALL(sound_mixer_unpause, 1) {
	if (A(0) >= 16) return 10;
	SoundDevice(c, c.ecx).channel(A(0)).paused() = 0;
	return 0;
}
CIV3_THISCALL(sound_mixer_disable, 1) {
	if (A(0) >= 16) return 10;
	const SoundChannel channel = SoundDevice(c, c.ecx).channel(A(0));
	if (channel.enabled()) {
		members(c, channel, [&](const SoundProxy& sound) {
			call_virtual(c, sound.addr, call_virtual(c, sound.addr, 0x78) == 8 ? 0x20 : 0x14);
		});
		channel.enabled() = 0;
	}
	return 0;
}
CIV3_THISCALL(sound_mixer_disabled, 1) { return A(0) >= 16 || !SoundDevice(c, c.ecx).channel(A(0)).enabled(); }
CIV3_THISCALL(sound_mixer_paused, 1) { return A(0) >= 16 || SoundDevice(c, c.ecx).channel(A(0)).paused(); }

CIV3_CDECL(sound_unlink_owned) {
	if (!A(0)) return 10;
	unlink(c, SoundProxy(c, A(0)), true);
	return 0;
}
CIV3_THISCALL(sound_unlink, 0) { unlink(c, SoundProxy(c, c.ecx), false); return 0; }
CIV3_THISCALL(sound_next, 0) { return SoundProxy(c, c.ecx).next(); }
CIV3_THISCALL(sound_previous, 0) { return SoundProxy(c, c.ecx).previous(); }
CIV3_THISCALL(sound_set_type, 1) {
	const SoundProxy sound(c, c.ecx);
	sound.type() = A(0);
	uint32_t bits = 0;
	switch (A(0)) {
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
CIV3_THISCALL(sound_proxy_is_playing, 0) { return forward(c, c.ecx, 0x5c, 0); }
CIV3_THISCALL(sound_proxy_stop, 0) { return forward(c, c.ecx, 0x20, 0x14); }
CIV3_THISCALL(sound_set_fade_time, 1) {
	if (!A(0)) return 10;
	const SoundProxy sound(c, c.ecx);
	sound.fade_time() = A(0);
	forward(c, sound.addr, 4, 0, {A(0)});
	return 0;
}
CIV3_THISCALL(sound_fade_out, 1) {
	const uint32_t self = c.ecx;
	if (!call_virtual(c, self, 4, {A(0)})) return call_virtual(c, self, 0x28);
	return 0;
}
CIV3_THISCALL(sound_fade_in, 1) {
	const uint32_t self = c.ecx;
	if (!call_virtual(c, self, 0x54, {A(0)})) return call_virtual(c, self, 0x28);
	return 0;
}
CIV3_THISCALL(sound_set_pan, 1) {
	const SoundProxy sound(c, c.ecx);
	const int32_t pan = std::clamp(static_cast<int32_t>(A(0)), -64, 63);
	sound.pan() = pan;
	return forward(c, sound.addr, 0x44, 0, {static_cast<uint32_t>(pan)});
}
CIV3_THISCALL(sound_set_pitch, 1) {
	const SoundProxy sound(c, c.ecx);
	const int32_t pitch = std::clamp(static_cast<int32_t>(A(0)), -1200, 1200);
	sound.pitch() = pitch;
	forward(c, sound.addr, 0x9c, 0, {static_cast<uint32_t>(pitch)});
	return 0;
}
CIV3_THISCALL(sound_set_frequency, 1) {
	SoundProxy(c, c.ecx).frequency() = A(0);
	return forward(c, c.ecx, 0xec, 0x14, {A(0)});
}
CIV3_THISCALL(sound_set_filename, 1) {
	if (!A(0)) return 10;
	const SoundProxy sound(c, c.ecx);
	const uint32_t old = sound.filename();
	if (old) release(c, old);
	sound.filename() = duplicate(c, A(0));
	return 0;
}
CIV3_THISCALL(sound_set_stream_position, 1) {
	const SoundProxy sound(c, c.ecx);
	const uint32_t inner = sound.inner();
	if (inner) SoundProxy(c, inner).pitch() = static_cast<int32_t>(A(0));
	sound.pitch() = static_cast<int32_t>(A(0));
	return 0;
}
CIV3_THISCALL(sound_set_stream_loop, 1) {
	uint32_t self = c.ecx;
	do {
		const SoundProxy sound(c, self);
		rc::wr8(c.mem, self + 0x58, static_cast<uint8_t>((rc::rd8(c.mem, self + 0x58) & ~1u) | (A(0) & 1)));
		self = sound.inner();
	} while (self);
	return 0;
}
CIV3_THISCALL(sound_playlist_set_volume, 1) {
	const SoundProxy sound(c, c.ecx);
	const uint32_t channel = sound.channel();
	const uint32_t volume = channel < 16 ? scaled_volume(c, A(0), channel) : A(0);
	return call_virtual(c, sound.addr, 0x8c, {volume});
}
CIV3_THISCALL(sound_stream_set_volume, 1) {
	const SoundProxy sound(c, c.ecx);
	const uint32_t volume = A(0) & 127;
	sound.volume() = static_cast<int32_t>(volume);
	const uint32_t channel = sound.channel();
	const uint32_t scaled = channel < 16 ? scaled_volume(c, volume, channel) : volume;
	return forward(c, sound.addr, 0x40, 0, {scaled});
}
CIV3_THISCALL(sound_stream_play, 0) {
	const SoundProxy sound(c, c.ecx);
	const uint32_t channel = sound.channel();
	if (channel < 16 && SoundDevice(c, g::sound_wave_manager).channel(channel).paused()) return 0x14;
	return forward(c, sound.addr, 0x1c, 0x14);
}
CIV3_THISCALL(sound_flags, 0) {
	const SoundProxy sound(c, c.ecx);
	uint32_t flags = forward(c, sound.addr, 0x70, 0);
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

CIV3_THISCALL(sound_mark_live, 0) {
	const SoundProxy sound(c, c.ecx);
	if (!sound.next() && !sound.previous()) {
		const uint32_t last = rd(c, g::sound_last);
		sound.previous() = last;
		if (last) SoundProxy(c, last).next() = sound.addr;
		else wr(c, g::sound_first, sound.addr);
		wr(c, g::sound_last, sound.addr);
		sound.next() = 0;
		sound.flags() |= 2;
	}
	return 0;
}
CIV3_THISCALL(sound_loaded, 0) { return (SoundProxy(c, c.ecx).flags().get() & 1) ? 0xffffffffu : 0; }
CIV3_THISCALL(sound_set_volume, 1) {
	const SoundProxy sound(c, c.ecx);
	uint32_t volume = A(0) & 127;
	sound.volume() = static_cast<int32_t>(volume);
	const uint32_t channel = sound.channel();
	if (channel < 16) volume = scaled_volume(c, volume, channel);
	// This base proxy stores the scaled volume a second time. The stream
	// override above deliberately retains the unscaled value instead.
	sound.volume() = static_cast<int32_t>(volume & 127);
	return forward(c, sound.addr, 0x40, 0, {volume});
}
CIV3_THISCALL(sound_set_loop, 1) {
	SoundProxy(c, c.ecx).loop() = A(0);
	return forward(c, c.ecx, 0x48, 0, {A(0)});
}
CIV3_THISCALL(sound_set_property34, 1) {
	SoundProxy(c, c.ecx).reserved34() = A(0);
	return forward(c, c.ecx, 0x4c, 0, {A(0)});
}
CIV3_THISCALL(sound_set_fade_up_time, 1) {
	if (!A(0)) return 10;
	SoundProxy(c, c.ecx).fade_time() = A(0);
	forward(c, c.ecx, 0x54, 0, {A(0)});
	return 0;
}
CIV3_THISCALL(sound_start_fade, 0) {
	const SoundProxy sound(c, c.ecx);
	return sound.fade_time() ? forward(c, sound.addr, 0x28, 0x13) : 0x13;
}
CIV3_THISCALL(sound_set_flags, 1) {
	const SoundProxy sound(c, c.ecx);
	const uint32_t flags = A(0);
	if (flags & 2) sound.loop() = 1;
	if (flags & 1) sound.wave_flags() |= 1;
	if (flags & 4) sound.wave_flags() |= 2;
	if (flags & 0x40) sound.wave_flags() |= 8;
	if (flags & 0x80) sound.wave_flags() |= 0x10;
	if (!(flags & 4) && (flags & 0x10)) sound.wave_flags() |= 4;
	if (!(flags & 4) && (flags & 0x100)) sound.wave_flags() |= 0x20;
	if (flags & 0x400) sound.wave_flags() |= 0x40;
	forward(c, sound.addr, 0x6c, 0, {flags});
	return 0;
}

namespace {
void device_base(rc::Cpu& c, const SoundDevice& device, uint32_t vtable) {
	device.vtable() = vtable;
	device.device_id() = 0;
	device.volume() = 127;
	device.reserved_c() = 0;
	device.reserved_10() = 0;
	device.inner() = 0;
	device.reserved_18() = 0;
	device.reserved_1c() = 0;
	(void)c;
}
void sound_base(const SoundProxy& sound) {
	sound.vtable() = g::sound_base_vtable;
	sound.volume() = 127;
	sound.pan() = 0;
	for (uint32_t i = 0; i < 9; ++i) sound.properties()[i] = 0;
	sound.loop() = 0;
}
void proxy_base(const SoundProxy& sound) {
	sound_base(sound);
	sound.vtable() = g::sound_proxy_vtable;
	sound.previous() = 0;
	sound.next() = 0;
	sound.inner() = 0;
	sound.filename() = 0;
	sound.flags() = 0;
	sound.fade_time() = 1000;
	sound.type() = 0;
}
uint32_t device_create(rc::Cpu& c, const SoundDevice& device, uint32_t ordinal, uint32_t flags) {
	if (device.inner()) return 12;
	const uint32_t entry = rd(c, g::sound_exports + (ordinal - 1) * 4);
	return entry ? civ3::call_indirect(c, entry, {device.addr + 0x14, flags}) : 0x14;
}
uint32_t device_delete(rc::Cpu& c, const SoundDevice& device, uint32_t ordinal) {
	const uint32_t entry = rd(c, g::sound_exports + (ordinal - 1) * 4);
	if (!device.inner() || !entry) return 0x14;
	civ3::call_indirect(c, entry);
	device.inner() = 0;
	return 0;
}
uint32_t initialize_device(rc::Cpu& c, const SoundDevice& device, uint32_t create,
                           uint32_t destroy, uint32_t window, uint32_t flags) {
	uint32_t error = device_create(c, device, create, flags);
	if (error) return error;
	error = call_virtual(c, device.inner(), 0x10, {window, flags});
	if (error) { device_delete(c, device, destroy); device.inner() = 0; }
	return error;
}
uint32_t shutdown_device(rc::Cpu& c, const SoundDevice& device, uint32_t destroy) {
	const uint32_t inner = device.inner();
	if (inner) {
		call_virtual(c, inner, 0x14);
		device_delete(c, device, destroy);
		device.inner() = 0;
	}
	return 0;
}
}
CIV3_THISCALL(sound_device_construct, 0) { device_base(c, SoundDevice(c, c.ecx), g::sound_device_vtable); return c.ecx; }
CIV3_THISCALL(sound_wave_manager_construct, 0) {
	const SoundDevice device(c, c.ecx);
	device_base(c, device, g::sound_wave_manager_vtable);
	civ3::direct<civ3::crt::eh_vector_constructor_iterator>(c, civ3::gaddr<void>{device.addr + 0x24}, 0x1c, 16,
		civ3::entries::sound_channel_construct, civ3::entries::sound_channel_destroy);
	device.reserved_20() = 0;
	return device.addr;
}
CIV3_THISCALL(sound_midi_manager_construct, 0) { device_base(c, SoundDevice(c, c.ecx), g::sound_midi_manager_vtable); return c.ecx; }
CIV3_THISCALL(sound_input_manager_construct, 0) { device_base(c, SoundDevice(c, c.ecx), g::sound_input_manager_vtable); return c.ecx; }
CIV3_THISCALL(sound_channel_construct, 0) {
	const SoundChannel channel(c, c.ecx);
	channel.vtable() = g::sound_member_vtable;
	channel.first() = channel.last() = channel.cursor() = 0;
	channel.count() = 0;
	channel.volume() = 127;
	channel.enabled() = 1;
	return channel.addr;
}
CIV3_THISCALL(sound_base_construct, 0) { sound_base(SoundProxy(c, c.ecx)); return c.ecx; }
CIV3_THISCALL(sound_proxy_construct, 0) { proxy_base(SoundProxy(c, c.ecx)); return c.ecx; }
CIV3_THISCALL(sound_wave_construct, 0) {
	const SoundProxy sound(c, c.ecx);
	proxy_base(sound);
	sound.vtable() = g::sound_wave_vtable;
	sound.wave_flags() = 0;
	sound.flags() |= 4;
	sound.type() = 1;
	sound.pitch() = 0;
	sound.frequency() = 0x3f800000;
	sound.channel() = 16;
	sound.length() = 0;
	sound.played_at() = 0;
	return sound.addr;
}
CIV3_THISCALL(sound_stream_construct, 0) {
	const SoundProxy sound(c, c.ecx);
	proxy_base(sound);
	sound.vtable() = g::sound_stream_vtable;
	rc::wr8(c.mem, sound.addr + 0x58, 1);
	sound.flags() |= 8;
	sound.pitch() = 0;
	return sound.addr;
}
CIV3_THISCALL(sound_amb_construct, 0) {
	const SoundProxy sound(c, c.ecx);
	proxy_base(sound);
	sound.vtable() = g::sound_amb_vtable;
	rc::wr8(c.mem, sound.addr + 0x58, 1);
	sound.pitch() = 0;
	sound.flags() = 0x28;
	sound.type() = 5;
	return sound.addr;
}
CIV3_THISCALL(sound_wave_device_create, 1) { return device_create(c, SoundDevice(c, c.ecx), 5, A(0)); }
CIV3_THISCALL(sound_wave_device_delete, 0) { return device_delete(c, SoundDevice(c, c.ecx), 6); }
CIV3_THISCALL(sound_midi_device_create, 1) { return device_create(c, SoundDevice(c, c.ecx), 7, A(0)); }
CIV3_THISCALL(sound_midi_device_delete, 0) { return device_delete(c, SoundDevice(c, c.ecx), 8); }
CIV3_THISCALL(sound_wave_device_initialize, 2) {
	const uint32_t self = c.ecx;
	const uint32_t error = call_virtual(c, self, 4, {A(1)});
	if (error) return error;
	const uint32_t result = call_virtual(c, SoundDevice(c, self).inner(), 0x10, {A(0), A(1)});
	if (result) call_virtual(c, self, 8);
	return result;
}
CIV3_THISCALL(sound_midi_device_initialize, 2) { return initialize_device(c, SoundDevice(c, c.ecx), 7, 8, A(0), A(1)); }
CIV3_THISCALL(sound_wave_device_shutdown, 0) { return shutdown_device(c, SoundDevice(c, c.ecx), 6); }
CIV3_THISCALL(sound_midi_device_shutdown, 0) { return shutdown_device(c, SoundDevice(c, c.ecx), 8); }
CIV3_THISCALL(sound_wave_device_direct_sound, 0) {
	const uint32_t inner = SoundDevice(c, c.ecx).inner();
	return inner ? call_virtual(c, inner, 0x74) : 0;
}

CIV3_THISCALL(sound_member_add, 1) {
	// This method starts at the channel's list header, eight bytes in.
	const SoundChannel channel(c, c.ecx - 8);
	const uint32_t at = civ3::call(c, civ3_operator_new, {12});
	const SoundMember member(c, at);
	member.previous() = 0;
	member.next() = 0;
	member.sound() = A(0);
	const uint32_t last = channel.last();
	if (last) {
		SoundMember(c, last).next() = at;
		member.previous() = last;
	} else channel.first() = at;
	channel.last() = at;
	channel.count() += 1;
	return static_cast<uint32_t>(channel.count().get());
}
CIV3_THISCALL(sound_mixer_add, 2) {
	if (A(0) >= 16 || !A(1)) return 10;
	const SoundChannel channel = SoundDevice(c, c.ecx).channel(A(0));
	const SoundProxy sound(c, A(1));
	const uint32_t at = civ3::call(c, civ3_operator_new, {12});
	const SoundMember member(c, at);
	member.previous() = channel.last().get();
	member.next() = 0;
	member.sound() = sound.addr;
	const uint32_t last = channel.last();
	if (last) SoundMember(c, last).next() = at;
	else channel.first() = at;
	channel.last() = at;
	channel.count() += 1;
	sound.channel() = A(0);
	apply_volume(c, sound);
	return 0;
}
CIV3_THISCALL(sound_mixer_remove, 1) {
	if (!A(0)) return 10;
	const SoundProxy sound(c, A(0));
	const uint32_t index = sound.channel();
	if (index >= 16) return 10;
	const SoundChannel channel = SoundDevice(c, c.ecx).channel(index);
	uint32_t at = channel.first();
	while (at && SoundMember(c, at).sound().get() != sound.addr) at = SoundMember(c, at).next();
	if (at) {
		const SoundMember member(c, at);
		const uint32_t before = member.previous(), after = member.next();
		if (before) SoundMember(c, before).next() = after;
		else channel.first() = after;
		if (after) SoundMember(c, after).previous() = before;
		else channel.last() = before;
		channel.cursor() = after;
		release(c, at);
		channel.count() -= 1;
	}
	sound.channel() = 16;
	return 0;
}

namespace {
uint32_t sound_export(rc::Cpu& c, uint32_t ordinal, std::initializer_list<uint32_t> args = {}) {
	return civ3::call_indirect(c, rd(c, g::sound_exports + (ordinal - 1) * 4), args);
}
void close_library(rc::Cpu& c) {
	wr(c, g::sound_initialized, 0);
	const uint32_t module = rd(c, g::sound_module);
	if (module) {
		platform::module::close(c, module);
		wr(c, g::sound_module, 0);
	}
	for (uint32_t i = 0; i < 11; ++i) wr(c, g::sound_exports + i * 4, 0);
}
uint32_t open_library(rc::Cpu& c) {
	if (rd(c, g::sound_module)) return 0;
	const uint32_t module = platform::module::open(c, g::str_sound_library);
	wr(c, g::sound_module, module);
	if (!module) return 1;
	for (uint16_t ordinal = 1; ordinal <= 11; ++ordinal) {
		const uint32_t entry = platform::module::ordinal(c, module, ordinal);
		wr(c, g::sound_exports + (ordinal - 1) * 4, entry);
		if (!entry) { close_library(c); return 1; }
	}
	// The linked replacement provides version 0x05000d01. Its interface is
	// fixed along with this executable; no external DLL can replace it.
	sound_export(c, 11);
	return 0;
}
uint32_t create_sound(rc::Cpu& c, uint32_t out, uint32_t filename, uint32_t type) {
	return rd(c, g::sound_initialized) ? sound_export(c, 1, {out, filename, type}) : 1;
}
uint32_t delete_sound(rc::Cpu& c, uint32_t sound) {
	return rd(c, g::sound_initialized) ? sound_export(c, 2, {sound}) : 1;
}
}
CIV3_CDECL(sound_library_load) { return open_library(c); }
CIV3_CDECL(sound_library_unload) { close_library(c); return 0; }
CIV3_CDECL(sound_exports_clear) {
	for (uint32_t i = 0; i < 11; ++i) wr(c, g::sound_exports + i * 4, 0);
	return 0;
}
CIV3_CDECL(sound_timer_initialize) {
	return rd(c, g::sound_module) ? sound_export(c, 3, {A(0), A(1)}) : 4;
}
CIV3_CDECL(sound_version) { return rd(c, g::sound_module) ? sound_export(c, 11) : 0; }
CIV3_CDECL(sound_object_create) { return create_sound(c, A(0), A(1), A(2)); }
CIV3_CDECL(sound_object_delete) { return delete_sound(c, A(0)); }
CIV3_CDECL(sound_open_device) {
	uint32_t result = open_library(c);
	if (result) return result;
	sound_export(c, 3, {0, 0});
	const uint32_t window = A(0), flags = A(1);
	if (flags & 2) initialize_device(c, SoundDevice(c, g::sound_midi_manager), 7, 8,
	                               window, (flags & 0x100) ? 2 : 0);
	const SoundDevice wave(c, g::sound_wave_manager);
	result = call_virtual(c, wave.addr, 4, {flags});
	if (!result) {
		result = call_virtual(c, wave.inner(), 0x10, {window, flags});
		if (result) call_virtual(c, wave.addr, 8);
	}
	if (result) { close_library(c); return result; }
	if (flags & 8) initialize_device(c, SoundDevice(c, g::sound_input_manager), 9, 10, window, flags);
	wr(c, g::sound_initialized, 1);
	return 0;
}
CIV3_CDECL(sound_shutdown) {
	if (!rd(c, g::sound_initialized)) return 1;
	sound_export(c, 4);
	while (const uint32_t at = rd(c, g::sound_first)) {
		const SoundProxy sound(c, at);
		const uint32_t inner = sound.inner();
		if (inner) { delete_sound(c, inner); sound.inner() = 0; }
		const uint32_t filename = sound.filename();
		if (filename) { release(c, filename); sound.filename() = 0; }
		if ((sound.flags().get() & 0x202) == 0x202) {
			unlink(c, sound, true);
			delete_sound(c, at);
		} else call_virtual(c, at, 0x80);
	}
	shutdown_device(c, SoundDevice(c, g::sound_wave_manager), 6);
	shutdown_device(c, SoundDevice(c, g::sound_midi_manager), 8);
	shutdown_device(c, SoundDevice(c, g::sound_input_manager), 10);
	close_library(c);
	return 0;
}

namespace {
uint32_t load_proxy(rc::Cpu& c, const SoundProxy& sound, uint32_t filename) {
	if (!rd(c, g::sound_initialized)) return 1;
	uint32_t inner = sound.inner();
	if (!inner) {
		const uint32_t error = create_sound(c, sound.addr + 0x40, filename, 1);
		if (error) return error;
		inner = sound.inner();
	} else if (call_virtual(c, inner, 0x60)) return 15;
	const uint32_t result = call_virtual(c, inner, 0x10, {filename});
	if (!result) {
		if (!(sound.flags().get() & 1)) {
			sound.flags() |= 1;
			call_virtual(c, sound.addr, 0x7c);
			if (sound.loop()) call_virtual(c, inner, 0x48, {1});
		}
	} else sound.flags() &= ~1u;
	const uint32_t copy = duplicate(c, filename);
	const uint32_t old = sound.filename();
	if (old) release(c, old);
	sound.filename() = copy;
	return result;
}
uint32_t wave_flags(rc::Cpu& c, const SoundProxy& sound, bool deferred) {
	const uint32_t flags = sound.wave_flags();
	uint32_t result = (flags & 1) != 0;
	if (call_virtual(c, sound.addr, 0x58)) result |= 2;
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
uint32_t wave_load(rc::Cpu& c, const SoundProxy& sound, uint32_t filename, bool deferred) {
	if (deferred && !filename) return 8;
	if (!sound.inner()) {
		const uint32_t error = create_sound(c, sound.addr + 0x40, filename, 1);
		if (error) return error;
	}
	const uint32_t flags = wave_flags(c, sound, deferred);
	call_virtual(c, sound.inner(), 0x6c, {flags});
	if (deferred || !(sound.wave_flags().get() & 2)) {
		const uint32_t result = load_proxy(c, sound, filename);
		if (result) {
			delete_sound(c, sound.inner());
			sound.inner() = 0;
			return result;
		}
		sound.length() = call_virtual(c, sound.inner(), 0xc8);
		if (!deferred) {
			call_virtual(c, sound.inner(), 0x40, {static_cast<uint32_t>(sound.volume().get())});
			call_virtual(c, sound.inner(), 0x9c, {static_cast<uint32_t>(sound.pitch().get())});
			call_virtual(c, sound.inner(), 0x44, {static_cast<uint32_t>(sound.pan().get())});
		}
	}
	return 0;
}
uint32_t wave_unload(rc::Cpu& c, const SoundProxy& sound, bool wave) {
	const uint32_t result = forward(c, sound.addr, 0x14, 0);
	if (wave) sound.inner() = 0;
	if (!wave || !(sound.wave_flags().get() & 2)) call_virtual(c, sound.addr, 0x80);
	if (!wave) sound.inner() = 0;
	sound.flags() &= ~1u;
	return result;
}
}
CIV3_THISCALL(sound_proxy_load, 1) { return load_proxy(c, SoundProxy(c, c.ecx), A(0)); }
CIV3_THISCALL(sound_proxy_unload, 0) { return wave_unload(c, SoundProxy(c, c.ecx), false); }
CIV3_THISCALL(sound_wave_unload, 0) { return wave_unload(c, SoundProxy(c, c.ecx), true); }
CIV3_THISCALL(sound_wave_load, 1) { return wave_load(c, SoundProxy(c, c.ecx), A(0), false); }
CIV3_THISCALL(sound_wave_deferred_load, 0) {
	const SoundProxy sound(c, c.ecx);
	return wave_load(c, sound, sound.filename(), true);
}
CIV3_THISCALL(sound_play, 0) {
	const SoundProxy sound(c, c.ecx);
	const uint32_t channel = sound.channel();
	const bool deferred = (sound.wave_flags().get() & 0x10) != 0;
	if (channel < 16) {
		const SoundChannel ch = SoundDevice(c, g::sound_wave_manager).channel(channel);
		if (!ch.enabled() || ch.paused()) return 0x14;
		if (deferred) call_virtual(c, sound.addr, 0x40, {static_cast<uint32_t>(sound.volume().get())});
	}
	uint32_t result = 0;
	if (!sound.inner()) {
		if (!deferred) result = 0x14;
		else {
			wave_load(c, sound, sound.filename(), true);
			if (sound.inner()) result = call_virtual(c, sound.inner(), 0x1c);
		}
	} else result = call_virtual(c, sound.inner(), 0x1c);
	if (deferred) {
		sound.played_at() = platform::timer::milliseconds(c);
		call_virtual(c, sound.addr, 0x80);
		sound.inner() = 0;
	}
	return result;
}
CIV3_THISCALL(sound_is_playing, 0) {
	const SoundProxy sound(c, c.ecx);
	if (!sound.inner() && (sound.wave_flags().get() & 0x10)) {
		const uint32_t start = sound.played_at();
		return start && platform::timer::milliseconds(c) - start < sound.length().get();
	}
	return forward(c, sound.addr, 0x5c, 0);
}
CIV3_THISCALL(sound_wave_configure, 2) {
	const SoundProxy sound(c, c.ecx);
	const uint32_t filename = A(0), flags = A(1);
	if ((flags & 4) && (flags & 0x90)) return 0;
	const uint32_t old = sound.filename();
	if (filename) {
		if (old) release(c, old);
		sound.filename() = duplicate(c, filename);
	}
	sound.wave_flags() = 0;
	if (flags & 4) {
		sound.wave_flags() |= 2;
		if (!sound.inner()) {
			if (!create_sound(c, sound.addr + 0x40, filename, 1)) {
				const uint32_t existing = call_virtual(c, sound.addr, 0x70);
				call_virtual(c, sound.inner(), 0x6c, {existing});
				call_virtual(c, sound.addr, 0x7c);
			}
		}
		forward(c, sound.addr, 0x6c, 0, {flags});
	}
	if (flags & 1) sound.wave_flags() |= 1;
	if ((flags & 0x10) && !(flags & 4)) sound.wave_flags() |= 4;
	if (flags & 2) call_virtual(c, sound.addr, 0x48, {1});
	if (flags & 0x40) sound.wave_flags() |= 8;
	if (flags & 0x80) sound.wave_flags() |= 0x10;
	if (flags & 0x100) sound.wave_flags() |= 0x20;
	if (flags & 0x400) sound.wave_flags() |= 0x40;
	return 0;
}
CIV3_THISCALL(sound_wave_open, 2) {
	const uint32_t self = c.ecx;
	call_virtual(c, self, 0x88, {A(0), A(1)});
	return (A(1) & 4) ? 0 : call_virtual(c, self, 0x8c);
}

namespace {
void destroy_channel(rc::Cpu& c, const SoundChannel& channel) {
	channel.vtable() = g::sound_member_vtable;
	while (const uint32_t first = channel.first()) {
		const SoundMember member(c, first);
		const uint32_t next = member.next(), sound = member.sound();
		channel.first() = next;
		if (next) SoundMember(c, next).previous() = 0;
		else channel.last() = 0;
		release(c, first);
		channel.count() -= 1;
		if (!sound) break;
	}
}
void destroy_device_base(rc::Cpu& c, const SoundDevice& device) {
	device.vtable() = g::sound_device_vtable;
	const uint32_t inner = device.inner();
	if (inner) call_virtual(c, inner, 0x14);
}
void destroy_wave_manager(rc::Cpu& c, const SoundDevice& device) {
	device.vtable() = g::sound_wave_manager_vtable;
	civ3::direct<civ3::crt::eh_vector_destructor_iterator>(c, civ3::gaddr<void>{device.addr + 0x24}, 0x1c, 16,
		civ3::entries::sound_channel_destroy);
	destroy_device_base(c, device);
}
void destroy_proxy(rc::Cpu& c, const SoundProxy& sound) {
	sound.vtable() = g::sound_proxy_vtable;
	const uint32_t filename = sound.filename();
	if (filename) { release(c, filename); sound.filename() = 0; }
	const uint32_t inner = sound.inner();
	if (inner) { delete_sound(c, inner); sound.inner() = 0; }
	unlink(c, sound, false);
	sound.vtable() = g::sound_base_vtable;
}
void remove_channel(rc::Cpu& c, const SoundProxy& sound) {
	const uint32_t index = sound.channel();
	if (index >= 16) return;
	const SoundChannel channel = SoundDevice(c, g::sound_wave_manager).channel(index);
	uint32_t at = channel.first();
	while (at && SoundMember(c, at).sound().get() != sound.addr) at = SoundMember(c, at).next();
	if (at) {
		const SoundMember member(c, at);
		const uint32_t before = member.previous(), after = member.next();
		if (before) SoundMember(c, before).next() = after;
		else channel.first() = after;
		if (after) SoundMember(c, after).previous() = before;
		else channel.last() = before;
		channel.cursor() = after;
		release(c, at);
		channel.count() -= 1;
	}
	sound.channel() = 16;
}
void destroy_wave(rc::Cpu& c, const SoundProxy& sound) {
	sound.vtable() = g::sound_wave_vtable;
	remove_channel(c, sound);
	const uint32_t filename = sound.filename();
	if (filename) release(c, filename);
	sound.filename() = 0;
	unlink(c, sound, false);
	destroy_proxy(c, sound);
}
void destroy_stream(rc::Cpu& c, const SoundProxy& sound) {
	sound.vtable() = g::sound_stream_vtable;
	const uint32_t filename = sound.filename();
	if (filename) release(c, filename);
	sound.filename() = 0;
	const uint32_t inner = sound.inner();
	if (inner) delete_sound(c, inner);
	sound.inner() = 0;
	sound.pitch() = 0;
	destroy_proxy(c, sound);
}
}
CIV3_THISCALL(sound_channel_destroy, 0) { destroy_channel(c, SoundChannel(c, c.ecx)); return 0; }
CIV3_THISCALL(sound_device_destroy, 0) { destroy_device_base(c, SoundDevice(c, c.ecx)); return 0; }
CIV3_THISCALL(sound_wave_manager_destroy, 0) { destroy_wave_manager(c, SoundDevice(c, c.ecx)); return 0; }
CIV3_THISCALL(sound_midi_manager_destroy, 0) { destroy_device_base(c, SoundDevice(c, c.ecx)); return 0; }
CIV3_THISCALL(sound_input_manager_destroy, 0) { destroy_device_base(c, SoundDevice(c, c.ecx)); return 0; }
CIV3_THISCALL(sound_base_destroy, 0) { SoundProxy(c, c.ecx).vtable() = g::sound_base_vtable; return 0; }
CIV3_THISCALL(sound_proxy_destroy, 0) { destroy_proxy(c, SoundProxy(c, c.ecx)); return 0; }
CIV3_THISCALL(sound_wave_destroy, 0) { destroy_wave(c, SoundProxy(c, c.ecx)); return 0; }
CIV3_THISCALL(sound_stream_destroy, 0) { destroy_stream(c, SoundProxy(c, c.ecx)); return 0; }
CIV3_THISCALL(sound_amb_destroy, 0) { destroy_stream(c, SoundProxy(c, c.ecx)); return 0; }
CIV3_THISCALL(sound_device_delete, 1) {
	const uint32_t self = c.ecx;
	destroy_device_base(c, SoundDevice(c, self));
	if (A(0) & 1) release(c, self);
	return self;
}
CIV3_THISCALL(sound_wave_manager_delete, 1) {
	const uint32_t self = c.ecx;
	destroy_wave_manager(c, SoundDevice(c, self));
	if (A(0) & 1) release(c, self);
	return self;
}
CIV3_THISCALL(sound_midi_manager_delete, 1) {
	const uint32_t self = c.ecx;
	destroy_device_base(c, SoundDevice(c, self));
	if (A(0) & 1) release(c, self);
	return self;
}
CIV3_THISCALL(sound_input_manager_delete, 1) {
	const uint32_t self = c.ecx;
	destroy_device_base(c, SoundDevice(c, self));
	if (A(0) & 1) release(c, self);
	return self;
}
CIV3_THISCALL(sound_proxy_delete, 1) {
	const uint32_t self = c.ecx;
	destroy_proxy(c, SoundProxy(c, self));
	if (A(0) & 1) release(c, self);
	return self;
}
CIV3_THISCALL(sound_wave_delete, 1) {
	const uint32_t self = c.ecx;
	destroy_wave(c, SoundProxy(c, self));
	if (A(0) & 1) release(c, self);
	return self;
}
CIV3_THISCALL(sound_stream_delete, 1) {
	const uint32_t self = c.ecx;
	destroy_stream(c, SoundProxy(c, self));
	if (A(0) & 1) release(c, self);
	return self;
}
CIV3_THISCALL(sound_amb_delete, 1) {
	const uint32_t self = c.ecx;
	destroy_stream(c, SoundProxy(c, self));
	if (A(0) & 1) release(c, self);
	return self;
}
CIV3_THISCALL(sound_base_delete, 1) {
	const uint32_t self = c.ecx;
	SoundProxy(c, self).vtable() = g::sound_base_vtable;
	if (A(0) & 1) release(c, self);
	return self;
}

CIV3_THISCALL(sound_type, 0) { return SoundProxy(c, c.ecx).type(); }
CIV3_THISCALL(sound_proxy_play, 0) { return forward(c, c.ecx, 0x1c, 0x14); }
CIV3_THISCALL(sound_proxy_is_loaded, 0) { return forward(c, c.ecx, 0x60, 0); }
CIV3_THISCALL(sound_loop, 0) { return forward(c, c.ecx, 0x58, 0); }
CIV3_THISCALL(sound_length, 0) { return SoundProxy(c, c.ecx).length(); }
CIV3_THISCALL(sound_wave_create, 1) {
	const SoundProxy sound(c, c.ecx);
	if (sound.inner()) return 12;
	const uint32_t error = create_sound(c, sound.addr + 0x40, A(0), 1);
	if (!error) {
		const uint32_t flags = call_virtual(c, sound.addr, 0x70);
		call_virtual(c, sound.inner(), 0x6c, {flags});
		call_virtual(c, sound.addr, 0x7c);
	}
	return error;
}
CIV3_THISCALL(sound_wave_preload, 0) {
	const SoundProxy sound(c, c.ecx);
	const uint32_t filename = sound.filename();
	if (!filename) return 8;
	if (!sound.inner()) {
		const uint32_t error = create_sound(c, sound.addr + 0x40, filename, 1);
		if (error) return error;
	}
	uint32_t flags = (sound.wave_flags().get() & 1) != 0;
	if (call_virtual(c, sound.addr, 0x58)) flags |= 2;
	call_virtual(c, sound.inner(), 0x6c, {flags});
	const uint32_t result = call_virtual(c, sound.inner(), 0x84);
	if (!result && !(sound.flags().get() & 1)) {
		sound.flags() |= 1;
		call_virtual(c, sound.addr, 0x7c);
		if (sound.loop()) call_virtual(c, sound.inner(), 0x48, {1});
	}
	return result;
}
CIV3_THISCALL(sound_playlist_add, 1) {
	const civ3::SoundPlaylist playlist(c, c.ecx);
	for (uint32_t i = 0; i < 40; ++i) {
		if (playlist.tracks()[i]) continue;
		playlist.tracks()[i] = duplicate(c, A(0));
		return 0;
	}
	return 0x2b;
}
CIV3_THISCALL(sound_playlist_clear, 0) {
	const civ3::SoundPlaylist playlist(c, c.ecx);
	call_virtual(c, playlist.addr, 0x20);
	for (uint32_t i = 0; i < 40; ++i) {
		const uint32_t track = playlist.tracks()[i];
		if (track) {
			release(c, track);
			playlist.tracks()[i] = 0;
		}
	}
	return 0;
}
CIV3_THISCALL(sound_stream_unload, 0) {
	const SoundProxy sound(c, c.ecx);
	uint32_t result = 0;
	const uint32_t inner = sound.inner();
	if (inner) {
		if (!call_virtual(c, sound.addr, 0x5c)) {
			call_virtual(c, inner, 0x14);
			delete_sound(c, inner);
		} else result = call_virtual(c, inner, 0x14);
		sound.inner() = 0;
	}
	call_virtual(c, sound.addr, 0x80);
	sound.flags() &= ~1u;
	return result;
}
CIV3_THISCALL(sound_amb_load, 1) {
	const SoundProxy sound(c, c.ecx);
	const uint32_t entry = c.esp;
	// Unloading can free the same name that the caller passes back in.
	// Keep the original's guest-local copy alive across those calls.
	const uint32_t filename = entry - 0x100;
	civ3::copy_str(c, filename, A(0));
	c.esp = entry - 0x108;
	uint32_t result = 0;
	if (sound.inner()) call_virtual(c, sound.addr, 0x14);
	if (!sound.inner()) result = create_sound(c, sound.addr + 0x40, filename, 5);
	if (!result) {
		const uint32_t inner = sound.inner();
		rc::wr8(c.mem, inner + 0x58, static_cast<uint8_t>((rc::rd8(c.mem, inner + 0x58) & ~1u) |
			(sound.wave_flags().get() & 1)));
		result = load_proxy(c, sound, filename);
		if (!result) {
			if (sound.wave_flags().get() & 2) {
				rc::wr8(c.mem, inner + 0x58, rc::rd8(c.mem, inner + 0x58) | 2);
				const int32_t position = sound.pitch();
				if (position) SoundProxy(c, inner).pitch() = position;
			}
			call_virtual(c, inner, 0x40, {static_cast<uint32_t>(sound.volume().get())});
			call_virtual(c, inner, 0x44, {static_cast<uint32_t>(sound.pan().get())});
		}
	}
	c.esp = entry;
	return result;
}
