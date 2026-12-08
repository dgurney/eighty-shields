//! The sounds' and the sound devices' classes: each class's identity, its
//! original vtable, and the methods called through it, each the function
//! its vtable's slot holds. A slot's function of a class whose vtable the
//! original's tables drop or leave pure traps. The classes' vtables are
//! `audio`'s `*_class` constants, which their constructors write.

use civ3_base::diagnostics::{vtable_dropped_trap, vtable_purecall_trap};

use crate::audio::{
	SoundPlaylistProxy, SoundProxy, SoundRef, SoundStream, SoundWave, SoundWaveManager,
};
use crate::state::EngineState;

impl SoundProxy {
	/// sound_base_vtable's slot 0x04, which the original's tables drop.
	pub fn set_fade_duration_base() -> ! {
		vtable_dropped_trap("sound_base_vtable", 0x4, "unused_exe_sound")
	}

	/// sound_proxy_vtable's slot 0x70, pure.
	pub fn playback_flags() -> ! {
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
	pub fn delete() -> ! {
		vtable_dropped_trap("sound_playlist_proxy_vtable", 0x0, "unused_exe_sound")
	}
}

impl SoundStream {
	/// sound_stream_vtable's slot 0x10, which the original's tables drop.
	pub fn load() -> ! {
		vtable_dropped_trap("sound_stream_vtable", 0x10, "unused_exe_sound")
	}

	pub fn set_volume(es: &mut EngineState, sound: SoundRef, volume: u32) -> u32 {
		SoundProxy::stream_set_volume(es, sound, volume)
	}

	/// Slot 0x70: the engine's function that answers 0.
	pub fn playback_flags() -> u32 {
		0
	}
}

impl SoundWaveManager {
	/// The wave device's DirectSound object, which the platform has none
	/// of.
	pub fn direct_sound(_es: &mut EngineState) -> u32 {
		0
	}
}
