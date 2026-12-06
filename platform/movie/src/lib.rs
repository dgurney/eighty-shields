#![deny(unsafe_code)]
//! Playback of the game's Bink movies into the game's window, with their
//! sound on the host's device. Movies pace to the sound outside the virtual
//! clock; in deterministic mode none plays.

mod clock;
// The unit tests exercise the clock, colour conversion, clipping and the
// dump without FFmpeg, a display or a device.
#[cfg(not(test))]
#[allow(unsafe_code)]
mod ffmpeg;
#[cfg(not(test))]
mod playback;
mod video;
mod wav;

#[cfg(not(test))]
pub use api::*;

#[cfg(not(test))]
mod api {
	use civ3_core::rounds;

	use crate::playback::{self, Movie};

	// A movie that plays, at its place in the window.
	pub struct Playback(Box<Movie>);

	// The movie at the guest path `path`, at (x, y) in the window; none where
	// it cannot play (or is the intro, which the settings skip, or in
	// deterministic mode).
	pub fn open(path: &[u8], x: i32, y: i32) -> Option<Playback> {
		rounds::effect("movie::open");
		let skip_intro = civ3_io::config::current().skip_intro;
		playback::open(path, x, y, skip_intro).map(|movie| Playback(Box::new(movie)))
	}

	// The FFmpeg the movies decode with, for the log.
	pub fn ffmpeg_version() -> String {
		crate::ffmpeg::version()
	}

	impl Playback {
		// Whether the next frame is not yet due: it waits a little first.
		pub fn waiting(&self) -> bool {
			playback::waiting(&self.0)
		}

		// Decodes and shows the current frame: whether another follows.
		pub fn frame(&mut self) -> bool {
			rounds::effect("movie::decode");
			playback::frame(&mut self.0)
		}

		pub fn close(self) {
			rounds::effect("movie::close");
		}
	}
}
