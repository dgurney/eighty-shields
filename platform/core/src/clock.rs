use std::backtrace::Backtrace;
use std::env;
use std::fmt;
use std::fs::File;
use std::io::{BufWriter, Write};
use std::ops::RangeInclusive;
use std::sync::atomic::{AtomicI64, AtomicU64, Ordering::SeqCst};
use std::sync::{Mutex, OnceLock};
use std::time::{Duration, Instant};

use jiff::{Timestamp, tz::TimeZone};

use crate::log::{Level, log};

// Single-threaded Emscripten implements nanosleep as a busy wait. Suspending
// the Wasm stack lets the browser deliver input and play audio during waits.
#[cfg(target_os = "emscripten")]
#[allow(unsafe_code)]
pub fn sleep(duration: Duration) {
	unsafe extern "C" {
		fn emscripten_sleep(ms: u32);
	}
	// SAFETY: JSPI runs main on a suspendable stack.
	unsafe { emscripten_sleep(duration.as_millis() as u32) };
}

#[cfg(not(target_os = "emscripten"))]
pub use std::thread::sleep;

const QUERY_STEP_US: u64 = 10;
// 2026-01-01 12:00:00 UTC.
const VIRTUAL_EPOCH_UNIX_US: i64 = 1_767_268_800_000_000;
// Simulated full-window blit rate (Hz) that paces iteration-counted game loops.
pub const WINDOW_BLIT_HZ: u64 = 60;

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
				sleep(delay);
			}
		}
	}
}

pub fn on_query() {
	advance_us(QUERY_STEP_US);
}

// CIV3R_CLOCK_TRACE=<file>, in deterministic mode: a line for each event
// that reads or moves the virtual clock, or that the clock decides (a
// timer's tick), with its number and the clock after it, so that two
// builds' traces of a session diff to the first event that differs.
// CIV3R_CLOCK_TRACE_STACKS=<first>[-<last>] adds those events' stacks.
struct Trace {
	out: BufWriter<File>,
	next: u64,
	stacks: Option<RangeInclusive<u64>>,
}

static TRACE: OnceLock<Option<Mutex<Trace>>> = OnceLock::new();

fn trace_state() -> Option<&'static Mutex<Trace>> {
	TRACE
		.get_or_init(|| {
			let path = env::var_os("CIV3R_CLOCK_TRACE").filter(|_| deterministic())?;
			let out = match File::create(&path) {
				Ok(file) => BufWriter::with_capacity(1 << 20, file),
				Err(error) => {
					log(
						Level::Warn,
						format_args!("clock trace {}: {error}", path.to_string_lossy()),
					);
					return None;
				}
			};
			let stacks = env::var("CIV3R_CLOCK_TRACE_STACKS").ok().and_then(|range| {
				let (first, last) = range.split_once('-').unwrap_or((&range, &range));
				Some(first.parse().ok()?..=last.parse().ok()?)
			});
			crate::process::at_exit(trace_flush);
			Some(Mutex::new(Trace {
				out,
				next: 0,
				stacks,
			}))
		})
		.as_ref()
}

pub fn tracing() -> bool {
	trace_state().is_some()
}

pub fn trace(event: fmt::Arguments<'_>) {
	let Some(trace) = trace_state() else {
		return;
	};
	let mut trace = trace.lock().unwrap();
	let number = trace.next;
	trace.next += 1;
	let _ = writeln!(trace.out, "{number} {} {event}", VIRTUAL.now_us());
	if trace
		.stacks
		.as_ref()
		.is_some_and(|range| range.contains(&number))
	{
		let _ = writeln!(trace.out, "{}", Backtrace::force_capture());
	}
}

pub fn trace_flush() {
	if let Some(trace) = trace_state() {
		let _ = trace.lock().unwrap().out.flush();
	}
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

// A moment of the calendar in the fields of C's `struct tm` (years since
// 1900, months and days of the year from 0, weekdays from Sunday), with its
// milliseconds, as GetLocalTime and the C runtime's time functions give it.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct Calendar {
	pub year: i32,
	pub month: i32,
	pub day: i32,
	pub hour: i32,
	pub minute: i32,
	pub second: i32,
	pub weekday: i32,
	pub yearday: i32,
	pub milliseconds: u16,
}

fn calendar_at(seconds: i64, milliseconds: u16) -> Calendar {
	let mut fields = Calendar {
		milliseconds,
		..Calendar::default()
	};
	if let Ok(time) = Timestamp::from_second(seconds) {
		let time = TimeZone::UTC.to_datetime(time);
		fields.year = i32::from(time.year()) - 1900;
		fields.month = i32::from(time.month()) - 1;
		fields.day = i32::from(time.day());
		fields.hour = i32::from(time.hour());
		fields.minute = i32::from(time.minute());
		fields.second = i32::from(time.second());
		fields.weekday = i32::from(time.weekday().to_sunday_zero_offset());
		fields.yearday = i32::from(time.day_of_year()) - 1;
	}
	fields
}

// Now, in the host's time zone (`local`) or in UTC; in deterministic mode
// the virtual clock's moment, in UTC either way.
pub fn calendar(local: bool) -> Calendar {
	let us = unix_now_us();
	let offset = if local { utc_offset_seconds() } else { 0 };
	calendar_at(us / 1_000_000 + offset, (us / 1_000 % 1_000) as u16)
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
	fn calendar_fields_count_as_struct_tm_does() {
		// 2026-01-01 12:00:00.250 UTC, a Thursday.
		let time = calendar_at(VIRTUAL_EPOCH_UNIX_US / 1_000_000, 250);
		assert_eq!(
			time,
			Calendar {
				year: 126,
				month: 0,
				day: 1,
				hour: 12,
				minute: 0,
				second: 0,
				weekday: 4,
				yearday: 0,
				milliseconds: 250,
			}
		);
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
