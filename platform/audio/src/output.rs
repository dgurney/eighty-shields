use std::fs::File;
use std::io::{self, Seek, Write};
use std::path::Path;
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::mpsc::{self, RecvTimeoutError};
use std::time::Duration;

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

#[derive(Default)]
pub(crate) struct PlaybackOpener {
	busy: AtomicBool,
}

#[derive(Debug, PartialEq, Eq)]
pub(crate) enum OpenError {
	Busy,
	TimedOut,
	Worker,
}

impl PlaybackOpener {
	pub fn open<T: Send + 'static>(
		&'static self,
		wait: Duration,
		run: impl FnOnce() -> T + Send + 'static,
		on_late: impl FnOnce() + Send + 'static,
	) -> Result<T, OpenError> {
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
