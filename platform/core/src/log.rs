use std::fmt;
use std::io::{self, Write};
use std::sync::Mutex;
use std::sync::atomic::{AtomicU8, Ordering::Relaxed};

#[derive(Clone, Copy, Debug, Eq, Ord, PartialEq, PartialOrd)]
#[repr(u8)]
pub enum Level {
	Trace,
	Debug,
	Info,
	Warn,
	Error,
}

impl Level {
	// CIV3R_LOG's names.
	pub fn from_name(name: &[u8]) -> Option<Self> {
		Some(match name {
			b"trace" => Self::Trace,
			b"debug" => Self::Debug,
			b"info" => Self::Info,
			b"warn" => Self::Warn,
			b"error" => Self::Error,
			_ => return None,
		})
	}
}

impl From<u8> for Level {
	fn from(level: u8) -> Self {
		[
			Self::Trace,
			Self::Debug,
			Self::Info,
			Self::Warn,
			Self::Error,
		][usize::from(level)]
	}
}

// Also takes each line that is logged, at its seconds since start (the debug
// overlay's log window), with the log's lock held, from any thread.
pub type Sink = Box<dyn Fn(Level, f64, &[u8]) + Send>;

struct Logger {
	level: AtomicU8,
	sink: Mutex<Option<Sink>>,
}

impl Logger {
	const fn new() -> Self {
		Self {
			level: AtomicU8::new(Level::Info as u8),
			sink: Mutex::new(None),
		}
	}

	fn enabled(&self, level: Level) -> bool {
		level as u8 >= self.level.load(Relaxed)
	}

	fn emit(&self, level: Level, message: &[u8], time: f64, mut output: impl Write) {
		if !self.enabled(level) {
			return;
		}
		let name = ["trace", "debug", "info", "warn", "error"][level as usize];
		let sink = self.sink.lock().unwrap();
		// Form one line before writing so messages from other host code do not
		// break up the prefix and payload.
		let mut line = format!("[{time:9.3}] {name:5} ").into_bytes();
		line.extend_from_slice(message);
		line.push(b'\n');
		let _ = output.write_all(&line);
		if let Some(sink) = sink.as_ref() {
			sink(level, time, message);
		}
	}
}

static LOGGER: Logger = Logger::new();

pub fn set_level(level: Level) {
	LOGGER.level.store(level as u8, Relaxed);
}

pub fn level() -> Level {
	LOGGER.level.load(Relaxed).into()
}

pub fn set_sink(sink: Option<Sink>) {
	*LOGGER.sink.lock().unwrap() = sink;
}

pub fn enabled(level: Level) -> bool {
	LOGGER.enabled(level)
}

pub fn log(level: Level, message: fmt::Arguments<'_>) {
	if enabled(level) {
		if let Some(text) = message.as_str() {
			bytes(level, text.as_bytes());
		} else {
			bytes(level, message.to_string().as_bytes());
		}
	}
}

// A line of the game's own bytes, which need not be UTF-8.
pub fn bytes(level: Level, message: &[u8]) {
	LOGGER.emit(
		level,
		message,
		crate::clock::elapsed().as_secs_f64(),
		io::stderr(),
	);
}

// The end of the process at an error the game cannot go on from.
pub fn fatal(message: fmt::Arguments<'_>) -> ! {
	log(Level::Error, format_args!("fatal: {message}"));
	std::process::abort()
}

#[cfg(test)]
mod tests {
	use super::*;
	use std::sync::mpsc;

	#[test]
	fn filters_levels_and_delivers_bytes_to_sink() {
		let logger = Logger::new();
		let (send, receive) = mpsc::channel();
		*logger.sink.lock().unwrap() = Some(Box::new(move |level, time, text| {
			send.send((level, time, text.to_vec())).unwrap();
		}));
		let mut output = Vec::new();
		logger.emit(Level::Debug, b"skip", 1.0, &mut output);
		logger.emit(Level::Info, b"line \xff", 2.5, &mut output);
		assert_eq!(output, b"[    2.500] info  line \xff\n");
		assert_eq!(
			receive.try_recv().unwrap(),
			(Level::Info, 2.5, b"line \xff".to_vec())
		);
		assert!(receive.try_recv().is_err());
	}
}
