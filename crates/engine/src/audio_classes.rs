//! The sounds' and the sound devices' classes: each class's identity, its
//! original vtable, and the methods called through it, each the function
//! its vtable's slot holds. A slot's function of a class whose vtable the
//! original's tables drop or leave pure traps. The classes' vtables are
//! `audio`'s `*_class` constants, which their constructors write.

use civ3_base::diagnostics::{vtable_dropped_trap, vtable_purecall_trap};

use crate::audio::{
	SoundDevice, SoundDevicePlace, SoundInputManager, SoundPlaylistProxy, SoundProxy, SoundRef,
	SoundStream, SoundWave, SoundWaveManager,
};
use crate::audio_helpers::engine_method_zero;
use crate::game::folded_methods::method_zero_1;
use crate::state::EngineState;
use crate::timer::Word;

impl SoundProxy {
	/// sound_base_vtable's slot 0x04, which the original's tables drop.
	pub fn set_fade_duration_base(es: &mut EngineState, sound: SoundRef, duration: u32) -> u32 {
		vtable_dropped_trap("sound_base_vtable", 0x4, "unused_exe_sound")
	}

	/// sound_proxy_vtable's slot 0x70, pure.
	pub fn playback_flags(es: &mut EngineState, sound: SoundRef) -> u32 {
		vtable_purecall_trap("sound_proxy_vtable", 0x70, "_purecall")
	}
}

impl SoundWave {
	pub fn open_wave_file(
		es: &mut EngineState,
		sound: SoundRef,
		filename: Option<&[u8]>,
		flags: u32,
	) -> u32 {
		SoundProxy::wave_open(es, sound, filename, flags)
	}

	pub fn unload(es: &mut EngineState, sound: SoundRef) -> u32 {
		SoundProxy::wave_unload(es, sound)
	}

	pub fn play(es: &mut EngineState, sound: SoundRef) -> u32 {
		SoundProxy::wave_play(es, sound)
	}

	pub fn set_volume(es: &mut EngineState, sound: SoundRef, volume: u32) -> u32 {
		SoundProxy::stream_set_volume(es, sound, volume)
	}

	pub fn is_playing(es: &mut EngineState, sound: SoundRef) -> u32 {
		SoundProxy::wave_is_playing(es, sound)
	}

	pub fn finish_open(es: &mut EngineState, sound: SoundRef) -> u32 {
		SoundProxy::wave_deferred_load(es, sound)
	}
}

impl SoundPlaylistProxy {
	/// sound_playlist_proxy_vtable's slot 0, which the original's tables
	/// drop.
	pub fn delete_sound(es: &mut EngineState, sound: SoundRef, flags: u32) {
		vtable_dropped_trap("sound_playlist_proxy_vtable", 0x0, "unused_exe_sound")
	}
}

impl SoundStream {
	/// sound_stream_vtable's slot 0xc4, which the original's tables drop.
	pub fn open_amb_file(
		es: &mut EngineState,
		sound: SoundRef,
		filename: &[u8],
		flags: u32,
	) -> u32 {
		vtable_dropped_trap("sound_stream_vtable", 0xc4, "unused_exe_sound")
	}

	/// sound_stream_vtable's slot 0x10, which the original's tables drop.
	pub fn load(es: &mut EngineState, sound: SoundRef, filename: &[u8]) -> u32 {
		vtable_dropped_trap("sound_stream_vtable", 0x10, "unused_exe_sound")
	}

	pub fn set_volume(es: &mut EngineState, sound: SoundRef, volume: u32) -> u32 {
		SoundProxy::stream_set_volume(es, sound, volume)
	}

	pub fn playback_flags(es: &mut EngineState, sound: SoundRef) -> u32 {
		engine_method_zero()
	}
}

impl SoundDevice {
	pub fn create_device(es: &mut EngineState, device: SoundDevicePlace, flags: u32) -> u32 {
		method_zero_1(Word::Integer(flags))
	}

	pub fn delete_device(es: &mut EngineState, device: SoundDevicePlace) -> u32 {
		engine_method_zero()
	}

	/// sound_device_vtable's slot 0x10, pure.
	pub fn initialize_device(
		es: &mut EngineState,
		device: SoundDevicePlace,
		unused: u32,
		flags: u32,
	) -> u32 {
		vtable_purecall_trap("sound_device_vtable", 0x10, "_purecall")
	}

	/// sound_device_vtable's slot 0x14, pure.
	pub fn shutdown_device(es: &mut EngineState, device: SoundDevicePlace) -> u32 {
		vtable_purecall_trap("sound_device_vtable", 0x14, "_purecall")
	}
}

impl SoundWaveManager {
	/// The wave device's DirectSound object, which the platform has none
	/// of.
	pub fn direct_sound(es: &mut EngineState) -> u32 {
		SoundDevice::wave_device_direct_sound(es, SoundDevicePlace::Wave)
	}
}

impl SoundInputManager {
	/// sound_input_manager_vtable's slot 0x10, which the original's tables
	/// drop.
	pub fn initialize_device(es: &mut EngineState, unused_0: u32, unused_1: u32) -> u32 {
		vtable_dropped_trap("sound_input_manager_vtable", 0x10, "unused_exe_sound")
	}
}
