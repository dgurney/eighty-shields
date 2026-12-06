//! Opt-in CPU attribution for deterministic headless replay
//! (CIV3R_NATIVE_PROFILE, Linux): the script's intervals are inclusive;
//! nested hash, presentation and audio spans count their exclusive CPU.

use std::cell::{Cell, RefCell};

const NO_PARENT: u64 = u64::MAX;

const PHASES: [&str; 7] = [
	"startup-to-script-init",
	"script-wait",
	"script-input",
	"value-hash",
	"screen-hash",
	"host-presentation",
	"audio-mix",
];

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
#[repr(u8)]
pub enum Phase {
	Startup,
	Wait,
	Input,
	ValueHash,
	ScreenHash,
	Present,
	Audio,
}

#[derive(Default)]
struct Profile {
	rows: [(u64, u64); PHASES.len()],
}

thread_local! {
	static PROFILE: RefCell<Profile> = RefCell::default();
	static CHILD_TIME: Cell<u64> = const { Cell::new(NO_PARENT) };
}

impl Profile {
	fn add(&mut self, phase: Phase, ns: u64) {
		let (calls, cpu_ns) = &mut self.rows[phase as usize];
		*calls += 1;
		*cpu_ns += ns;
	}
}

#[cfg(target_os = "linux")]
fn output_dir() -> Option<&'static std::ffi::OsStr> {
	use std::sync::LazyLock;
	static OUTPUT: LazyLock<Option<std::ffi::OsString>> =
		LazyLock::new(|| std::env::var_os("CIV3R_NATIVE_PROFILE"));
	OUTPUT.as_deref()
}

// The thread's CPU time now, 0 when not profiling.
pub fn stamp() -> u64 {
	#[cfg(target_os = "linux")]
	if output_dir().is_some() {
		use rustix::time::{ClockId, clock_gettime};
		let t = clock_gettime(ClockId::ThreadCPUTime);
		return t.tv_sec as u64 * 1_000_000_000 + t.tv_nsec as u64;
	}
	0
}

// An inclusive interval since `start` (a stamp).
pub fn interval(phase: Phase, start: u64) {
	if start != 0
		&& let Some(elapsed) = stamp().checked_sub(start)
	{
		PROFILE.with_borrow_mut(|p| p.add(phase, elapsed));
	}
}

pub fn begin_span(outer_children: &mut u64) -> u64 {
	let start = stamp();
	if start != 0 {
		*outer_children = CHILD_TIME.replace(0);
	}
	start
}

pub fn end_span(phase: Phase, start: u64, outer_children: u64) {
	if start != 0 {
		let elapsed = stamp() - start;
		let children = CHILD_TIME.replace(if outer_children == NO_PARENT {
			NO_PARENT
		} else {
			outer_children + elapsed
		});
		PROFILE.with_borrow_mut(|p| p.add(phase, elapsed - children));
	}
}

// A nested span, counted without the spans inside it, while it lives.
pub struct Span {
	phase: Phase,
	start: u64,
	outer_children: u64,
}

impl Span {
	pub fn new(phase: Phase) -> Self {
		let mut outer_children = 0;
		let start = begin_span(&mut outer_children);
		Self {
			phase,
			start,
			outer_children,
		}
	}
}

impl Drop for Span {
	fn drop(&mut self) {
		end_span(self.phase, self.start, self.outer_children);
	}
}

// Writes the profile to CIV3R_NATIVE_PROFILE's directory (at the exit).
pub fn write() {
	#[cfg(target_os = "linux")]
	if let Some(out) = output_dir() {
		let dir = std::path::Path::new(out);
		write_profile(dir).unwrap_or_else(|error| {
			crate::log::fatal(format_args!(
				"cannot write profile in {}: {error}",
				dir.display()
			))
		});
	}
}

#[cfg(target_os = "linux")]
fn write_profile(dir: &std::path::Path) -> std::io::Result<()> {
	use std::fs::{File, create_dir_all};
	use std::io::{BufWriter, Write};

	create_dir_all(dir)?;
	let path = dir.join(format!("game-{}.tsv", std::process::id()));
	let mut file = BufWriter::new(File::create(path)?);
	writeln!(file, "phase\tcalls\tcpu_ns\taccounting")?;
	PROFILE.with_borrow(|p| {
		for (index, (name, &(calls, ns))) in PHASES.iter().zip(&p.rows).enumerate() {
			let accounting = if index <= 2 {
				"inclusive script interval"
			} else {
				"exclusive nested span"
			};
			writeln!(file, "{name}\t{calls}\t{ns}\t{accounting}")?;
		}
		Ok::<_, std::io::Error>(())
	})?;
	let usage = resource_usage()?;
	let user = usage.ru_utime.tv_sec * 1_000_000 + usage.ru_utime.tv_usec;
	let system = usage.ru_stime.tv_sec * 1_000_000 + usage.ru_stime.tv_usec;
	writeln!(
		file,
		"resources\tuser_us={user}\tsystem_us={system}\tpeak_rss_kib={} minor_faults={} major_faults={}",
		usage.ru_maxrss, usage.ru_minflt, usage.ru_majflt
	)?;
	file.flush()
}

#[cfg(target_os = "linux")]
#[allow(unsafe_code)]
fn resource_usage() -> std::io::Result<libc::rusage> {
	let mut usage = std::mem::MaybeUninit::uninit();
	// SAFETY: libc receives writable storage for one rusage and fills it on success.
	if unsafe { libc::getrusage(libc::RUSAGE_SELF, usage.as_mut_ptr()) } != 0 {
		return Err(std::io::Error::last_os_error());
	}
	Ok(unsafe { usage.assume_init() })
}
