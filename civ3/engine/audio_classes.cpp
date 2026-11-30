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
void civ3::SoundBase::delete_sound(uint32_t a0) { civ3::engine::sound_base_delete(static_cast<civ3::SoundProxy*>(this), a0); }
uint32_t civ3::SoundBase::set_fade_duration(uint32_t) { civ3::detail::vtable_dropped_trap("sound_base_vtable", 0x4, "unused_exe_sound"); }

// sound_proxy_vtable, 0x00670c20
civ3::Vtable civ3::SoundProxy::class_vtable() const { return CIV3_VTABLE(sound_proxy_vtable); }
void civ3::SoundProxy::delete_sound(uint32_t a0) { civ3::engine::sound_proxy_delete(this, a0); }
uint32_t civ3::SoundProxy::set_fade_duration(uint32_t a0) { return civ3::engine::sound_set_fade_time(this, a0); }
uint32_t civ3::SoundProxy::load(const char* a0) { return civ3::engine::sound_proxy_load(this, a0); }
uint32_t civ3::SoundProxy::unload() { return civ3::engine::sound_proxy_unload(this); }
uint32_t civ3::SoundProxy::play() { return civ3::engine::sound_proxy_play(this); }
uint32_t civ3::SoundProxy::stop() { return civ3::engine::sound_proxy_stop(this); }
uint32_t civ3::SoundProxy::start_fade() { return civ3::engine::sound_start_fade(this); }
uint32_t civ3::SoundProxy::fade(uint32_t a0, uint32_t a1, uint32_t a2) { return civ3::engine::sound_fade_parameters(this, a0, a1, a2); }
uint32_t civ3::SoundProxy::set_volume(uint32_t a0) { return civ3::engine::sound_set_volume(this, a0); }
uint32_t civ3::SoundProxy::set_loop(uint32_t a0) { return civ3::engine::sound_set_loop(this, a0); }
uint32_t civ3::SoundProxy::set_fade_up_duration(uint32_t a0) { return civ3::engine::sound_set_fade_up_time(this, a0); }
uint32_t civ3::SoundProxy::is_looping() { return civ3::engine::sound_loop(this); }
uint32_t civ3::SoundProxy::is_playing() { return civ3::engine::sound_proxy_is_playing(this); }
uint32_t civ3::SoundProxy::playback_flags() { civ3::detail::vtable_purecall_trap("sound_proxy_vtable", 0x70, "_purecall"); }
uint32_t civ3::SoundProxy::sound_type() { return civ3::engine::sound_type(this); }
uint32_t civ3::SoundProxy::link_loaded_sound() { return civ3::engine::sound_mark_live(this); }
uint32_t civ3::SoundProxy::unlink_loaded_sound() { return civ3::engine::sound_unlink(this); }

// sound_wave_vtable, 0x00670ca8
civ3::Vtable civ3::SoundWave::class_vtable() const { return CIV3_VTABLE(sound_wave_vtable); }
void civ3::SoundWave::delete_sound(uint32_t a0) { civ3::engine::sound_wave_delete(static_cast<civ3::SoundProxy*>(this), a0); }
uint32_t civ3::SoundWave::open_wave_file(const char* a0, uint32_t a1) { return civ3::engine::sound_wave_open(static_cast<civ3::SoundProxy*>(this), a0, a1); }
uint32_t civ3::SoundWave::load(const char* a0) { return civ3::engine::sound_wave_load(static_cast<civ3::SoundProxy*>(this), a0); }
uint32_t civ3::SoundWave::unload() { return civ3::engine::sound_wave_unload(static_cast<civ3::SoundProxy*>(this)); }
uint32_t civ3::SoundWave::play() { return civ3::engine::sound_play(static_cast<civ3::SoundProxy*>(this)); }
uint32_t civ3::SoundWave::set_volume(uint32_t a0) { return civ3::engine::sound_stream_set_volume(static_cast<civ3::SoundProxy*>(this), a0); }
uint32_t civ3::SoundWave::is_playing() { return civ3::engine::sound_is_playing(static_cast<civ3::SoundProxy*>(this)); }
uint32_t civ3::SoundWave::playback_flags() { return civ3::engine::sound_flags(static_cast<civ3::SoundProxy*>(this)); }
uint32_t civ3::SoundWave::prepare_open(const char* a0, uint32_t a1) { return civ3::engine::sound_wave_configure(static_cast<civ3::SoundProxy*>(this), a0, a1); }
uint32_t civ3::SoundWave::finish_open() { return civ3::engine::sound_wave_deferred_load(static_cast<civ3::SoundProxy*>(this)); }

// sound_playlist_proxy_vtable, 0x00670da0
civ3::Vtable civ3::SoundPlaylistProxy::class_vtable() const { return CIV3_VTABLE(sound_playlist_proxy_vtable); }
void civ3::SoundPlaylistProxy::delete_sound(uint32_t) { civ3::detail::vtable_dropped_trap("sound_playlist_proxy_vtable", 0x0, "unused_exe_sound"); }

// sound_stream_vtable, 0x00670e98
civ3::Vtable civ3::SoundStream::class_vtable() const { return CIV3_VTABLE(sound_stream_vtable); }
void civ3::SoundStream::delete_sound(uint32_t a0) { civ3::engine::sound_stream_delete(static_cast<civ3::SoundProxy*>(this), a0); }
uint32_t civ3::SoundStream::open_amb_file(const char*, uint32_t) { civ3::detail::vtable_dropped_trap("sound_stream_vtable", 0xc4, "unused_exe_sound"); }
uint32_t civ3::SoundStream::load(const char*) { civ3::detail::vtable_dropped_trap("sound_stream_vtable", 0x10, "unused_exe_sound"); }
uint32_t civ3::SoundStream::unload() { return civ3::engine::sound_stream_unload(static_cast<civ3::SoundProxy*>(this)); }
uint32_t civ3::SoundStream::play() { return civ3::engine::sound_stream_play(static_cast<civ3::SoundProxy*>(this)); }
uint32_t civ3::SoundStream::set_volume(uint32_t a0) { return civ3::engine::sound_stream_set_volume(static_cast<civ3::SoundProxy*>(this), a0); }
uint32_t civ3::SoundStream::playback_flags() { return civ3::engine::engine_method_zero(); }
uint32_t civ3::SoundStream::set_external_position(uint32_t a0) { return civ3::engine::sound_stream_set_external_position(static_cast<civ3::SoundProxy*>(this), a0); }

// sound_amb_vtable, 0x00670fe0
civ3::Vtable civ3::SoundAmb::class_vtable() const { return CIV3_VTABLE(sound_amb_vtable); }
void civ3::SoundAmb::delete_sound(uint32_t a0) { civ3::engine::sound_amb_delete(static_cast<civ3::SoundProxy*>(this), a0); }
uint32_t civ3::SoundAmb::open_amb_file(const char* a0, uint32_t a1) { return civ3::engine::sound_amb_open(static_cast<civ3::SoundProxy*>(this), a0, a1); }
uint32_t civ3::SoundAmb::load(const char* a0) { return civ3::engine::sound_amb_load(static_cast<civ3::SoundProxy*>(this), a0); }
uint32_t civ3::SoundAmb::unload() { return civ3::engine::sound_amb_release(static_cast<civ3::SoundProxy*>(this)); }

// sound_device_vtable, 0x006709a8
civ3::Vtable civ3::SoundDevice::class_vtable() const { return CIV3_VTABLE(sound_device_vtable); }
uint32_t civ3::SoundDevice::create_device(uint32_t a0) { return civ3::game::method_zero_1(civ3::Word::from_bits(static_cast<uintptr_t>(a0))); }
uint32_t civ3::SoundDevice::delete_device() { return civ3::engine::engine_method_zero(); }
uint32_t civ3::SoundDevice::initialize_device(uint32_t, uint32_t) { civ3::detail::vtable_purecall_trap("sound_device_vtable", 0x10, "_purecall"); }
uint32_t civ3::SoundDevice::shutdown_device() { civ3::detail::vtable_purecall_trap("sound_device_vtable", 0x14, "_purecall"); }

// sound_wave_manager_vtable, 0x00670a00
civ3::Vtable civ3::SoundWaveManager::class_vtable() const { return CIV3_VTABLE(sound_wave_manager_vtable); }
uint32_t civ3::SoundWaveManager::create_device(uint32_t a0) { return civ3::engine::sound_wave_device_create(static_cast<civ3::SoundDevice*>(this), a0); }
uint32_t civ3::SoundWaveManager::delete_device() { return civ3::engine::sound_wave_device_delete(static_cast<civ3::SoundDevice*>(this)); }
uint32_t civ3::SoundWaveManager::initialize_device(uint32_t a0, uint32_t a1) { return civ3::engine::sound_wave_device_initialize(static_cast<civ3::SoundDevice*>(this), a0, a1); }
uint32_t civ3::SoundWaveManager::shutdown_device() { return civ3::engine::sound_wave_device_shutdown(static_cast<civ3::SoundDevice*>(this)); }
void* civ3::SoundWaveManager::direct_sound() { return civ3::engine::sound_wave_device_direct_sound(static_cast<civ3::SoundDevice*>(this)); }

// sound_midi_manager_vtable, 0x00670ab0
civ3::Vtable civ3::SoundMidiManager::class_vtable() const { return CIV3_VTABLE(sound_midi_manager_vtable); }
uint32_t civ3::SoundMidiManager::initialize_device(uint32_t a0, uint32_t a1) { return civ3::engine::sound_midi_device_initialize(static_cast<civ3::SoundDevice*>(this), a0, a1); }
uint32_t civ3::SoundMidiManager::shutdown_device() { return civ3::engine::sound_midi_device_shutdown(static_cast<civ3::SoundDevice*>(this)); }

// sound_input_manager_vtable, 0x00670b18
civ3::Vtable civ3::SoundInputManager::class_vtable() const { return CIV3_VTABLE(sound_input_manager_vtable); }
uint32_t civ3::SoundInputManager::initialize_device(uint32_t, uint32_t) { civ3::detail::vtable_dropped_trap("sound_input_manager_vtable", 0x10, "unused_exe_sound"); }
uint32_t civ3::SoundInputManager::shutdown_device() { return civ3::engine::sound_input_device_shutdown(static_cast<civ3::SoundDevice*>(this)); }

// sound_member_vtable, 0x00670aac
civ3::Vtable civ3::SoundMemberList::class_vtable() const { return CIV3_VTABLE(sound_member_vtable); }
