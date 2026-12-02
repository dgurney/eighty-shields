use std::env;
use std::mem;
use std::thread;
use std::time::{Duration, Instant};

use civ3_core::{
	clock::deterministic,
	log::{Level, log},
};
use cxx::UniquePtr;

use crate::bridge::ffi;
use crate::clock::{AudioTime, PlaybackClock, PullClock};
use crate::ffmpeg::{AudioSpec, Decoder, Frame, Input, Packet, Samples, VideoSpec};
use crate::video::{self, Coefficients};
use crate::wav::Dump;

pub(crate) struct Movie {
	input: Input,
	packet: Packet,
	video: Decoder,
	audio: Option<Audio>,
	spec: VideoSpec,
	scratch: Frame,
	picture: Frame,
	pixels: Vec<u32>,
	origin: (i64, i64),
	current: u32,
	next: u32,
	clock: Option<PlaybackClock>,
}

struct Audio {
	decoder: Decoder,
	spec: AudioSpec,
	output: UniquePtr<ffi::AudioOutput>,
	latency: f64,
	dump: Option<Dump>,
	interleaved: Vec<f32>,
}

fn intro(name: &[u8]) -> bool {
	const INTRO: &[u8] = b"civcomplete.bik";
	name.len() >= INTRO.len() && name[name.len() - INTRO.len()..].eq_ignore_ascii_case(INTRO)
}

pub(crate) fn open(guest: &[u8], x: i32, y: i32, skip_intro: bool) -> UniquePtr<ffi::Playback> {
	// Movie pacing follows the audio device outside the virtual clock.
	if (skip_intro && intro(guest)) || deterministic() {
		return UniquePtr::null();
	}
	let guest_name = String::from_utf8_lossy(guest);
	let path =
		if let Some(replacement) = env::var_os("CIV3R_BINK_REPLACE").filter(|p| !p.is_empty()) {
			log(
				Level::Info,
				format_args!(
					"bink: CIV3R_BINK_REPLACE: playing {} instead of {guest_name}",
					replacement.to_string_lossy()
				),
			);
			let bytes = replacement.as_encoded_bytes();
			ffi::resolve_path(bytes, bytes.starts_with(b"/"))
		} else {
			ffi::resolve_path(guest, false)
		};
	let result = if path.bytes.is_empty() {
		Err(path.error)
	} else {
		ffi::init_ffmpeg_log();
		Movie::open(&path.bytes, x, y)
	};
	match result {
		Ok(movie) => {
			let VideoSpec {
				width,
				height,
				frames,
				..
			} = movie.spec;
			log(
				Level::Info,
				format_args!("BinkOpen({guest_name}): {width}x{height}, {frames} frames"),
			);
			ffi::make_playback(Box::new(movie))
		}
		Err(error) => {
			log(Level::Warn, format_args!("BinkOpen({guest_name}): {error}"));
			UniquePtr::null()
		}
	}
}

pub(crate) fn waiting(movie: &Movie) -> bool {
	let Some(clock) = &movie.clock else {
		return false;
	};
	let spec = &movie.spec;
	let due = f64::from(movie.next - 1) * f64::from(spec.fps_den) / f64::from(spec.fps_num);
	let audio = movie.audio.as_ref().and_then(Audio::timing);
	let ahead = due - clock.position(Instant::now(), audio);
	if ahead <= 0.0 {
		return false;
	}
	thread::sleep(Duration::from_secs_f64(ahead.min(0.002)));
	true
}

pub(crate) fn frame(movie: &mut Movie) -> bool {
	movie.decode_to(movie.next);
	if movie.clock.is_none() {
		movie.clock = Some(PlaybackClock::new(Instant::now()));
		if let Some(output) = movie.audio.as_ref().and_then(|audio| audio.output.as_ref()) {
			output.resume();
		}
	}
	if let Some(picture) = movie.picture.picture(&movie.spec) {
		let coefficients = Coefficients::bt601(picture.full_range);
		for (y, out) in movie
			.pixels
			.chunks_exact_mut(movie.spec.width as usize)
			.enumerate()
		{
			let (luma, u, v) = picture.row(y);
			coefficients.convert_row(out, luma, u, v);
		}
	}
	ffi::present_frame(movie);

	if movie.next == movie.spec.frames {
		return false;
	}
	movie.next += 1;
	true
}

pub(crate) fn blit(movie: &Movie, screen: &mut [u32], width: u32, height: u32) -> ffi::Damage {
	match video::blit(
		&movie.pixels,
		(movie.spec.width, movie.spec.height),
		movie.origin,
		screen,
		(width, height),
	) {
		Some(video::Damage {
			x,
			y,
			width,
			height,
		}) => ffi::Damage {
			x,
			y,
			width,
			height,
		},
		None => ffi::Damage {
			x: 0,
			y: 0,
			width: 0,
			height: 0,
		},
	}
}

pub(crate) fn audio_pulled(clock: &PullClock, bytes: u64) {
	clock.pulled(bytes, Instant::now());
}

impl Movie {
	fn open(path: &[u8], x: i32, y: i32) -> Result<Self, String> {
		let input = Input::open(path)?;
		let stream = input.video().ok_or("no video stream")?;
		let spec = stream.video_spec().ok_or("bad header")?;
		let video = Decoder::open(stream)?;
		let audio = input
			.audio()
			.and_then(|stream| match Decoder::open(stream) {
				Ok(decoder) => Audio::open(decoder),
				Err(error) => {
					log(
						Level::Warn,
						format_args!("bink: audio not playable ({error})"),
					);
					None
				}
			});
		let packet = Packet::new().map_err(|error| error.to_string())?;
		let scratch = Frame::new().map_err(|error| error.to_string())?;
		let picture = Frame::new().map_err(|error| error.to_string())?;
		let window = ffi::window_origin();
		let origin = (
			i64::from(x) + i64::from(window.x),
			i64::from(y) + i64::from(window.y),
		);
		let pixels = vec![0; spec.width as usize * spec.height as usize];
		Ok(Self {
			input,
			packet,
			video,
			audio,
			spec,
			scratch,
			picture,
			pixels,
			origin,
			current: 0,
			next: 1,
			clock: None,
		})
	}

	fn decode_to(&mut self, next: u32) -> bool {
		if next == 0 || next > self.spec.frames {
			return false;
		}
		if next < self.current {
			// The Bink demuxer rewinds to the first video frame.
			if self.input.rewind(&self.video).is_err() {
				return false;
			}
			self.video.flush();
			if let Some(audio) = &mut self.audio {
				audio.decoder.flush();
			}
			self.current = 0;
		}
		while self.current < next {
			if !self.read_frame() {
				return false;
			}
		}
		true
	}

	fn read_frame(&mut self) -> bool {
		let number = self.current + 1;
		loop {
			if let Err(error) = self.input.read(&mut self.packet) {
				if !error.is_eof() {
					log(
						Level::Warn,
						format_args!("bink: read error before frame {number}: {error}"),
					);
				}
				return false;
			}
			if let Some(audio) = &mut self.audio
				&& self.packet.index() == audio.decoder.index()
			{
				audio.decode(&self.packet, &mut self.scratch, number);
			}
			if self.packet.index() != self.video.index() {
				continue;
			}

			// One video packet is one frame. A broken frame keeps the last picture.
			match self
				.video
				.send(&self.packet)
				.and_then(|()| self.video.receive(&mut self.scratch))
			{
				Ok(()) if self.scratch.picture(&self.spec).is_some() => {
					mem::swap(&mut self.picture, &mut self.scratch);
					self.scratch.clear();
				}
				Ok(()) => log(
					Level::Warn,
					format_args!("bink: unexpected video format in frame {number}"),
				),
				Err(error) => log(Level::Warn, format_args!("bink: frame {number}: {error}")),
			}
			self.current = number;
			return true;
		}
	}
}

impl Audio {
	fn open(decoder: Decoder) -> Option<Self> {
		let spec = decoder.audio_spec()?;
		let dump = env::var_os("CIV3R_BINK_AUDIO_DUMP")
			.filter(|path| !path.is_empty())
			.and_then(|path| {
				let path = std::path::Path::new(&path);
				match Dump::open(path, spec.channels, spec.rate) {
					Ok(dump) => {
						log(
							Level::Info,
							format_args!("bink: writing movie audio to {}", path.display()),
						);
						Some(dump)
					}
					Err(error) => {
						log(
							Level::Warn,
							format_args!("bink: cannot write {}: {error}", path.display()),
						);
						None
					}
				}
			});
		let output = ffi::open_audio(spec.channels, spec.rate, Box::default());
		let latency = output.as_ref().map_or(0.0, ffi::AudioOutput::latency);
		Some(Self {
			decoder,
			spec,
			output,
			latency,
			dump,
			interleaved: Vec::new(),
		})
	}

	fn timing(&self) -> Option<AudioTime> {
		let output = self.output.as_ref()?;
		Some(AudioTime {
			anchor: output.pull_clock().anchor(),
			bytes_per_frame: size_of::<f32>() as u32 * u32::from(self.spec.channels),
			rate: self.spec.rate,
			latency: self.latency,
		})
	}

	fn decode(&mut self, packet: &Packet, scratch: &mut Frame, number: u32) {
		// A Bink audio packet can yield several blocks.
		let mut result = self.decoder.send(packet);
		while result.is_ok() {
			result = self.decoder.receive(scratch);
			if result.is_err() {
				break;
			}
			if let Some(samples) = scratch.samples(self.spec) {
				self.queue(samples);
			} else {
				log(
					Level::Warn,
					format_args!("bink: unexpected audio format before frame {number}"),
				);
			}
			scratch.clear();
		}
		if let Err(error) = result
			&& !error.needs_packet()
		{
			log(
				Level::Warn,
				format_args!("bink: audio before frame {number}: {error}"),
			);
		}
	}

	fn queue(&mut self, samples: Samples<'_>) {
		let samples = match samples {
			Samples::Packed(samples) => samples,
			Samples::StereoPlanar(left, right) => {
				self.interleaved.clear();
				self.interleaved
					.extend(left.iter().zip(right).flat_map(|(&l, &r)| [l, r]));
				&self.interleaved
			}
		};
		if let Some(output) = self.output.as_ref() {
			output.queue(samples);
		}
		if let Some(dump) = &mut self.dump
			&& let Err(error) = dump.write(samples)
		{
			log(
				Level::Warn,
				format_args!("bink: cannot write movie audio: {error}"),
			);
			self.dump = None;
		}
	}
}
