use std::env;
use std::fs::File;
use std::path::{Path, PathBuf};
use std::sync::Arc;
use std::sync::atomic::{AtomicU64, Ordering::Relaxed};
use std::time::{Duration, Instant};

use civ3_audio::playback::Playback as Output;
use civ3_core::{
	clock::deterministic,
	log::{Level, log},
};
use civ3_window::display;

use crate::bink::{AudioDecoder, AudioPacket, Reader, VideoDecoder};
use crate::clock::{AudioTime, PlaybackClock, PullClock};
use crate::video::{self, Coefficients};
use crate::wav::Dump;

pub(crate) struct Movie {
	reader: Reader<File>,
	video: VideoDecoder,
	// Whether a frame has decoded yet: until one has, nothing is drawn.
	decoded: bool,
	audio: Option<Audio>,
	spec: VideoSpec,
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

struct VideoSpec {
	width: u32,
	height: u32,
	frames: u32,
	fps_num: u32,
	fps_den: u32,
}

struct Audio {
	decoder: AudioDecoder,
	output: Option<AudioOutput>,
	latency: f64,
	dump: Option<Dump>,
	samples: Vec<f32>,
}

fn intro(name: &[u8]) -> bool {
	const INTRO: &[u8] = b"civcomplete.bik";
	name.len() >= INTRO.len() && name[name.len() - INTRO.len()..].eq_ignore_ascii_case(INTRO)
}

// The movie's file: a game path, or CIV3R_BINK_REPLACE's path in its place.
fn resolve_movie(name: &[u8]) -> Result<PathBuf, &'static str> {
	let path = civ3_io::vfs::resolve(name).ok_or("bad path")?;
	if !path.is_file() {
		return Err("file not found");
	}
	Ok(path)
}

pub(crate) fn open(name: &[u8], x: i32, y: i32, skip_intro: bool) -> Option<Movie> {
	// Movie pacing follows the audio device outside the virtual clock.
	if (skip_intro && intro(name)) || deterministic() {
		return None;
	}
	let display_name = String::from_utf8_lossy(name);
	let path =
		if let Some(replacement) = env::var_os("CIV3R_BINK_REPLACE").filter(|p| !p.is_empty()) {
			log(
				Level::Info,
				format_args!(
					"bink: CIV3R_BINK_REPLACE: playing {} instead of {display_name}",
					replacement.to_string_lossy()
				),
			);
			let candidate = PathBuf::from(&replacement);
			if candidate.is_absolute() {
				if candidate.is_file() {
					Ok(candidate)
				} else {
					Err("file not found")
				}
			} else {
				resolve_movie(replacement.as_encoded_bytes())
			}
		} else {
			resolve_movie(name)
		};
	let result = path
		.map_err(String::from)
		.and_then(|path| Movie::open(&path, x, y));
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
				format_args!("BinkOpen({display_name}): {width}x{height}, {frames} frames"),
			);
			Some(movie)
		}
		Err(error) => {
			log(
				Level::Warn,
				format_args!("BinkOpen({display_name}): {error}"),
			);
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
	civ3_core::clock::sleep(Duration::from_secs_f64(ahead.min(0.002)));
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
	if movie.decoded {
		let (luma, u, v) = (movie.video.y(), movie.video.u(), movie.video.v());
		for (y, out) in movie
			.pixels
			.chunks_exact_mut(movie.spec.width as usize)
			.enumerate()
		{
			Coefficients::BT601.convert_row(out, luma.row(y), u.row(y / 2), v.row(y / 2));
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
	fn open(path: &Path, x: i32, y: i32) -> Result<Self, String> {
		let file = File::open(path).map_err(|error| error.to_string())?;
		let reader = Reader::open(file).map_err(|error| error.to_string())?;
		let header = reader.header();
		let spec = VideoSpec {
			width: header.width,
			height: header.height,
			frames: header.frames,
			fps_num: header.fps_num,
			fps_den: header.fps_den,
		};
		let video = VideoDecoder::new(
			header.width,
			header.height,
			header.revision,
			header.video_flags,
		)
		.map_err(|error| error.to_string())?;
		// Only the first track plays, as in every game movie.
		let audio = header.tracks.first().and_then(|track| {
			let decoder = if track.playable() {
				AudioDecoder::new(track.rate(), track.channels(), track.dct())
			} else {
				Err(crate::bink::Error::new("not Bink Audio"))
			};
			match decoder {
				Ok(decoder) => Some(Audio::open(decoder)),
				Err(error) => {
					log(
						Level::Warn,
						format_args!("bink: audio not playable ({error})"),
					);
					None
				}
			}
		});
		let window = civ3_window::bounds().unwrap_or_default();
		let origin = (
			i64::from(x) + i64::from(window.left),
			i64::from(y) + i64::from(window.top),
		);
		let pixels = vec![0; spec.width as usize * spec.height as usize];
		Ok(Self {
			reader,
			video,
			decoded: false,
			audio,
			spec,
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
		let frame = match self.reader.read_frame(self.current) {
			Ok(frame) => frame,
			Err(error) => {
				log(
					Level::Warn,
					format_args!("bink: read error before frame {number}: {error}"),
				);
				return false;
			}
		};
		// A broken frame keeps the last picture.
		match frame.split(0) {
			Ok((packet, video)) => {
				if let (Some(audio), Some(packet)) = (&mut self.audio, packet) {
					audio.decode(packet, number);
				}
				match self.video.decode(video) {
					Ok(()) => self.decoded = true,
					Err(error) => log(Level::Warn, format_args!("bink: frame {number}: {error}")),
				}
			}
			Err(error) => log(Level::Warn, format_args!("bink: frame {number}: {error}")),
		}
		self.current = number;
		true
	}
}

impl Audio {
	fn open(decoder: AudioDecoder) -> Self {
		let (channels, rate) = (decoder.channels(), decoder.rate());
		let dump = env::var_os("CIV3R_BINK_AUDIO_DUMP")
			.filter(|path| !path.is_empty())
			.and_then(|path| {
				let path = Path::new(&path);
				match Dump::open(path, channels, rate) {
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
		let output = AudioOutput::open(channels, rate);
		let latency = output
			.as_ref()
			.map_or(0.0, |output| output.playback.latency());
		Self {
			decoder,
			output,
			latency,
			dump,
			samples: Vec::new(),
		}
	}

	fn timing(&self) -> Option<AudioTime> {
		let output = self.output.as_ref()?;
		Some(AudioTime {
			anchor: output.clock.anchor(),
			bytes_per_frame: size_of::<f32>() as u32 * u32::from(self.decoder.channels()),
			rate: self.decoder.rate(),
			latency: self.latency,
		})
	}

	// A bad packet is skipped whole.
	fn decode(&mut self, packet: AudioPacket<'_>, number: u32) {
		self.samples.clear();
		if let Err(error) = self.decoder.decode(packet, &mut self.samples) {
			log(
				Level::Warn,
				format_args!("bink: audio before frame {number}: {error}"),
			);
			return;
		}
		if self.samples.is_empty() {
			return;
		}
		if let Some(output) = self.output.as_ref() {
			output.queue(&self.samples);
		}
		if let Some(dump) = &mut self.dump
			&& let Err(error) = dump.write(&self.samples)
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
		let mut muted = false;
		playback.on_pull(move |stream, _| {
			let focus_muted = civ3_audio::focus_muted();
			if muted != focus_muted {
				stream.set_muted(focus_muted);
				muted = focus_muted;
			}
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
