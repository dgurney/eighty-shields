use crate::clock::PullClock;
use crate::playback::{Movie, audio_pulled, blit, frame, open, waiting};

#[allow(unsafe_code)]
#[cxx::bridge(namespace = "platform::movie::bridge")]
pub(crate) mod ffi {
	struct Origin {
		x: i32,
		y: i32,
	}

	struct Damage {
		x: u32,
		y: u32,
		width: u32,
		height: u32,
	}

	struct ResolvedPath {
		bytes: Vec<u8>,
		error: String,
	}

	unsafe extern "C++" {
		include!("video/movie_native.h");

		#[namespace = "platform::movie"]
		type Playback;
		type AudioOutput;

		fn resolve_path(path: &[u8], host_path: bool) -> ResolvedPath;
		fn init_ffmpeg_log();
		fn window_origin() -> Origin;
		fn make_playback(movie: Box<Movie>) -> UniquePtr<Playback>;
		fn present_frame(movie: &Movie);

		fn open_audio(
			spec_channels: u16,
			sample_rate: u32,
			clock: Box<PullClock>,
		) -> UniquePtr<AudioOutput>;
		fn queue(self: Pin<&mut AudioOutput>, samples: &[f32]);
		fn resume(self: &AudioOutput);
		fn latency(self: &AudioOutput) -> f64;
		fn pull_clock(self: &AudioOutput) -> &PullClock;
	}

	extern "Rust" {
		type Movie;
		type PullClock;

		fn open(guest: &[u8], x: i32, y: i32, skip_intro: bool) -> UniquePtr<Playback>;
		fn waiting(movie: &Movie) -> bool;
		fn frame(movie: &mut Movie) -> bool;
		fn blit(movie: &Movie, screen: &mut [u32], width: u32, height: u32) -> Damage;
		fn audio_pulled(clock: &PullClock, bytes: u64);
	}
}
