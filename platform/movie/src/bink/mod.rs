//! A decoder for Bink 1 movies (revisions f to i, the ones the game's
//! binkw32.dll plays): the container, its video, and its audio. It needs no
//! display or sound device. Every input is untrusted: corrupt bytes give an
//! error, never a panic or an out-of-bounds access.

mod audio;
mod bits;
mod container;
#[rustfmt::skip]
mod tables;
mod video;

use std::borrow::Cow;
use std::fmt;
use std::io;

pub use audio::AudioDecoder;
pub use container::{AudioPacket, Frame, Header, Reader, Track};
pub use video::{Plane, VideoDecoder};

#[derive(Debug)]
pub struct Error(Cow<'static, str>);

impl Error {
	pub(crate) fn new(message: impl Into<Cow<'static, str>>) -> Self {
		Self(message.into())
	}
}

impl fmt::Display for Error {
	fn fmt(&self, out: &mut fmt::Formatter<'_>) -> fmt::Result {
		out.write_str(&self.0)
	}
}

impl std::error::Error for Error {}

impl From<io::Error> for Error {
	fn from(error: io::Error) -> Self {
		Self(error.to_string().into())
	}
}

pub type Result<T> = std::result::Result<T, Error>;

#[cfg(test)]
mod tests;
