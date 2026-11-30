// The sounds' and the sound devices' classes: each class's identity, its
// original vtable, and the methods called through it, each the function its
// vtable's slot holds.
#include "civ3/engine/audio.h"
#include "civ3/engine/biq_record_destruct.h"
#include "civ3/game/folded_methods.h"
#include "civ3/guest/override.h"
#include "civ3/guest/vtable.h"

// sound_base_vtable, 0x00670fd0
civ3::Vtable civ3::SoundBase::class_vtable() const { return CIV3_VTABLE(sound_base_vtable); }
uint32_t civ3::SoundBase::set_fade_duration(uint32_t) { civ3::detail::vtable_dropped_trap("sound_base_vtable", 0x4, "unused_exe_sound"); }

// sound_proxy_vtable, 0x00670c20
civ3::Vtable civ3::SoundProxy::class_vtable() const { return CIV3_VTABLE(sound_proxy_vtable); }
uint32_t civ3::SoundProxy::playback_flags() { civ3::detail::vtable_purecall_trap("sound_proxy_vtable", 0x70, "_purecall"); }

// sound_wave_vtable, 0x00670ca8
civ3::Vtable civ3::SoundWave::class_vtable() const { return CIV3_VTABLE(sound_wave_vtable); }
uint32_t civ3::SoundWave::open_wave_file(const char* a0, uint32_t a1) { return wave_open(a0, a1); }
uint32_t civ3::SoundWave::unload() { return wave_unload(); }
uint32_t civ3::SoundWave::play() { return wave_play(); }
uint32_t civ3::SoundWave::set_volume(uint32_t a0) { return stream_set_volume(a0); }
uint32_t civ3::SoundWave::is_playing() { return wave_is_playing(); }
uint32_t civ3::SoundWave::finish_open() { return wave_deferred_load(); }

// sound_playlist_proxy_vtable, 0x00670da0
civ3::Vtable civ3::SoundPlaylistProxy::class_vtable() const { return CIV3_VTABLE(sound_playlist_proxy_vtable); }
void civ3::SoundPlaylistProxy::delete_sound(uint32_t) { civ3::detail::vtable_dropped_trap("sound_playlist_proxy_vtable", 0x0, "unused_exe_sound"); }

// sound_stream_vtable, 0x00670e98
civ3::Vtable civ3::SoundStream::class_vtable() const { return CIV3_VTABLE(sound_stream_vtable); }
uint32_t civ3::SoundStream::open_amb_file(const char*, uint32_t) { civ3::detail::vtable_dropped_trap("sound_stream_vtable", 0xc4, "unused_exe_sound"); }
uint32_t civ3::SoundStream::load(const char*) { civ3::detail::vtable_dropped_trap("sound_stream_vtable", 0x10, "unused_exe_sound"); }
uint32_t civ3::SoundStream::set_volume(uint32_t a0) { return stream_set_volume(a0); }
uint32_t civ3::SoundStream::playback_flags() { return civ3::engine::engine_method_zero(); }

// sound_amb_vtable, 0x00670fe0
civ3::Vtable civ3::SoundAmb::class_vtable() const { return CIV3_VTABLE(sound_amb_vtable); }

// sound_device_vtable, 0x006709a8
civ3::Vtable civ3::SoundDevice::class_vtable() const { return CIV3_VTABLE(sound_device_vtable); }
uint32_t civ3::SoundDevice::create_device(uint32_t a0) { return civ3::game::method_zero_1(civ3::Word::from_bits(static_cast<uintptr_t>(a0))); }
uint32_t civ3::SoundDevice::delete_device() { return civ3::engine::engine_method_zero(); }
uint32_t civ3::SoundDevice::initialize_device(uint32_t, uint32_t) { civ3::detail::vtable_purecall_trap("sound_device_vtable", 0x10, "_purecall"); }
uint32_t civ3::SoundDevice::shutdown_device() { civ3::detail::vtable_purecall_trap("sound_device_vtable", 0x14, "_purecall"); }

// sound_wave_manager_vtable, 0x00670a00
civ3::Vtable civ3::SoundWaveManager::class_vtable() const { return CIV3_VTABLE(sound_wave_manager_vtable); }
void* civ3::SoundWaveManager::direct_sound() { return wave_device_direct_sound(); }

// sound_midi_manager_vtable, 0x00670ab0
civ3::Vtable civ3::SoundMidiManager::class_vtable() const { return CIV3_VTABLE(sound_midi_manager_vtable); }

// sound_input_manager_vtable, 0x00670b18
civ3::Vtable civ3::SoundInputManager::class_vtable() const { return CIV3_VTABLE(sound_input_manager_vtable); }
uint32_t civ3::SoundInputManager::initialize_device(uint32_t, uint32_t) { civ3::detail::vtable_dropped_trap("sound_input_manager_vtable", 0x10, "unused_exe_sound"); }

// sound_member_vtable, 0x00670aac
civ3::Vtable civ3::SoundMemberList::class_vtable() const { return CIV3_VTABLE(sound_member_vtable); }
