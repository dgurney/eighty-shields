//! A playback stream on the host's default audio device (SDL's), which the
//! game's mixer and the movies' sound play through. Opening gives up when the
//! device has not opened within a short wait: a PipeWire sink held by
//! another program can keep an open waiting indefinitely.

use std::ffi::{CStr, c_int, c_void};
use std::ptr::{self, NonNull};
use std::sync::{LazyLock, Once};
use std::time::Duration;

use civ3_core::process;
use sdl3_sys::audio::*;
use sdl3_sys::error::SDL_GetError;
use sdl3_sys::hints::{SDL_HINT_AUDIO_DRIVER, SDL_HINT_DEFAULT, SDL_SetHintWithPriority};
use sdl3_sys::init::{SDL_INIT_AUDIO, SDL_InitSubSystem, SDL_QuitSubSystem};

use crate::output::{OpenError, PlaybackOpener};
use crate::{Level, log};

fn sdl_error() -> String {
	// SAFETY: SDL_GetError returns the calling thread's message, NUL-terminated.
	unsafe { CStr::from_ptr(SDL_GetError()) }
		.to_string_lossy()
		.into_owned()
}

// SDL's dummy audio outside the game's executable (process::interactive),
// before SDL starts its audio. The hint's priority is below the
// environment's, whose SDL_AUDIO_DRIVER still decides.
fn default_audio_driver() {
	static ONCE: Once = Once::new();
	ONCE.call_once(|| {
		if !process::interactive() {
			// SAFETY: SDL copies the NUL-terminated strings.
			unsafe {
				SDL_SetHintWithPriority(SDL_HINT_AUDIO_DRIVER, c"dummy".as_ptr(), SDL_HINT_DEFAULT)
			};
		}
	});
}

// The stream, as a pull reaches it.
pub struct Stream(NonNull<SDL_AudioStream>);

// SAFETY: SDL's audio streams lock themselves; every call here is one SDL
// makes safe from any thread.
unsafe impl Send for Stream {}
unsafe impl Sync for Stream {}

impl Stream {
	// Queues samples (32-bit floats, the channels interleaved), or gives
	// SDL's error.
	pub fn put(&self, samples: &[f32]) -> Result<(), String> {
		// SAFETY: the stream lives while its Playback does, and SDL copies the
		// samples before returning.
		let put = unsafe {
			SDL_PutAudioStreamData(
				self.0.as_ptr(),
				samples.as_ptr().cast(),
				size_of_val(samples) as c_int,
			)
		};
		if put { Ok(()) } else { Err(sdl_error()) }
	}

	// Gain applies as SDL consumes samples, including those already queued.
	pub fn set_muted(&self, muted: bool) {
		// SAFETY: as in put.
		unsafe { SDL_SetAudioStreamGain(self.0.as_ptr(), if muted { 0.0 } else { 1.0 }) };
	}

	// The bytes queued and not yet played.
	pub fn queued_bytes(&self) -> i32 {
		// SAFETY: as in put.
		unsafe { SDL_GetAudioStreamQueued(self.0.as_ptr()) }
	}

	pub fn clear(&self) {
		// SAFETY: as in put.
		unsafe { SDL_ClearAudioStream(self.0.as_ptr()) };
	}
}

type Pull = Box<dyn FnMut(&Stream, i32) + Send>;

pub struct Playback {
	stream: Stream,
	pull: Option<Box<Pull>>,
}

// A stream that opened, or SDL's error; a late open's stream is destroyed
// with it, before a retry can take SDL's device lock.
struct Opened {
	stream: *mut SDL_AudioStream,
	error: String,
}

// SAFETY: the stream is paused and has no callback; either thread may destroy
// it through SDL.
unsafe impl Send for Opened {}

impl Drop for Opened {
	fn drop(&mut self) {
		if !self.stream.is_null() {
			// SAFETY: this result still owns the stream.
			unsafe { SDL_DestroyAudioStream(self.stream) };
		}
	}
}

unsafe extern "C" fn pulled(
	user: *mut c_void,
	stream: *mut SDL_AudioStream,
	additional: c_int,
	_: c_int,
) {
	// SAFETY: `user` is the Playback's boxed pull, which outlives the stream's
	// callbacks (the stream is destroyed first), and SDL makes one call at a
	// time for a stream.
	let pull = unsafe { &mut *user.cast::<Pull>() };
	if let Some(stream) = NonNull::new(stream) {
		pull(&Stream(stream), additional);
	}
}

impl Playback {
	// A stream of `channels` channels of 32-bit floats at `rate` frames a
	// second, paused.
	pub fn open(channels: u16, rate: u32) -> Result<Self, String> {
		static OPENER: LazyLock<PlaybackOpener> = LazyLock::new(PlaybackOpener::default);
		default_audio_driver();
		// SAFETY: SDL counts the subsystem's users; every success is matched
		// by a quit.
		if !unsafe { SDL_InitSubSystem(SDL_INIT_AUDIO) } {
			return Err(sdl_error());
		}
		let spec = SDL_AudioSpec {
			format: SDL_AUDIO_F32,
			channels: c_int::from(channels),
			freq: rate as c_int,
		};
		let status = OPENER.open(
			Duration::from_secs(2),
			move || {
				// SAFETY: SDL reads the spec during the call.
				let stream = unsafe {
					SDL_OpenAudioDeviceStream(
						SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK,
						&spec,
						None,
						ptr::null_mut(),
					)
				};
				// SDL's error is per thread.
				let error = if stream.is_null() {
					sdl_error()
				} else {
					String::new()
				};
				Opened { stream, error }
			},
			|| {
				log(
					Level::Info,
					format_args!("audio: the playback device finished opening after the timeout"),
				);
			},
		);
		let error = match status {
			Ok(mut opened) => {
				if let Some(stream) =
					NonNull::new(std::mem::replace(&mut opened.stream, ptr::null_mut()))
				{
					return Ok(Self {
						stream: Stream(stream),
						pull: None,
					});
				}
				std::mem::take(&mut opened.error)
			}
			Err(OpenError::Busy) => "the device is still not ready".into(),
			Err(OpenError::TimedOut) => {
				// A pending SDL open can hold its device lock. Keep the
				// subsystem alive when this caller drops its reference, so
				// that it can return.
				// SAFETY: as above.
				unsafe { SDL_InitSubSystem(SDL_INIT_AUDIO) };
				"the device did not start within 2 s; another program may be using it exclusively"
					.into()
			}
			Err(OpenError::Worker) => "the playback device worker could not open the device".into(),
		};
		// SAFETY: matches this call's init.
		unsafe { SDL_QuitSubSystem(SDL_INIT_AUDIO) };
		Err(error)
	}

	// SDL calls `pull` on its audio thread when it wants `additional` more
	// bytes; set while the stream is still paused.
	pub fn on_pull(&mut self, pull: impl FnMut(&Stream, i32) + Send + 'static) {
		let mut pull: Box<Pull> = Box::new(Box::new(pull));
		let user: *mut Pull = &mut *pull;
		// SAFETY: the boxed pull stays at its address until Drop, after the
		// stream is gone.
		unsafe { SDL_SetAudioStreamGetCallback(self.stream.0.as_ptr(), Some(pulled), user.cast()) };
		self.pull = Some(pull);
	}

	pub fn stream(&self) -> &Stream {
		&self.stream
	}

	pub fn resume(&self) {
		// SAFETY: the stream lives while self does.
		unsafe { SDL_ResumeAudioStreamDevice(self.stream.0.as_ptr()) };
	}

	// The device's name and SDL's driver, for the log.
	pub fn device(&self) -> (String, String) {
		// SAFETY: SDL returns NUL-terminated strings it owns, or null.
		unsafe {
			let name = SDL_GetAudioDeviceName(SDL_GetAudioStreamDevice(self.stream.0.as_ptr()));
			let driver = SDL_GetCurrentAudioDriver();
			let text = |p: *const std::ffi::c_char| {
				if p.is_null() {
					"?".to_owned()
				} else {
					CStr::from_ptr(p).to_string_lossy().into_owned()
				}
			};
			(text(name), text(driver))
		}
	}

	// The device's own buffer, in seconds.
	pub fn latency(&self) -> f64 {
		let mut spec = SDL_AudioSpec {
			format: SDL_AUDIO_F32,
			channels: 0,
			freq: 0,
		};
		let mut frames = 0;
		// SAFETY: SDL fills the spec and the count.
		let ok = unsafe {
			SDL_GetAudioDeviceFormat(
				SDL_GetAudioStreamDevice(self.stream.0.as_ptr()),
				&mut spec,
				&mut frames,
			)
		};
		if !ok || spec.freq <= 0 {
			return 0.0;
		}
		f64::from(frames) / f64::from(spec.freq)
	}

	// Runs `with` while SDL's lock of the stream is held, which its pull
	// callback waits for.
	pub fn locked<T>(&self, with: impl FnOnce(&Stream) -> T) -> T {
		// SAFETY: lock and unlock pair on this thread.
		unsafe { SDL_LockAudioStream(self.stream.0.as_ptr()) };
		let result = with(&self.stream);
		unsafe { SDL_UnlockAudioStream(self.stream.0.as_ptr()) };
		result
	}
}

impl Drop for Playback {
	fn drop(&mut self) {
		// SAFETY: destroying the stream ends its callbacks before the pull is
		// dropped; the quit matches open's init.
		unsafe {
			SDL_DestroyAudioStream(self.stream.0.as_ptr());
			SDL_QuitSubSystem(SDL_INIT_AUDIO);
		}
	}
}
