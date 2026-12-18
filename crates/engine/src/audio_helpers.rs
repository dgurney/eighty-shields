//! Shared folded methods (the engine's functions that do nothing but
//! return 0, which the original's tables share), the sound classes'
//! smaller methods and the static playlist proxy's lifetime.

use crate::audio::{
	Ambience, MPEG_STREAM_CLASS, Midi, MpegStream, Sound, SoundProxy, SoundRef, Wave,
};
use crate::state::EngineState;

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

impl Ambience {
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

	pub fn unload(es: &mut EngineState, sound: SoundRef) {
		SoundProxy::unload(es, sound);
	}
}

impl Midi {
	/// The frame its AMB set's animation shows, given to its inner sound.
	pub fn set_external_position(es: &mut EngineState, sound: SoundRef, position: u32) {
		if let Some(inner) = es.sounds[sound].proxy().inner {
			SoundProxy::library_call(es, inner, |s, v| s.set_frame(v, position));
		}
	}
}

impl MpegStream {
	/// The playlist: a wave, no tracks.
	pub fn new() -> Self {
		Self {
			wave: SoundProxy {
				vtable: MPEG_STREAM_CLASS,
				..Wave::new_proxy()
			},
			..Self::default()
		}
	}

	/// Its tracks' names freed, then the wave's destructor.
	pub fn destruct(es: &mut EngineState, sound: SoundRef) {
		if let Sound::MpegStream(playlist) = &mut es.sounds[sound] {
			playlist.tracks.fill(None);
		}
		Wave::destruct(es, sound);
	}
}
