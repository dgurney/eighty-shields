//! Shared folded methods (the engine's functions that do nothing but
//! return 0, which the original's tables share), the sound classes'
//! smaller methods and the static playlist proxy's lifetime.

use civ3_audio::Device;

use crate::audio::{
	AudioDevice, Sound, SoundAmb, SoundInputManager, SoundPlaylistProxy, SoundProxy, SoundRef,
	SoundStream, SoundWave, sound_playlist_proxy_class,
};
use crate::state::EngineState;
use crate::timer::Word;

pub fn engine_noop_argument(unused: Word) -> u32 {
	0
}

pub fn engine_zero_argument(unused: u32) -> u32 {
	0
}

pub fn engine_zero() -> u32 {
	0
}

pub fn engine_method_zero() -> u32 {
	0
}

/// The original's debug trace, which does nothing: 0.
pub fn debug_trace() -> u32 {
	0
}

/// The BIQ records' destructor callback, which does nothing: 0.
pub fn biq_record_destruct() -> u32 {
	0
}

impl SoundProxy {
	/// Its inner sound faded from `start_volume` to `target_volume` over
	/// `duration` milliseconds; 0 without one.
	pub fn fade(
		es: &mut EngineState,
		sound: SoundRef,
		target_volume: u32,
		start_volume: u32,
		duration: u32,
	) -> u32 {
		match es.sounds[sound].proxy().inner {
			Some(inner) => SoundProxy::library_call(es, inner, |s, v| {
				s.fade(v, target_volume, start_volume, duration)
			}),
			None => 0,
		}
	}
}

impl SoundAmb {
	pub fn open_amb_file(
		es: &mut EngineState,
		sound: SoundRef,
		filename: &[u8],
		flags: u32,
	) -> u32 {
		if flags & 1 != 0 {
			es.sounds[sound].proxy_mut().wave_flags |= 2;
		}
		Sound::load(es, sound, filename)
	}

	pub fn unload(es: &mut EngineState, sound: SoundRef) -> u32 {
		SoundProxy::unload(es, sound);
		0
	}
}

impl SoundStream {
	/// The frame its AMB set's animation shows, given to its inner sound.
	pub fn set_external_position(es: &mut EngineState, sound: SoundRef, position: u32) -> u32 {
		if let Some(inner) = es.sounds[sound].proxy().inner {
			SoundProxy::library_call(es, inner, |s, v| s.set_frame(v, position));
		}
		0
	}
}

impl SoundInputManager {
	pub fn shutdown_device(es: &mut EngineState) -> u32 {
		let device = es.sound_input_manager.device.0;
		if device != Device::None {
			civ3_audio::shutdown_device(device);
			civ3_audio::delete_device(device);
			es.sound_input_manager.device = AudioDevice(Device::None);
		}
		0
	}
}

impl SoundPlaylistProxy {
	/// The playlist: a wave, no tracks.
	pub fn new() -> Self {
		let mut wave = SoundWave::new();
		wave.vtable = sound_playlist_proxy_class;
		Self {
			wave,
			tracks: std::array::from_fn(|_| None),
			count: 0,
		}
	}

	/// Its tracks' names freed, then the wave's destructor.
	pub fn destruct(es: &mut EngineState, sound: SoundRef) {
		if let Sound::PlaylistProxy(playlist) = &mut es.sounds[sound] {
			playlist.tracks.fill(None);
		}
		SoundWave::destruct(es, sound);
	}
}
