use std::env;
use std::sync::OnceLock;
use std::sync::atomic::{AtomicI64, AtomicU64, Ordering::SeqCst};
use std::thread;
use std::time::{Duration, Instant};

use jiff::{Timestamp, tz::TimeZone};

use crate::log::{Level, log};

const QUERY_STEP_US: u64 = 10;
// 2026-01-01 12:00:00 UTC.
const VIRTUAL_EPOCH_UNIX_US: i64 = 1_767_268_800_000_000;

static START: OnceLock<Instant> = OnceLock::new();
static DETERMINISTIC: OnceLock<bool> = OnceLock::new();
static WATCHING: OnceLock<bool> = OnceLock::new();
static VIRTUAL: VirtualClock = VirtualClock::new();
static WATCH: WatchPacing = WatchPacing::new();

struct VirtualClock(AtomicU64);

impl VirtualClock {
	const fn new() -> Self {
		Self(AtomicU64::new(0))
	}

	fn now_us(&self) -> u64 {
		self.0.load(SeqCst)
	}

	fn advance(&self, us: u64) -> u64 {
		self.0.fetch_add(us, SeqCst).wrapping_add(us)
	}
}

// Rebase after stalls so the virtual clock never catches up by running fast.
struct WatchPacing(AtomicI64);

impl WatchPacing {
	const fn new() -> Self {
		Self(AtomicI64::new(i64::MIN))
	}

	fn delay(&self, host: i64, virtual_us: i64) -> Duration {
		let difference = host - virtual_us;
		let offset = self.0.fetch_max(difference, SeqCst);
		let ahead = offset.saturating_sub(difference);
		// Some hosts sleep a millisecond even for sub-millisecond requests.
		if ahead >= 1_000 {
			Duration::from_micros(ahead as u64)
		} else {
			Duration::ZERO
		}
	}
}

pub(crate) fn elapsed() -> Duration {
	START.get_or_init(Instant::now).elapsed()
}

fn switched_on(key: &str) -> bool {
	env::var_os(key).is_some_and(|value| value != "0")
}

pub fn deterministic() -> bool {
	*DETERMINISTIC.get_or_init(|| {
		let enabled = switched_on("CIV3R_DETERMINISTIC");
		if enabled {
			log(
				Level::Info,
				format_args!("deterministic mode: virtual clock, timers on the main thread"),
			);
		}
		enabled
	})
}

pub fn watching() -> bool {
	*WATCHING.get_or_init(|| {
		let enabled = deterministic() && switched_on("CIV3R_WATCH");
		if enabled {
			log(
				Level::Info,
				format_args!(
					"watch mode: the virtual clock keeps to the host's, and the sound plays"
				),
			);
		}
		enabled
	})
}

pub fn now_us() -> u64 {
	if deterministic() {
		VIRTUAL.now_us()
	} else {
		elapsed().as_micros() as u64
	}
}

pub fn now_ns() -> u64 {
	if deterministic() {
		VIRTUAL.now_us().wrapping_mul(1_000)
	} else {
		elapsed().as_nanos() as u64
	}
}

pub fn advance_us(us: u64) {
	if deterministic() {
		let virtual_us = VIRTUAL.advance(us);
		if watching() {
			let delay = WATCH.delay(elapsed().as_micros() as i64, virtual_us as i64);
			if !delay.is_zero() {
				thread::sleep(delay);
			}
		}
	}
}

pub fn on_query() {
	advance_us(QUERY_STEP_US);
}

fn query_skip_us(now: u64, due: u64) -> u64 {
	(due.wrapping_sub(now).wrapping_sub(1) / QUERY_STEP_US) * QUERY_STEP_US
}

pub fn skip_queries_until_us(due: u64) {
	if deterministic() {
		advance_us(query_skip_us(VIRTUAL.now_us(), due));
	}
}

pub fn unix_now_us() -> i64 {
	if deterministic() {
		VIRTUAL_EPOCH_UNIX_US + now_us() as i64
	} else {
		Timestamp::now().as_microsecond()
	}
}

pub fn utc_offset_seconds() -> i64 {
	if deterministic() {
		0
	} else {
		i64::from(system_time_zone().to_offset(Timestamp::now()).seconds())
	}
}

fn system_time_zone() -> TimeZone {
	// Darwin libc's TZDEFAULT points iOS devices at this file. Simulators
	// share the Mac's /etc/localtime. Let TZ override either default.
	#[cfg(all(target_os = "ios", not(target_abi = "sim")))]
	if env::var_os("TZ").is_none()
		&& let Ok(zone) = TimeZone::try_system_with_tz_env(Some(b"/var/db/timezone/localtime"))
	{
		return zone;
	}
	TimeZone::system()
}

#[cfg(feature = "bridge")]
pub(crate) fn calendar_fields(seconds: i64) -> Option<jiff::civil::DateTime> {
	Timestamp::from_second(seconds)
		.ok()
		.map(|time| TimeZone::UTC.to_datetime(time))
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn virtual_queries_and_skips_land_on_the_first_due_read() {
		let clock = VirtualClock::new();
		assert_eq!(clock.now_us(), 0);
		assert_eq!(clock.advance(QUERY_STEP_US), 10);
		assert_eq!(clock.advance(7), 17);
		assert_eq!(query_skip_us(17, 27), 0);
		assert_eq!(query_skip_us(17, 28), 10);
		assert_eq!(clock.advance(query_skip_us(clock.now_us(), 1_000)), 997);
		assert_eq!(clock.advance(QUERY_STEP_US), 1_007);
	}

	#[test]
	fn watch_pacing_rebases_after_a_stall() {
		let pacing = WatchPacing::new();
		assert_eq!(pacing.delay(5_000, 1_000), Duration::ZERO);
		assert_eq!(pacing.delay(5_001, 2_000), Duration::ZERO);
		assert_eq!(pacing.delay(5_001, 2_001), Duration::from_micros(1_000));
		assert_eq!(pacing.delay(10_000, 2_001), Duration::ZERO);
		assert_eq!(pacing.delay(10_000, 3_001), Duration::from_micros(1_000));
	}
}
