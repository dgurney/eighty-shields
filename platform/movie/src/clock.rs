use std::cell::Cell;
use std::sync::Mutex;
use std::time::Instant;

#[derive(Clone, Copy)]
pub(crate) struct Anchor {
	bytes: u64,
	at: Instant,
}

#[derive(Default)]
pub(crate) struct PullClock(Mutex<Option<Anchor>>);

impl PullClock {
	pub fn pulled(&self, bytes: u64, now: Instant) {
		let mut anchor = self.0.lock().unwrap();
		// After the sound ends or starves, wall time carries on from the
		// last callback that took new data.
		if anchor.is_none_or(|last| last.bytes != bytes) {
			*anchor = Some(Anchor { bytes, at: now });
		}
	}

	pub fn anchor(&self) -> Option<Anchor> {
		*self.0.lock().unwrap()
	}
}

pub(crate) struct AudioTime {
	pub anchor: Option<Anchor>,
	pub bytes_per_frame: u32,
	pub rate: u32,
	pub latency: f64,
}

pub(crate) struct PlaybackClock {
	start: Instant,
	last: Cell<f64>,
}

impl PlaybackClock {
	pub fn new(start: Instant) -> Self {
		Self {
			start,
			last: Cell::new(0.0),
		}
	}

	pub fn position(&self, now: Instant, audio: Option<AudioTime>) -> f64 {
		let wall = now.duration_since(self.start).as_secs_f64();
		let position = match audio {
			None => wall,
			Some(AudioTime { anchor: None, .. }) => wall - 0.25,
			Some(AudioTime {
				anchor: Some(anchor),
				bytes_per_frame,
				rate,
				latency,
			}) => {
				anchor.bytes as f64 / f64::from(bytes_per_frame) / f64::from(rate) - latency
					+ now.duration_since(anchor.at).as_secs_f64()
			}
		};
		let position = self.last.get().max(position);
		self.last.set(position);
		position
	}
}

#[cfg(test)]
mod tests {
	use super::*;
	use std::time::Duration;

	#[test]
	fn silent_clock_and_audio_start_timeout() {
		let start = Instant::now();
		let after = |ms| start + Duration::from_millis(ms);
		let audio = || {
			Some(AudioTime {
				anchor: None,
				bytes_per_frame: 8,
				rate: 1000,
				latency: 0.02,
			})
		};
		let clock = PlaybackClock::new(start);
		assert_eq!(clock.position(after(249), audio()), 0.0);
		assert_eq!(clock.position(after(375), audio()), 0.125);
		assert_eq!(PlaybackClock::new(start).position(after(375), None), 0.375);
	}

	#[test]
	fn interpolates_between_pulls_and_remains_monotonic_during_starvation() {
		let start = Instant::now();
		let after = |ms| start + Duration::from_millis(ms);
		let pull = PullClock::default();
		let clock = PlaybackClock::new(start);
		let audio = || {
			Some(AudioTime {
				anchor: pull.anchor(),
				bytes_per_frame: 8,
				rate: 1000,
				latency: 0.02,
			})
		};
		pull.pulled(0, after(100));
		assert_eq!(clock.position(after(110), audio()), 0.0);
		pull.pulled(800, after(200));
		assert!((clock.position(after(230), audio()) - 0.11).abs() < 1e-9);
		pull.pulled(800, after(240));
		let starved = clock.position(after(280), audio());
		assert!((starved - 0.16).abs() < 1e-9);
		pull.pulled(960, after(290));
		assert_eq!(clock.position(after(290), audio()), starved);
		assert!((clock.position(after(390), audio()) - 0.20).abs() < 1e-9);
	}
}
