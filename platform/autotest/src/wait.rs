use std::fmt::Write;

use crate::{screen::Frame, script::Wait};

// The game can animate while waiting for input. Require a half-second of
// empty input polls with at most 20 ms of work between them. The wait cursor
// excludes pauses during AI turns when the game shows a map message.
const IDLE_US: u64 = 500_000;
const BUSY_GAP_US: u64 = 20_000;
const SCREEN_CHECK_US: u64 = 10_000;

// Cursor IDs are the Win32 resources the game asks for.
const WAIT_CURSOR: u32 = 32514;

#[derive(Default)]
pub(crate) struct Idle {
	waiting: bool,
	since_us: Option<u64>,
	last_us: u64,
	site: [u32; 4],
}

impl Idle {
	pub fn looked(&mut self, now: u64, cursor: u32, site: [u32; 4]) {
		if self.since_us.is_none()
			|| now.wrapping_sub(self.last_us) > BUSY_GAP_US
			|| cursor == WAIT_CURSOR
		{
			self.since_us = Some(now);
		}
		self.last_us = now;
		self.site = site;
	}

	pub fn begin(&mut self, now: u64, cursor: u32, site: [u32; 4]) {
		self.looked(now, cursor, site);
		self.waiting = true;
	}

	pub fn end(&mut self, now: u64) {
		self.waiting = false;
		self.last_us = now;
	}

	pub fn charged(&mut self, us: u64) {
		self.last_us = self.last_us.wrapping_add(us);
	}

	pub fn input_queued(&mut self, now: u64) {
		self.since_us = None;
		self.last_us = now;
	}

	pub fn duration(&self, now: u64, cursor: u32) -> u64 {
		if cursor == WAIT_CURSOR || (!self.waiting && now.wrapping_sub(self.last_us) > BUSY_GAP_US)
		{
			return 0;
		}
		self.since_us.map_or(0, |since| now.saturating_sub(since))
	}

	pub fn report(&self, now: u64, cursor: u32) -> String {
		let mut report = format!("t={}", now / 1000);
		let idle = self.duration(now, cursor);
		if idle != 0 || (self.waiting && self.since_us.is_some()) {
			write!(report, " idle {}ms in", idle / 1000).unwrap();
			for (i, site) in self.site.iter().take_while(|&&site| site != 0).enumerate() {
				let separator = if i == 0 { " " } else { " < " };
				write!(report, "{separator}{site:08x}").unwrap();
			}
		} else {
			write!(report, " busy {}ms", now.wrapping_sub(self.last_us) / 1000).unwrap();
		}
		report.push_str(", cursor ");
		match cursor {
			0 => report.push_str("hidden"),
			32512 => report.push_str("arrow"),
			32513 => report.push_str("ibeam"),
			WAIT_CURSOR => report.push_str("wait"),
			32649 => report.push_str("hand"),
			32650 => report.push_str("app-starting"),
			_ => write!(report, "{cursor}").unwrap(),
		}
		report
	}
}

#[derive(Debug, Eq, PartialEq)]
pub(crate) enum Outcome {
	Pending,
	Done,
	Cancelled(u64),
	TimedOut(u64),
}

pub(crate) struct RunningWait {
	pub kind: Wait,
	pub start_us: u64,
	frame: Frame,
	since_us: u64,
	checked_us: u64,
	cancel_ms: Option<u64>,
}

impl RunningWait {
	pub fn new(kind: Wait, now: u64, frame: Frame) -> Self {
		Self {
			kind,
			start_us: now,
			frame,
			since_us: now,
			checked_us: now,
			cancel_ms: None,
		}
	}

	#[cfg(any(unix, test))]
	pub fn cancel(&mut self, now: u64) -> bool {
		if self.cancel_ms.is_some() {
			return false;
		}
		// The recording replays a cancellation as a plain, whole-ms wait.
		self.cancel_ms = Some(now.wrapping_sub(self.start_us) / 1000 + 1);
		true
	}

	pub fn next_due_us(&self) -> u64 {
		let ms = self.kind.deadline_ms();
		let ms = self.cancel_ms.map_or(ms, |cancel| ms.min(cancel));
		self.start_us.wrapping_add(ms.wrapping_mul(1000))
	}

	pub fn check(
		&mut self,
		now: u64,
		idle_us: u64,
		changed: impl FnOnce(&mut Frame) -> bool,
	) -> Outcome {
		let elapsed = now.wrapping_sub(self.start_us);
		let done = match self.kind {
			Wait::Time(ms) => elapsed >= ms.wrapping_mul(1000),
			Wait::Idle(_) => idle_us >= IDLE_US,
			Wait::Change(_) | Wait::Stable { .. }
				if now.wrapping_sub(self.checked_us) < SCREEN_CHECK_US =>
			{
				false
			}
			Wait::Change(_) => {
				self.checked_us = now;
				changed(&mut self.frame)
			}
			Wait::Stable { ms, .. } => {
				self.checked_us = now;
				if changed(&mut self.frame) {
					self.since_us = now;
					false
				} else {
					now.wrapping_sub(self.since_us) >= ms.wrapping_mul(1000)
				}
			}
		};
		if done {
			return Outcome::Done;
		}
		if let Some(ms) = self.cancel_ms
			&& elapsed >= ms.wrapping_mul(1000)
		{
			return Outcome::Cancelled(ms);
		}
		let timeout = self.kind.deadline_ms();
		if !matches!(self.kind, Wait::Time(_)) && elapsed >= timeout.wrapping_mul(1000) {
			return Outcome::TimedOut(timeout);
		}
		Outcome::Pending
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn idle_gap_cursor_charge_and_wait_sites() {
		let mut idle = Idle::default();
		idle.looked(1_000, 32512, [1, 2, 0, 99]);
		idle.charged(500_000);
		idle.looked(501_050, 32512, [0x43f000, 0x1af, 0, 0]);
		assert_eq!(idle.duration(501_050, 32512), 500_050);
		assert_eq!(
			idle.report(501_050, 32512),
			"t=501 idle 500ms in 0043f000 < 000001af, cursor arrow"
		);
		assert_eq!(idle.duration(501_051, WAIT_CURSOR), 0);
		assert_eq!(idle.duration(521_051, 32512), 0);
		idle.begin(600_000, WAIT_CURSOR, [0x43f000, 0, 0, 0]);
		assert_eq!(
			idle.report(610_000, WAIT_CURSOR),
			"t=610 idle 0ms in 0043f000, cursor wait"
		);
		assert_eq!(idle.duration(1_100_000, 32512), IDLE_US);
		idle.end(1_100_000);
		idle.input_queued(1_100_010);
		assert_eq!(idle.report(1_101_010, 37), "t=1101 busy 1ms, cursor 37");
	}

	#[test]
	fn time_idle_timeout_and_cancel_deadlines() {
		let mut time = RunningWait::new(Wait::Time(30), 1300, Frame::default());
		assert_eq!(time.next_due_us(), 31_300);
		assert_eq!(time.check(31_299, 0, |_| unreachable!()), Outcome::Pending);
		assert_eq!(time.check(31_300, 0, |_| unreachable!()), Outcome::Done);

		let mut idle = RunningWait::new(Wait::Idle(20), 8_500, Frame::default());
		assert_eq!(
			idle.check(28_499, IDLE_US - 1, |_| unreachable!()),
			Outcome::Pending
		);
		assert_eq!(
			idle.check(28_500, 0, |_| unreachable!()),
			Outcome::TimedOut(20)
		);
		// An idle wait that succeeds at its timeout completes successfully.
		assert_eq!(
			idle.check(28_500, IDLE_US, |_| unreachable!()),
			Outcome::Done
		);
		assert!(idle.cancel(10_500));
		assert!(!idle.cancel(10_999));
		assert_eq!(idle.next_due_us(), 11_500);
		assert_eq!(idle.check(11_499, 0, |_| unreachable!()), Outcome::Pending);
		assert_eq!(
			idle.check(11_500, 0, |_| unreachable!()),
			Outcome::Cancelled(3)
		);
	}

	#[test]
	fn screen_waits_sample_on_the_original_cadence() {
		let mut change = RunningWait::new(Wait::Change(99), 500, Frame::default());
		assert_eq!(
			change.check(10_499, 0, |_| unreachable!()),
			Outcome::Pending
		);
		assert_eq!(change.check(10_500, 0, |_| false), Outcome::Pending);
		assert_eq!(change.check(20_500, 0, |_| true), Outcome::Done);

		let mut stable = RunningWait::new(
			Wait::Stable {
				ms: 20,
				timeout: 100,
			},
			0,
			Frame::default(),
		);
		assert_eq!(stable.check(10_000, 0, |_| false), Outcome::Pending);
		assert_eq!(stable.check(20_000, 0, |_| true), Outcome::Pending);
		assert_eq!(stable.check(30_000, 0, |_| false), Outcome::Pending);
		assert_eq!(stable.check(40_000, 0, |_| false), Outcome::Done);
	}
}
