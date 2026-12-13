use std::collections::VecDeque;
use std::time::{Duration, Instant};

pub(crate) const SECOND: Duration = Duration::from_secs(1);

pub(crate) struct ScreenUpdates {
	pub last_second: u32,
	current: u32,
	since: Instant,
}

impl ScreenUpdates {
	pub fn new(now: Instant) -> Self {
		Self {
			last_second: 0,
			current: 0,
			since: now,
		}
	}

	pub fn note(&mut self, now: Instant, changed: bool) {
		let elapsed = now.duration_since(self.since);
		if elapsed >= SECOND {
			self.last_second = std::mem::take(&mut self.current);
			if elapsed >= 2 * SECOND {
				self.last_second = 0;
			}
			self.since = now;
		}
		self.current += u32::from(changed);
	}
}

pub(crate) fn contains_nocase(text: &str, query: &str) -> bool {
	query.is_empty()
		|| text
			.as_bytes()
			.windows(query.len())
			.any(|part| part.eq_ignore_ascii_case(query.as_bytes()))
}

pub(crate) const LEVELS: [&str; 5] = ["trace", "debug", "info", "warn", "error"];
const LOG_LINES: usize = 5000;

pub(crate) struct LogLine {
	pub level: usize,
	pub seconds: f64,
	pub text: String,
}

impl LogLine {
	pub fn display(&self) -> String {
		format!(
			"[{:9.3}] {:5} {}",
			self.seconds, LEVELS[self.level], self.text
		)
	}
}

pub(crate) struct Log {
	pub lines: VecDeque<LogLine>,
}

impl Log {
	pub const fn new() -> Self {
		Self {
			lines: VecDeque::new(),
		}
	}

	pub fn push(&mut self, line: LogLine) {
		if self.lines.len() == LOG_LINES {
			self.lines.pop_front();
		}
		self.lines.push_back(line);
	}

	pub fn shown<'a>(&'a self, level: usize, filter: &'a str) -> impl Iterator<Item = &'a LogLine> {
		self.lines
			.iter()
			.filter(move |line| line.level >= level && contains_nocase(&line.text, filter))
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn idle_overlay_frames_expire_the_update_count() {
		let start = Instant::now();
		let mut updates = ScreenUpdates::new(start);
		updates.note(start, true);
		updates.note(start + SECOND, false);
		assert_eq!(updates.last_second, 1);
		updates.note(start + 2 * SECOND, false);
		assert_eq!(updates.last_second, 0);
		updates.note(start + 2 * SECOND, true);
		updates.note(start + 5 * SECOND, true);
		assert_eq!(updates.last_second, 0);
	}

	#[test]
	fn log_retains_the_latest_lines_and_filters_level_and_text() {
		let mut log = Log::new();
		for i in 0..5003 {
			log.push(LogLine {
				level: i % 5,
				seconds: i as f64,
				text: format!("Line {i}"),
			});
		}
		assert_eq!(log.lines.len(), 5000);
		assert_eq!(log.lines.front().unwrap().text, "Line 3");
		let lines: Vec<_> = log
			.shown(3, "lINE 499")
			.map(|line| line.text.as_str())
			.collect();
		assert_eq!(
			lines,
			[
				"Line 499",
				"Line 4993",
				"Line 4994",
				"Line 4998",
				"Line 4999"
			]
		);
		assert_eq!(
			log.lines.back().unwrap().display(),
			"[ 5002.000] info  Line 5002"
		);
	}
}
