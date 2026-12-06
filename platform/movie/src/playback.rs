use std::env;
use std::mem;
use std::path::PathBuf;
use std::sync::Arc;
use std::sync::atomic::{AtomicU64, Ordering::Relaxed};
use std::thread;
use std::time::{Duration, Instant};

use civ3_audio::playback::Playback as Output;
use civ3_core::{
	clock::deterministic,
	log::{Level, log},
};
use civ3_window::display;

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

// The movie's sound on the host's device, with what was queued and the
// clock of what the device has pulled.
struct AudioOutput {
	playback: Output,
	pushed: Arc<AtomicU64>,
	clock: Arc<PullClock>,
}

struct Audio {
	decoder: Decoder,
	spec: AudioSpec,
	output: Option<AudioOutput>,
	latency: f64,
	dump: Option<Dump>,
	interleaved: Vec<f32>,
}

fn intro(name: &[u8]) -> bool {
	const INTRO: &[u8] = b"civcomplete.bik";
	name.len() >= INTRO.len() && name[name.len() - INTRO.len()..].eq_ignore_ascii_case(INTRO)
}

// The movie's file on the host: a guest path, or CIV3R_BINK_REPLACE's host
// path in its place.
fn resolve_path(name: &[u8], host: bool) -> Result<PathBuf, &'static str> {
	let path = if host {
		Some(civ3_io::host_path(name))
	} else {
		civ3_io::vfs::to_host(name)
	};
	let path = path.ok_or("bad path")?;
	if !path.is_file() {
		return Err("file not found");
	}
	Ok(path)
}

pub(crate) fn open(guest: &[u8], x: i32, y: i32, skip_intro: bool) -> Option<Movie> {
	// Movie pacing follows the audio device outside the virtual clock.
	if (skip_intro && intro(guest)) || deterministic() {
		return None;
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
			resolve_path(bytes, bytes.starts_with(b"/"))
		} else {
			resolve_path(guest, false)
		};
	let result = path.map_err(String::from).and_then(|path| {
		crate::ffmpeg::init_log();
		Movie::open(&civ3_io::host_bytes(path.as_os_str()), x, y)
	});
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
			Some(movie)
		}
		Err(error) => {
			log(Level::Warn, format_args!("BinkOpen({guest_name}): {error}"));
			None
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
			output.playback.resume();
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
	present_frame(movie);

	if movie.next == movie.spec.frames {
		return false;
	}
	movie.next += 1;
	true
}

// The frame drawn into the screen, which presents it.
fn present_frame(movie: &Movie) {
	let damage = display::with_screen(|screen, width, height| {
		video::blit(
			&movie.pixels,
			(movie.spec.width, movie.spec.height),
			movie.origin,
			screen,
			(width, height),
		)
	});
	if let Some(damage) = damage.filter(|damage| damage.width != 0) {
		display::damage(
			damage.x as i32,
			damage.y as i32,
			damage.width as i32,
			damage.height as i32,
		);
	}
	display::present(false);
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
		let window = civ3_window::bounds().unwrap_or_default();
		let origin = (
			i64::from(x) + i64::from(window.left),
			i64::from(y) + i64::from(window.top),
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

	fn decode_to(&mut self, next: u32) {
		while self.current < next.min(self.spec.frames) {
			if !self.read_frame() {
				return;
			}
		}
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
		let output = AudioOutput::open(spec.channels, spec.rate);
		let latency = output
			.as_ref()
			.map_or(0.0, |output| output.playback.latency());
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
			anchor: output.clock.anchor(),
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

impl AudioOutput {
	fn open(channels: u16, rate: u32) -> Option<Self> {
		let mut playback = match Output::open(channels, rate) {
			Ok(playback) => playback,
			Err(error) => {
				log(
					Level::Warn,
					format_args!("bink: no audio device ({error}); the movie plays silently"),
				);
				return None;
			}
		};
		let pushed = Arc::new(AtomicU64::new(0));
		let clock = Arc::new(PullClock::default());
		// The stream is still paused. A timed-out open can outlive its call,
		// so the pull is attached only after the open succeeded.
		let (pulled, timing) = (Arc::clone(&pushed), Arc::clone(&clock));
		playback.on_pull(move |stream, _| {
			let queued = stream.queued_bytes().max(0) as u64;
			timing.pulled(pulled.load(Relaxed) - queued, Instant::now());
		});
		let (_, driver) = playback.device();
		log(Level::Info, format_args!("bink: audio driver {driver}"));
		Some(Self {
			playback,
			pushed,
			clock,
		})
	}

	// SDL holds the stream's lock both while queueing and during the pull,
	// so the count of bytes pushed agrees with what the pull sees queued.
	fn queue(&self, samples: &[f32]) {
		self.playback.locked(|stream| match stream.put(samples) {
			Ok(()) => {
				self.pushed.fetch_add(size_of_val(samples) as u64, Relaxed);
			}
			Err(error) => log(
				Level::Warn,
				format_args!("bink: SDL_PutAudioStreamData: {error}"),
			),
		});
	}
}
