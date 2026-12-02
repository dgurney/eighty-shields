use std::sync::{LazyLock, Mutex, OnceLock};

use cxx::UniquePtr;

use crate::{clock, guid, heap::Heap, instance_lock, log, process, profile, thread, timer};
use ffi::{BlockVisitor, CalendarFields, HeapUsage, Job, Sink, TimerCallback};

#[cxx::bridge(namespace = "platform::core_bridge")]
pub(crate) mod ffi {
	#[derive(Default)]
	struct CalendarFields {
		year: i32,
		month: i32,
		day: i32,
		hour: i32,
		minute: i32,
		second: i32,
		weekday: i32,
		yearday: i32,
		milliseconds: u16,
	}

	struct HeapUsage {
		blocks: usize,
		bytes: usize,
	}

	// SAFETY: callbacks keep their native captures alive for as long as Rust
	// owns the wrapper. Slices and borrowed callbacks are used only during
	// the call. The native hooks operate on the calling thread.
	unsafe extern "C++" {
		include!("core/native.h");
		type Job;
		type TimerCallback;
		type Sink;
		type BlockVisitor;
		fn run(self: &Job);
		fn tick(self: &TimerCallback, id: u32);
		fn emit(self: &Sink, level: u8, time: f64, text: &[u8]);
		unsafe fn visit(self: &BlockVisitor, block: *const u8, bytes: usize);
		fn register_finish() -> bool;
		fn register_destructor() -> bool;
		fn flush_streams();
		fn immediate_exit(code: u32);
		unsafe fn mark_new_heap_bytes(block: *mut u8, bytes: usize);
	}

	extern "Rust" {
		fn initialize_clock();
		fn deterministic() -> bool;
		fn watching() -> bool;
		fn now_us() -> u64;
		fn now_ns() -> u64;
		fn on_query();
		fn advance_us(us: u64);
		fn skip_queries_until_us(due: u64);
		fn unix_now_us() -> i64;
		fn utc_offset_seconds() -> i64;
		fn calendar_fields(seconds: i64, milliseconds: u16) -> CalendarFields;
		fn calendar(local: bool) -> CalendarFields;

		fn frequency() -> i64;
		fn counter() -> i64;
		fn milliseconds() -> u32;
		fn ticks_ms() -> u64;
		fn tick_count() -> u32;
		fn sleep(ms: u32);
		fn wait_until(address: u32, due: u32);
		fn start_threaded_timer(
			interval: u32,
			periodic: bool,
			callback: UniquePtr<TimerCallback>,
		) -> u32;
		fn cancel_threaded_timer(id: u32) -> bool;
		fn run_due();
		fn next_due_us() -> u64;

		fn set_log_level(level: u8);
		fn log_enabled(level: u8) -> bool;
		fn log_level() -> u8;
		fn set_log_sink(sink: UniquePtr<Sink>);
		fn log_message(level: u8, text: &[u8]);
		fn fatal_message(text: &[u8]);

		fn current_thread_id() -> u32;
		fn attach_thread_id() -> u32;
		fn detach_thread_id();
		fn start_thread(stack_bytes: usize, job: UniquePtr<Job>);

		fn at_process_exit(job: UniquePtr<Job>);
		fn process_exit(code: u32);
		fn start_lifetime();
		fn on_exit(job: UniquePtr<Job>) -> i32;
		fn destroy_last();
		fn finish_lifetime();
		fn exit(code: u32);

		fn make_guid() -> [u8; 16];
		fn debug_output(text: &[u8]);
		fn uncaught_throw(site: u32, kind: &[u8], what: &[u8]);
		fn runtime_error(number: u32, text: &[u8]);

		fn acquire_instance_lock(name: &[u8], overlay: &[u8]) -> bool;
		fn release_instance_lock();
		fn release_instance_lock_for_exit();
		#[cfg(unix)]
		fn instance_lock_descriptor() -> i32;
		#[cfg(unix)]
		fn move_instance_lock(overlay: &[u8]);

		fn heap_allocate(bytes: usize) -> *mut u8;
		fn heap_reallocate(address: usize, bytes: usize) -> *mut u8;
		fn heap_release(address: usize);
		fn heap_size(address: usize) -> usize;
		fn heap_available(address: usize) -> usize;
		fn heap_visit(visitor: &BlockVisitor);
		fn heap_usage() -> HeapUsage;

		fn profile_stamp() -> u64;
		fn profile_interval(phase: u8, start: u64);
		fn profile_begin_span(outer_children: &mut u64) -> u64;
		fn profile_end_span(phase: u8, start: u64, outer_children: u64);
		fn profile_write();

		fn title_suffix(commit: &str) -> &'static str;
	}
}

use clock::{
	advance_us, deterministic, now_ns, now_us, on_query, skip_queries_until_us, unix_now_us,
	utc_offset_seconds, watching,
};
use guid::make_guid;
use instance_lock::{
	acquire as acquire_instance_lock, release as release_instance_lock,
	release_for_exit as release_instance_lock_for_exit,
};
#[cfg(unix)]
use instance_lock::{
	descriptor as instance_lock_descriptor, move_to_overlay as move_instance_lock,
};
use process::{debug_output, destroy_last, finish_lifetime, start_lifetime};
use profile::{
	begin_span as profile_begin_span, end_span as profile_end_span, interval as profile_interval,
	stamp as profile_stamp, write as profile_write,
};
use thread::{attach_thread_id, current_thread_id, detach_thread_id};
use timer::{counter, milliseconds, sleep, tick_count, ticks_ms, wait_until};

// SAFETY: these opaque wrappers own their callable. The host APIs permit jobs
// and sinks to move between threads. Timer callbacks can run on a worker or
// the game thread, and the same timer has exactly one driver.
unsafe impl Send for Job {}
unsafe impl Send for Sink {}
unsafe impl Send for TimerCallback {}
unsafe impl Sync for TimerCallback {}

fn initialize_clock() {
	clock::elapsed();
}

fn calendar_fields(seconds: i64, milliseconds: u16) -> CalendarFields {
	let mut fields = CalendarFields {
		milliseconds,
		..CalendarFields::default()
	};
	if let Some(time) = clock::calendar_fields(seconds) {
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

fn calendar(local: bool) -> CalendarFields {
	let us = unix_now_us();
	let offset = if local { utc_offset_seconds() } else { 0 };
	calendar_fields(us / 1_000_000 + offset, (us / 1_000 % 1_000) as u16)
}

fn frequency() -> i64 {
	timer::FREQUENCY
}

static TIMERS: LazyLock<std::sync::Arc<timer::Timers>> = LazyLock::new(timer::Timers::new);

fn start_threaded_timer(interval: u32, periodic: bool, callback: UniquePtr<TimerCallback>) -> u32 {
	TIMERS.start(
		interval,
		periodic,
		deterministic().then(now_us),
		move |id| callback.tick(id),
	)
}

fn cancel_threaded_timer(id: u32) -> bool {
	TIMERS.cancel(id)
}

fn run_due() {
	if deterministic() {
		TIMERS.run_due(now_us);
	}
}

fn next_due_us() -> u64 {
	TIMERS.next_due_us()
}

fn set_log_level(level: u8) {
	log::set_level(level.into());
}

fn log_enabled(level: u8) -> bool {
	log::enabled(level.into())
}

fn log_level() -> u8 {
	log::level() as u8
}

fn set_log_sink(sink: UniquePtr<Sink>) {
	log::set_sink(if sink.is_null() {
		None
	} else {
		Some(Box::new(move |level, time, text| {
			sink.emit(level as u8, time, text)
		}))
	});
}

fn log_message(level: u8, text: &[u8]) {
	log::bytes(level.into(), text);
}

fn fatal_message(text: &[u8]) {
	let mut message = b"fatal: ".to_vec();
	message.extend_from_slice(text);
	message.truncate(4_095);
	log::bytes(log::Level::Error, &message);
	std::process::abort();
}

fn start_thread(stack_bytes: usize, job: UniquePtr<Job>) {
	thread::start(stack_bytes, move || job.run());
}

fn at_process_exit(job: UniquePtr<Job>) {
	process::at_process_exit(move || job.run());
}

fn process_exit(code: u32) {
	process::process_exit(code);
}

fn on_exit(job: UniquePtr<Job>) -> i32 {
	process::on_exit(move || job.run())
}

fn exit(code: u32) {
	process::exit(code);
}

fn uncaught_throw(site: u32, kind: &[u8], what: &[u8]) {
	process::uncaught_throw(site, kind, what);
}

fn runtime_error(number: u32, text: &[u8]) {
	process::runtime_error(number, text);
}

static HEAP: LazyLock<Mutex<Heap>> = LazyLock::new(|| Mutex::new(Heap::default()));

fn heap_allocate(bytes: usize) -> *mut u8 {
	HEAP.lock().unwrap().allocate(bytes)
}

fn heap_reallocate(address: usize, bytes: usize) -> *mut u8 {
	HEAP.lock().unwrap().reallocate(address, bytes)
}

fn heap_release(address: usize) {
	HEAP.lock().unwrap().release(address);
}

fn heap_size(address: usize) -> usize {
	HEAP.lock().unwrap().size(address)
}

fn heap_available(address: usize) -> usize {
	HEAP.lock().unwrap().available(address)
}

fn heap_visit(visitor: &BlockVisitor) {
	for (block, bytes) in HEAP.lock().unwrap().extents() {
		// SAFETY: the lock keeps this block alive throughout the visit.
		unsafe { visitor.visit(block, bytes) };
	}
}

fn heap_usage() -> HeapUsage {
	let (blocks, bytes) = HEAP.lock().unwrap().usage();
	HeapUsage { blocks, bytes }
}

fn title_suffix(commit: &str) -> &'static str {
	static SUFFIX: OnceLock<String> = OnceLock::new();
	if deterministic() {
		""
	} else {
		SUFFIX.get_or_init(|| format!(" (remaster {commit})"))
	}
}
