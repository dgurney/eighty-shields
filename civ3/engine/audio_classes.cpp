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
void civ3::SoundBase::delete_sound(uint32_t a0) { return civ3::detail::call_slot<&civ3::engine::sound_base_delete, void>(this, a0); }
uint32_t civ3::SoundBase::set_fade_duration(uint32_t) { civ3::detail::vtable_dropped_trap("sound_base_vtable", 0x4, "unused_exe_sound"); }

// sound_proxy_vtable, 0x00670c20
civ3::Vtable civ3::SoundProxy::class_vtable() const { return CIV3_VTABLE(sound_proxy_vtable); }
void civ3::SoundProxy::delete_sound(uint32_t a0) { return civ3::detail::call_slot<&civ3::engine::sound_proxy_delete, void>(this, a0); }
uint32_t civ3::SoundProxy::set_fade_duration(uint32_t a0) { return civ3::detail::call_slot<&civ3::engine::sound_set_fade_time, uint32_t>(this, a0); }
uint32_t civ3::SoundProxy::load(const char* a0) { return civ3::detail::call_slot<&civ3::engine::sound_proxy_load, uint32_t>(this, a0); }
uint32_t civ3::SoundProxy::unload() { return civ3::detail::call_slot<&civ3::engine::sound_proxy_unload, uint32_t>(this); }
uint32_t civ3::SoundProxy::play() { return civ3::detail::call_slot<&civ3::engine::sound_proxy_play, uint32_t>(this); }
uint32_t civ3::SoundProxy::stop() { return civ3::detail::call_slot<&civ3::engine::sound_proxy_stop, uint32_t>(this); }
uint32_t civ3::SoundProxy::start_fade() { return civ3::detail::call_slot<&civ3::engine::sound_start_fade, uint32_t>(this); }
uint32_t civ3::SoundProxy::fade(uint32_t a0, uint32_t a1, uint32_t a2) { return civ3::detail::call_slot<&civ3::engine::sound_fade_parameters, uint32_t>(this, a0, a1, a2); }
uint32_t civ3::SoundProxy::set_volume(uint32_t a0) { return civ3::detail::call_slot<&civ3::engine::sound_set_volume, uint32_t>(this, a0); }
uint32_t civ3::SoundProxy::set_loop(uint32_t a0) { return civ3::detail::call_slot<&civ3::engine::sound_set_loop, uint32_t>(this, a0); }
uint32_t civ3::SoundProxy::set_fade_up_duration(uint32_t a0) { return civ3::detail::call_slot<&civ3::engine::sound_set_fade_up_time, uint32_t>(this, a0); }
uint32_t civ3::SoundProxy::is_looping() { return civ3::detail::call_slot<&civ3::engine::sound_loop, uint32_t>(this); }
uint32_t civ3::SoundProxy::is_playing() { return civ3::detail::call_slot<&civ3::engine::sound_proxy_is_playing, uint32_t>(this); }
uint32_t civ3::SoundProxy::playback_flags() { civ3::detail::vtable_purecall_trap("sound_proxy_vtable", 0x70, "_purecall"); }
uint32_t civ3::SoundProxy::sound_type() { return civ3::detail::call_slot<&civ3::engine::sound_type, uint32_t>(this); }
uint32_t civ3::SoundProxy::link_loaded_sound() { return civ3::detail::call_slot<&civ3::engine::sound_mark_live, uint32_t>(this); }
uint32_t civ3::SoundProxy::unlink_loaded_sound() { return civ3::detail::call_slot<&civ3::engine::sound_unlink, uint32_t>(this); }

// sound_wave_vtable, 0x00670ca8
civ3::Vtable civ3::SoundWave::class_vtable() const { return CIV3_VTABLE(sound_wave_vtable); }
void civ3::SoundWave::delete_sound(uint32_t a0) { return civ3::detail::call_slot<&civ3::engine::sound_wave_delete, void>(this, a0); }
uint32_t civ3::SoundWave::open_wave_file(const char* a0, uint32_t a1) { return civ3::detail::call_slot<&civ3::engine::sound_wave_open, uint32_t>(this, a0, a1); }
uint32_t civ3::SoundWave::load(const char* a0) { return civ3::detail::call_slot<&civ3::engine::sound_wave_load, uint32_t>(this, a0); }
uint32_t civ3::SoundWave::unload() { return civ3::detail::call_slot<&civ3::engine::sound_wave_unload, uint32_t>(this); }
uint32_t civ3::SoundWave::play() { return civ3::detail::call_slot<&civ3::engine::sound_play, uint32_t>(this); }
uint32_t civ3::SoundWave::set_volume(uint32_t a0) { return civ3::detail::call_slot<&civ3::engine::sound_stream_set_volume, uint32_t>(this, a0); }
uint32_t civ3::SoundWave::is_playing() { return civ3::detail::call_slot<&civ3::engine::sound_is_playing, uint32_t>(this); }
uint32_t civ3::SoundWave::playback_flags() { return civ3::detail::call_slot<&civ3::engine::sound_flags, uint32_t>(this); }
uint32_t civ3::SoundWave::prepare_open(const char* a0, uint32_t a1) { return civ3::detail::call_slot<&civ3::engine::sound_wave_configure, uint32_t>(this, a0, a1); }
uint32_t civ3::SoundWave::finish_open() { return civ3::detail::call_slot<&civ3::engine::sound_wave_deferred_load, uint32_t>(this); }

// sound_playlist_proxy_vtable, 0x00670da0
civ3::Vtable civ3::SoundPlaylistProxy::class_vtable() const { return CIV3_VTABLE(sound_playlist_proxy_vtable); }
void civ3::SoundPlaylistProxy::delete_sound(uint32_t) { civ3::detail::vtable_dropped_trap("sound_playlist_proxy_vtable", 0x0, "unused_exe_sound"); }

// sound_stream_vtable, 0x00670e98
civ3::Vtable civ3::SoundStream::class_vtable() const { return CIV3_VTABLE(sound_stream_vtable); }
void civ3::SoundStream::delete_sound(uint32_t a0) { return civ3::detail::call_slot<&civ3::engine::sound_stream_delete, void>(this, a0); }
uint32_t civ3::SoundStream::open_amb_file(const char*, uint32_t) { civ3::detail::vtable_dropped_trap("sound_stream_vtable", 0xc4, "unused_exe_sound"); }
uint32_t civ3::SoundStream::load(const char*) { civ3::detail::vtable_dropped_trap("sound_stream_vtable", 0x10, "unused_exe_sound"); }
uint32_t civ3::SoundStream::unload() { return civ3::detail::call_slot<&civ3::engine::sound_stream_unload, uint32_t>(this); }
uint32_t civ3::SoundStream::play() { return civ3::detail::call_slot<&civ3::engine::sound_stream_play, uint32_t>(this); }
uint32_t civ3::SoundStream::set_volume(uint32_t a0) { return civ3::detail::call_slot<&civ3::engine::sound_stream_set_volume, uint32_t>(this, a0); }
uint32_t civ3::SoundStream::playback_flags() { return civ3::detail::call_slot_no_this<&civ3::engine::engine_method_zero, uint32_t>(); }
uint32_t civ3::SoundStream::set_external_position(uint32_t a0) { return civ3::detail::call_slot<&civ3::engine::sound_stream_set_external_position, uint32_t>(this, a0); }

// sound_amb_vtable, 0x00670fe0
civ3::Vtable civ3::SoundAmb::class_vtable() const { return CIV3_VTABLE(sound_amb_vtable); }
void civ3::SoundAmb::delete_sound(uint32_t a0) { return civ3::detail::call_slot<&civ3::engine::sound_amb_delete, void>(this, a0); }
uint32_t civ3::SoundAmb::open_amb_file(const char* a0, uint32_t a1) { return civ3::detail::call_slot<&civ3::engine::sound_amb_open, uint32_t>(this, a0, a1); }
uint32_t civ3::SoundAmb::load(const char* a0) { return civ3::detail::call_slot<&civ3::engine::sound_amb_load, uint32_t>(this, a0); }
uint32_t civ3::SoundAmb::unload() { return civ3::detail::call_slot<&civ3::engine::sound_amb_release, uint32_t>(this); }

// sound_device_vtable, 0x006709a8
civ3::Vtable civ3::SoundDevice::class_vtable() const { return CIV3_VTABLE(sound_device_vtable); }
uint32_t civ3::SoundDevice::create_device(uint32_t a0) { return civ3::detail::call_slot_no_this<&civ3::game::method_zero_1, uint32_t>(a0); }
uint32_t civ3::SoundDevice::delete_device() { return civ3::detail::call_slot_no_this<&civ3::engine::engine_method_zero, uint32_t>(); }
uint32_t civ3::SoundDevice::initialize_device(uint32_t, uint32_t) { civ3::detail::vtable_purecall_trap("sound_device_vtable", 0x10, "_purecall"); }
uint32_t civ3::SoundDevice::shutdown_device() { civ3::detail::vtable_purecall_trap("sound_device_vtable", 0x14, "_purecall"); }

// sound_wave_manager_vtable, 0x00670a00
civ3::Vtable civ3::SoundWaveManager::class_vtable() const { return CIV3_VTABLE(sound_wave_manager_vtable); }
uint32_t civ3::SoundWaveManager::create_device(uint32_t a0) { return civ3::detail::call_slot<&civ3::engine::sound_wave_device_create, uint32_t>(this, a0); }
uint32_t civ3::SoundWaveManager::delete_device() { return civ3::detail::call_slot<&civ3::engine::sound_wave_device_delete, uint32_t>(this); }
uint32_t civ3::SoundWaveManager::initialize_device(uint32_t a0, uint32_t a1) { return civ3::detail::call_slot<&civ3::engine::sound_wave_device_initialize, uint32_t>(this, a0, a1); }
uint32_t civ3::SoundWaveManager::shutdown_device() { return civ3::detail::call_slot<&civ3::engine::sound_wave_device_shutdown, uint32_t>(this); }
void* civ3::SoundWaveManager::direct_sound() { return civ3::detail::call_slot<&civ3::engine::sound_wave_device_direct_sound, void*>(this); }

// sound_midi_manager_vtable, 0x00670ab0
civ3::Vtable civ3::SoundMidiManager::class_vtable() const { return CIV3_VTABLE(sound_midi_manager_vtable); }
uint32_t civ3::SoundMidiManager::initialize_device(uint32_t a0, uint32_t a1) { return civ3::detail::call_slot<&civ3::engine::sound_midi_device_initialize, uint32_t>(this, a0, a1); }
uint32_t civ3::SoundMidiManager::shutdown_device() { return civ3::detail::call_slot<&civ3::engine::sound_midi_device_shutdown, uint32_t>(this); }

// sound_input_manager_vtable, 0x00670b18
civ3::Vtable civ3::SoundInputManager::class_vtable() const { return CIV3_VTABLE(sound_input_manager_vtable); }
uint32_t civ3::SoundInputManager::initialize_device(uint32_t, uint32_t) { civ3::detail::vtable_dropped_trap("sound_input_manager_vtable", 0x10, "unused_exe_sound"); }
uint32_t civ3::SoundInputManager::shutdown_device() { return civ3::detail::call_slot<&civ3::engine::sound_input_device_shutdown, uint32_t>(this); }

// sound_member_vtable, 0x00670aac
civ3::Vtable civ3::SoundMemberList::class_vtable() const { return CIV3_VTABLE(sound_member_vtable); }
