use std::fs::File;
use std::io::{self, Seek, Write};
use std::path::Path;
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::mpsc::{self, RecvTimeoutError};
use std::time::Duration;

#[cfg(not(test))]
use crate::playback::{Playback, Stream};
use crate::{BLOCK_FRAMES, RATE};

pub(crate) struct Dump {
	file: File,
	bytes: u32,
}

impl Dump {
	pub fn open(path: &Path) -> io::Result<Self> {
		let mut dump = Self {
			file: File::create(path)?,
			bytes: 0,
		};
		dump.header()?;
		Ok(dump)
	}

	// Rewrite the header after every block. Scripted quit bypasses destructors.
	pub fn write(&mut self, samples: &[f32]) -> io::Result<()> {
		let mut pcm = [0; BLOCK_FRAMES * 4];
		for (sample, bytes) in samples.iter().zip(pcm.as_chunks_mut::<2>().0) {
			let sample = (sample.clamp(-1.0, 1.0) * 32767.0).round_ties_even() as i16;
			bytes.copy_from_slice(&sample.to_le_bytes());
		}
		self.file.write_all(&pcm[..samples.len() * 2])?;
		self.bytes = self.bytes.wrapping_add((samples.len() * 2) as u32);
		self.header()
	}

	fn header(&mut self) -> io::Result<()> {
		let mut header =
			*b"RIFF\0\0\0\0WAVEfmt \x10\0\0\0\x01\0\x02\0\0\0\0\0\0\0\0\0\x04\0\x10\0data\0\0\0\0";
		header[4..8].copy_from_slice(&self.bytes.wrapping_add(36).to_le_bytes());
		header[24..28].copy_from_slice(&RATE.to_le_bytes());
		header[28..32].copy_from_slice(&(RATE * 4).to_le_bytes());
		header[40..44].copy_from_slice(&self.bytes.to_le_bytes());
		self.file.rewind()?;
		self.file.write_all(&header)?;
		self.file.seek(io::SeekFrom::End(0))?;
		Ok(())
	}
}

pub(crate) struct VirtualClock {
	start_us: u64,
	rendered: u64,
}

impl VirtualClock {
	pub fn new(start_us: u64) -> Self {
		Self {
			start_us,
			rendered: 0,
		}
	}

	pub fn next_block(&mut self, now_us: u64) -> usize {
		let elapsed = now_us.saturating_sub(self.start_us);
		let due = elapsed * u64::from(RATE) / 1_000_000;
		let frames = due.saturating_sub(self.rendered).min(BLOCK_FRAMES as u64);
		self.rendered += frames;
		frames as usize
	}
}

// Unit tests have no device to open.
#[cfg_attr(test, allow(dead_code))]
#[derive(Default)]
pub(crate) struct PlaybackOpener {
	busy: AtomicBool,
}

#[cfg_attr(test, allow(dead_code))]
#[derive(Debug, PartialEq, Eq)]
pub(crate) enum OpenError {
	Busy,
	TimedOut,
	Worker,
}

#[cfg_attr(test, allow(dead_code))]
impl PlaybackOpener {
	pub fn open<T: Send + 'static>(
		&'static self,
		wait: Duration,
		run: impl FnOnce() -> T + Send + 'static,
		on_late: impl FnOnce() + Send + 'static,
	) -> Result<T, OpenError> {
		// Web Audio opens on the browser thread and has no blocking device lock.
		if cfg!(target_os = "emscripten") {
			return Ok(run());
		}
		if self.busy.swap(true, Ordering::AcqRel) {
			return Err(OpenError::Busy);
		}
		let (sender, receiver) = mpsc::sync_channel(0);
		let worker = std::thread::Builder::new()
			.name("SDL playback open".into())
			.spawn(move || {
				// A paused stream which opens late is destroyed before a retry
				// can enter SDL's device lock.
				if let Err(late) = sender.send(run()) {
					drop(late);
					on_late();
				}
				self.busy.store(false, Ordering::Release);
			});
		let Ok(worker) = worker else {
			self.busy.store(false, Ordering::Release);
			return Err(OpenError::Worker);
		};
		match receiver.recv_timeout(wait) {
			Ok(stream) => {
				let _ = worker.join();
				Ok(stream)
			}
			Err(RecvTimeoutError::Timeout) => {
				drop(receiver);
				Err(OpenError::TimedOut)
			}
			Err(RecvTimeoutError::Disconnected) => Err(OpenError::Worker),
		}
	}
}

// The wave device's playback on the host, while it is open.
#[cfg(not(test))]
static PLAYBACK: std::sync::Mutex<Option<Playback>> = std::sync::Mutex::new(None);

#[cfg(not(test))]
fn enqueue(stream: &Stream, samples: &[f32]) {
	if let Err(error) = stream.put(samples) {
		crate::log(crate::Level::Error, format_args!("sound: {error}"));
	}
}

#[cfg(not(test))]
pub(crate) fn is_open() -> bool {
	PLAYBACK.lock().unwrap().is_some()
}

// Opens the device's stream, pulled by SDL (`pull`) or fed by the virtual
// clock, and starts it.
#[cfg(not(test))]
pub(crate) fn open(pull: bool) -> Result<(), String> {
	let mut playback = Playback::open(2, RATE)?;
	if pull {
		// SDL pulls the requested frames in blocks of at most 15 ms.
		playback.on_pull(|stream, bytes| {
			let mut samples = [0.0; 2 * BLOCK_FRAMES];
			let mut frames = (bytes + 7) / 8;
			while frames > 0 {
				let count = 2 * (frames as usize).min(BLOCK_FRAMES);
				{
					let _measured = civ3_core::profile::Span::new(civ3_core::profile::Phase::Audio);
					crate::host::render(&mut samples[..count]);
				}
				enqueue(stream, &samples[..count]);
				frames -= BLOCK_FRAMES as i32;
			}
		});
	}
	playback.resume();
	let (device, driver) = playback.device();
	crate::log(
		crate::Level::Info,
		format_args!("sound: output on {device} ({driver})"),
	);
	*PLAYBACK.lock().unwrap() = Some(playback);
	Ok(())
}

#[cfg(not(test))]
pub(crate) fn close() {
	let playback = PLAYBACK.lock().unwrap().take();
	drop(playback);
}

// The virtual clock feeds the device in bursts. Pad a newly empty queue and
// discard a long backlog so that a catch-up is heard at the current time.
#[cfg(not(test))]
pub(crate) fn queue_virtual(samples: &[f32]) {
	let playback = PLAYBACK.lock().unwrap();
	let Some(playback) = playback.as_ref() else {
		return;
	};
	let stream = playback.stream();
	let mut queued = stream.queued_bytes();
	if queued > (RATE / 2 * 8) as i32 {
		stream.clear();
		queued = 0;
	}
	if queued <= 0 {
		enqueue(stream, &[0.0; RATE as usize / 20 * 2]);
	}
	enqueue(stream, samples);
}

#[cfg(test)]
pub(crate) fn is_open() -> bool {
	false
}

#[cfg(test)]
pub(crate) fn open(_: bool) -> Result<(), String> {
	Err("no audio device in unit tests".into())
}

#[cfg(test)]
pub(crate) fn close() {}

#[cfg(test)]
pub(crate) fn queue_virtual(_: &[f32]) {}
