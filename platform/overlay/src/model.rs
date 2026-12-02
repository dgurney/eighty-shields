use std::collections::VecDeque;
use std::time::{Duration, Instant};

pub(crate) const SECOND: Duration = Duration::from_secs(1);

pub(crate) struct DrawCounter {
	mul: u32,
	inc: u32,
	pub state: Option<u32>,
	pub draws: u64,
	pub jumps: u64,
	pub last_second: u64,
	recent: u64,
	since: Instant,
}

impl DrawCounter {
	pub fn new(mul: u32, inc: u32, now: Instant) -> Self {
		Self {
			mul,
			inc,
			state: None,
			draws: 0,
			jumps: 0,
			last_second: 0,
			recent: 0,
			since: now,
		}
	}

	pub fn reset(&mut self, now: Instant) {
		*self = Self::new(self.mul, self.inc, now);
	}

	pub fn update(&mut self, current: u32, now: Instant) {
		if let Some(mut state) = self.state {
			// A load or seed can move the state further than a frame's draws.
			let mut draws = 0;
			while state != current && draws < (1 << 22) {
				state = state.wrapping_mul(self.mul).wrapping_add(self.inc);
				draws += 1;
			}
			if state == current {
				self.draws += draws;
				self.recent += draws;
			} else {
				self.jumps += 1;
			}
		}
		self.state = Some(current);
		if now.duration_since(self.since) >= SECOND {
			self.last_second = std::mem::take(&mut self.recent);
			self.since = now;
		}
	}
}

#[cfg(feature = "bridge")]
pub(crate) use perf::Performance;

#[cfg(feature = "bridge")]
mod perf {
	use super::*;

	#[derive(Default)]
	pub(crate) struct Counts {
		pub presented: u32,
		pub busy: u32,
		pub game_frames: u32,
		pub present_s: f64,
		pub worst_s: f64,
	}

	pub(crate) struct Performance {
		pub last: Counts,
		cur: Counts,
		since: Instant,
		last_presented: Option<Instant>,
		pub intervals_ms: VecDeque<f32>,
	}

	impl Performance {
		pub fn new(now: Instant) -> Self {
			Self {
				last: Counts::default(),
				cur: Counts::default(),
				since: now,
				last_presented: None,
				intervals_ms: VecDeque::with_capacity(240),
			}
		}

		fn roll(&mut self, now: Instant) {
			if now.duration_since(self.since) >= SECOND {
				self.last = std::mem::take(&mut self.cur);
				self.since = now;
			}
		}

		pub fn note_damage(&mut self, now: Instant) {
			self.roll(now);
			self.cur.game_frames += 1;
		}

		pub fn note_present(&mut self, presented: bool, seconds: f64, now: Instant) {
			self.roll(now);
			self.cur.present_s += seconds;
			self.cur.worst_s = self.cur.worst_s.max(seconds);
			if !presented {
				self.cur.busy += 1;
				return;
			}
			self.cur.presented += 1;
			if let Some(last) = self.last_presented.replace(now) {
				if self.intervals_ms.len() == 240 {
					self.intervals_ms.pop_front();
				}
				self.intervals_ms
					.push_back(now.duration_since(last).as_secs_f32() * 1000.0);
			}
		}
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
	fn counts_draws_and_jumps_for_both_generators() {
		let now = Instant::now();
		for (mul, inc) in [(0x41c64e6d_u32, 0x3039_u32), (214013, 2531011)] {
			let mut counter = DrawCounter::new(mul, inc, now);
			let seed = u32::MAX;
			let step = |state: u32| state.wrapping_mul(mul).wrapping_add(inc);
			counter.update(seed, now);
			counter.update(seed, now);
			counter.update(step(step(seed)), now + SECOND);
			assert_eq!(
				(counter.draws, counter.last_second, counter.jumps),
				(2, 2, 0)
			);
			counter.update(seed, now + SECOND * 2);
			assert_eq!(
				(counter.draws, counter.last_second, counter.jumps),
				(2, 0, 1)
			);
			counter.reset(now + SECOND * 2);
			assert_eq!((counter.state, counter.draws, counter.jumps), (None, 0, 0));
		}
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
