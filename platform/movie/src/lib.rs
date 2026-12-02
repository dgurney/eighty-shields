#![deny(unsafe_code)]

// The host bridge needs FFmpeg and SDL. The unit tests exercise the
// clock, color conversion, clipping, and dump without a display or device.
#[cfg(not(test))]
mod bridge;
mod clock;
#[cfg(not(test))]
#[allow(unsafe_code)]
mod ffmpeg;
#[cfg(not(test))]
mod playback;
mod video;
mod wav;
