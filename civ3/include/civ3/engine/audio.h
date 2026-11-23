// Guest headers shared by the exe's sound proxies and the platform mixer.
#pragma once

#include "civ3/guest/view.h"

namespace civ3 {

struct SoundProxyLayout {
	uint32_t vtable;
	int32_t volume;
	int32_t pan;
	uint32_t properties[9];
	uint32_t loop;
	uint32_t reserved34;
	uint32_t fade_time;
	uint32_t channel;
	uint32_t inner;
	uint32_t flags;
	uint32_t previous;
	uint32_t next;
	uint32_t filename;
	uint32_t type;
	uint32_t wave_flags;
	int32_t pitch;
	uint32_t frequency;
	uint32_t length;
	uint32_t played_at;
};
static_assert(offsetof(SoundProxyLayout, loop) == 0x30);
static_assert(offsetof(SoundProxyLayout, inner) == 0x40);
static_assert(offsetof(SoundProxyLayout, filename) == 0x50);
static_assert(sizeof(SoundProxyLayout) == 0x6c);
struct SoundProxy : View<SoundProxy, SoundProxyLayout> {
	using View::View;
	CIV3_FIELDS(vtable, volume, pan, properties, loop, reserved34, fade_time, channel, inner,
	            flags, previous, next, filename, type, wave_flags, pitch, frequency, length, played_at)
};

struct SoundMemberLayout {
	uint32_t previous;
	uint32_t next;
	uint32_t sound;
};
static_assert(sizeof(SoundMemberLayout) == 12);
struct SoundMember : View<SoundMember, SoundMemberLayout> {
	using View::View;
	CIV3_FIELDS(previous, next, sound)
};

struct SoundChannelLayout {
	uint8_t enabled;
	uint8_t paused;
	uint16_t reserved;
	uint32_t volume;
	uint32_t vtable;
	uint32_t first;
	uint32_t last;
	uint32_t cursor;
	int32_t count;
};
static_assert(offsetof(SoundChannelLayout, first) == 0xc);
static_assert(sizeof(SoundChannelLayout) == 0x1c);
struct SoundChannel : View<SoundChannel, SoundChannelLayout> {
	using View::View;
	CIV3_FIELDS(enabled, paused, volume, vtable, first, last, cursor, count)
};

struct SoundDeviceLayout {
	uint32_t vtable;
	uint32_t device_id;
	uint32_t volume;
	uint32_t reserved_c;
	uint32_t reserved_10;
	uint32_t inner;
	uint32_t reserved_18;
	uint32_t reserved_1c;
	uint32_t reserved_20;
	SoundChannelLayout channels[16];
};
static_assert(offsetof(SoundDeviceLayout, inner) == 0x14);
static_assert(offsetof(SoundDeviceLayout, channels) == 0x24);
static_assert(sizeof(SoundDeviceLayout) == 0x1e4);
struct SoundDevice : View<SoundDevice, SoundDeviceLayout> {
	using View::View;
	CIV3_FIELDS(vtable, device_id, volume, reserved_c, reserved_10, inner, reserved_18, reserved_1c, reserved_20, channels)
	SoundChannel channel(uint32_t i) const { return SoundChannel(mem, addr + 0x24 + i * 0x1c); }
};

} // namespace civ3

namespace civ3 {
struct SoundPlaylistLayout {
	uint8_t pad0[0x58];
	uint32_t tracks[40];
};
static_assert(offsetof(SoundPlaylistLayout, tracks) == 0x58);
static_assert(sizeof(SoundPlaylistLayout) == 0xf8);
struct SoundPlaylist : View<SoundPlaylist, SoundPlaylistLayout> {
	using View::View;
	CIV3_FIELDS(tracks)
};
} // namespace civ3

namespace civ3 {
struct SoundPlaylistProxyLayout {
	embed<SoundProxy> wave;
	uint32_t tracks[40];
	uint32_t count;
};
static_assert(offsetof(SoundPlaylistProxyLayout, tracks) == 0x6c);
static_assert(sizeof(SoundPlaylistProxyLayout) == 0x110);
struct SoundPlaylistProxy : View<SoundPlaylistProxy, SoundPlaylistProxyLayout> {
	using View::View;
	CIV3_FIELDS(wave, tracks, count)
};
} // namespace civ3
