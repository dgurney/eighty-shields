//! The pool of build and test slots that checkouts share, so that work
//! started in several worktrees at once does not overcommit the host's CPUs
//! and memory: the gate's tests, the golden master's games and the prefix
//! replay's suffixes take slots through this library, and any other command
//! through the `civ3-slot` launcher.
//!
//! The pool is a directory of `flock` locks, `/tmp/civ3r-slots-<uid>` (or
//! `CIV3R_SLOT_DIR`), which launchers built from other checkouts share. A job
//! holds `slot-<n>` for each of its slots and `active.lock` shared, or
//! `active.lock` alone and exclusive for the whole pool; `gate.lock`
//! serializes admission, and `first.lock` lets first requests ahead.
#![cfg(unix)]

use std::ffi::OsString;
use std::io;
use std::num::NonZeroUsize;
use std::os::fd::{AsRawFd, OwnedFd, RawFd};
use std::os::unix::ffi::OsStrExt;
use std::os::unix::process::CommandExt;
use std::process::Command;
use std::str::FromStr;
use std::time::Duration;

use rustix::fs::{FlockOperation, Mode, OFlags};
use rustix::io::Errno;

/// What a job takes of the pool.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Request {
	/// Every slot: the job runs alone.
	All,
	/// This many slots, or the pool's size where that is smaller.
	Slots(NonZeroUsize),
	/// One slot, ahead of the single-slot requests that are not first: for
	/// the games that a started run already depends on.
	First,
}

impl Request {
	/// One slot.
	pub const ONE: Self = Self::Slots(NonZeroUsize::MIN);
}

/// The launcher's `--slots=` value: `all`, or a count up to `i32::MAX`.
impl FromStr for Request {
	type Err = ();

	fn from_str(text: &str) -> Result<Self, ()> {
		if text == "all" {
			return Ok(Self::All);
		}
		number(text.as_bytes(), i32::MAX as u64)
			.and_then(|count| NonZeroUsize::new(count as usize))
			.map(Self::Slots)
			.ok_or(())
	}
}

/// The slots that a job holds, until dropped.
pub struct Slots {
	// Each slot's lock, then the active lock; none where the pool is off.
	fds: Vec<OwnedFd>,
}

impl Slots {
	/// Waits for `request`'s slots, asking `cancelled` before each try:
	/// `None` once it answers true.
	pub fn acquire(
		request: Request,
		mut cancelled: impl FnMut() -> bool,
	) -> io::Result<Option<Self>> {
		let total = total_mib();
		let size = capacity(total)?;
		if size == 0 {
			return Ok(Some(Self { fds: Vec::new() }));
		}
		let floor = match nonempty_var("CIV3R_SLOT_MEM_FLOOR_MB") {
			Some(value) => number(value.as_bytes(), u64::MAX).ok_or(Errno::INVAL)?,
			None => (total / 10).max(2048),
		};
		let (wanted, first) = match request {
			Request::All => (0, false),
			Request::Slots(count) => (count.get().min(size), false),
			Request::First => (1, true),
		};
		let whole_pool = wanted == 0;
		let single = wanted == 1;
		let start = if single {
			std::process::id() as usize % size
		} else {
			0
		};

		let dir = open_pool()?;
		let gate = open_lock(&dir, "gate.lock")?;
		let active = open_lock(&dir, "active.lock")?;
		// First requests hold this shared while they wait; other single ones
		// wait while they can't take it alone.
		let ahead = open_lock(&dir, "first.lock")?;
		if first {
			lock(&ahead, FlockOperation::LockShared)?;
		}
		let mut held: Vec<Option<OwnedFd>> = (0..size).map(|_| None).collect();
		let mut in_gate = false;
		loop {
			if cancelled() {
				return Ok(None);
			}
			if single && !first && !in_gate {
				if !lock(&ahead, FlockOperation::NonBlockingLockExclusive)? {
					backoff();
					continue;
				}
				unlock(&ahead);
			}
			if !in_gate {
				let gate_mode = if single {
					FlockOperation::NonBlockingLockShared
				} else {
					FlockOperation::NonBlockingLockExclusive
				};
				in_gate = lock(&gate, gate_mode)?;
			}
			if in_gate {
				let memory = size == 1 || memory_available(floor);
				// Below the floor a group can still run, once the pool is idle.
				let alone = whole_pool || (!single && !memory);
				if alone {
					held.fill_with(|| None);
				}
				// This lock lasts for the job, including when another caller
				// uses a different slot count. The gate only serializes
				// admission.
				let active_mode = if alone {
					FlockOperation::NonBlockingLockExclusive
				} else {
					FlockOperation::NonBlockingLockShared
				};
				let locked = lock(&active, active_mode)?;
				if locked {
					let (from, candidates) = if memory { (start, size) } else { (0, 1) };
					if alone || take_slots(&dir, &mut held, from, candidates, wanted)? {
						let fds = held.into_iter().flatten().chain([active]).collect();
						return Ok(Some(Self { fds }));
					}
				}
				// A group fills its reservation before admitting any new
				// single job.
				if single {
					if locked {
						unlock(&active);
					}
					unlock(&gate);
					in_gate = false;
				}
			}
			backoff();
		}
	}

	/// The held locks: each slot's, then the active lock's; none where the
	/// pool is off (`CIV3R_SLOTS=0`). They are close-on-exec, and at 3 or
	/// above, so that a command that inherits them keeps its standard
	/// streams.
	pub fn fds(&self) -> &[OwnedFd] {
		&self.fds
	}

	/// Has `command`'s program inherit the locks, which then last as long as
	/// it runs, while this process's other children don't get them. The
	/// slots must outlive the command's spawn.
	pub fn inherit(&self, command: &mut Command) {
		if self.fds.is_empty() {
			return;
		}
		let fds: Vec<RawFd> = self.fds.iter().map(AsRawFd::as_raw_fd).collect();
		// SAFETY: the closure only calls fcntl, which is async-signal-safe,
		// on descriptors that stay open until the spawn.
		unsafe {
			command.pre_exec(move || {
				for &fd in &fds {
					if libc::fcntl(fd, libc::F_SETFD, 0) < 0 {
						return Err(io::Error::last_os_error());
					}
				}
				Ok(())
			});
		}
	}
}

/// Whether jobs take slots: `CIV3R_SLOTS=0` (or, without it,
/// `CIV3R_JOBS=0`) turns the pool off.
pub fn pooled() -> bool {
	!matches!(configured_size(), Some(Ok(0)))
}

// The pool's size: as many slots as the host's CPUs, and its memory less
// 2 GiB at 1.5 GiB a slot, allow, unless the environment sets it.
fn capacity(total_mib: u64) -> io::Result<usize> {
	if let Some(size) = configured_size() {
		return size;
	}
	// SAFETY: sysconf has no memory preconditions.
	let cpus = unsafe { libc::sysconf(libc::_SC_NPROCESSORS_ONLN) };
	let memory_slots = if total_mib >= 2048 + 1536 {
		(total_mib - 2048) / 1536
	} else {
		1
	};
	Ok(if cpus <= 0 {
		1
	} else {
		memory_slots.min(cpus as u64) as usize
	})
}

// The size that CIV3R_SLOTS, else CIV3R_JOBS, sets, where either is set.
fn configured_size() -> Option<io::Result<usize>> {
	let value = nonempty_var("CIV3R_SLOTS").or_else(|| nonempty_var("CIV3R_JOBS"))?;
	Some(
		number(value.as_bytes(), i32::MAX as u64)
			.map(|size| size as usize)
			.ok_or(Errno::INVAL.into()),
	)
}

fn nonempty_var(key: &str) -> Option<OsString> {
	std::env::var_os(key).filter(|value| !value.is_empty())
}

// Decimal digits alone, no sign or space.
fn number(text: &[u8], max: u64) -> Option<u64> {
	if text.is_empty() || !text.iter().all(u8::is_ascii_digit) {
		return None;
	}
	str::from_utf8(text)
		.ok()?
		.parse()
		.ok()
		.filter(|&value| value <= max)
}

#[cfg(target_vendor = "apple")]
fn total_mib() -> u64 {
	let mut bytes = 0u64;
	let mut size = size_of::<u64>();
	// SAFETY: hw.memsize is a 64-bit integer, which `bytes` holds.
	let result = unsafe {
		libc::sysctlbyname(
			c"hw.memsize".as_ptr(),
			(&raw mut bytes).cast(),
			&mut size,
			std::ptr::null_mut(),
			0,
		)
	};
	if result == 0 { bytes >> 20 } else { 0 }
}

#[cfg(not(target_vendor = "apple"))]
fn total_mib() -> u64 {
	// SAFETY: sysconf has no memory preconditions.
	let (pages, bytes) = unsafe {
		(
			libc::sysconf(libc::_SC_PHYS_PAGES),
			libc::sysconf(libc::_SC_PAGESIZE),
		)
	};
	if pages > 0 && bytes > 0 {
		(pages as u64 * bytes as u64) >> 20
	} else {
		0
	}
}

// Whether the kernel's estimate of available memory is at least `floor` MiB,
// or it gives none.
#[cfg(target_os = "linux")]
fn memory_available(floor: u64) -> bool {
	if floor == 0 {
		return true;
	}
	let Ok(meminfo) = std::fs::read_to_string("/proc/meminfo") else {
		return true;
	};
	meminfo
		.lines()
		.find_map(|line| {
			line.strip_prefix("MemAvailable:")?
				.split_whitespace()
				.next()?
				.parse::<u64>()
				.ok()
		})
		.is_none_or(|kib| kib / 1024 >= floor)
}

#[cfg(not(target_os = "linux"))]
fn memory_available(_floor: u64) -> bool {
	true
}

// The pool's directory, which must be this user's alone: anyone else who could
// write to it could hold or remove its locks.
fn open_pool() -> io::Result<OwnedFd> {
	let uid = rustix::process::getuid();
	let dir = nonempty_var("CIV3R_SLOT_DIR")
		.unwrap_or_else(|| format!("/tmp/civ3r-slots-{}", uid.as_raw()).into());
	match rustix::fs::mkdir(&dir, Mode::RWXU) {
		Ok(()) | Err(Errno::EXIST) => {}
		Err(error) => return Err(error.into()),
	}
	let fd = rustix::fs::open(
		&dir,
		OFlags::RDONLY | OFlags::DIRECTORY | OFlags::NOFOLLOW | OFlags::CLOEXEC,
		Mode::empty(),
	)?;
	let private = rustix::fs::fstat(&fd)
		.is_ok_and(|stat| stat.st_uid == uid.as_raw() && stat.st_mode & 0o077 == 0);
	if private {
		Ok(fd)
	} else {
		Err(Errno::ACCESS.into())
	}
}

// A lock of the pool, at descriptor 3 or above: a command that inherits a
// lock at 0 to 2 would take it for a standard stream.
fn open_lock(dir: &OwnedFd, name: &str) -> io::Result<OwnedFd> {
	let fd = rustix::fs::openat(
		dir,
		name,
		OFlags::RDWR | OFlags::CREATE | OFlags::NOFOLLOW | OFlags::CLOEXEC,
		Mode::RUSR | Mode::WUSR,
	)?;
	if fd.as_raw_fd() < 3 {
		Ok(rustix::io::fcntl_dupfd_cloexec(&fd, 3)?)
	} else {
		Ok(fd)
	}
}

// Whether the lock was taken: false where a non-blocking operation finds it
// held.
fn lock(fd: &OwnedFd, operation: FlockOperation) -> io::Result<bool> {
	loop {
		match rustix::fs::flock(fd, operation) {
			Ok(()) => return Ok(true),
			Err(Errno::WOULDBLOCK) => return Ok(false),
			Err(Errno::INTR) => {}
			Err(error) => return Err(error.into()),
		}
	}
}

fn unlock(fd: &OwnedFd) {
	// Unlocking an open descriptor does not fail, whether it holds the lock or
	// not.
	let _ = rustix::fs::flock(fd, FlockOperation::Unlock);
}

// Takes free slots, `candidates` of them from `start` on, until the job holds
// `wanted`: whether it then does.
fn take_slots(
	dir: &OwnedFd,
	held: &mut [Option<OwnedFd>],
	start: usize,
	candidates: usize,
	wanted: usize,
) -> io::Result<bool> {
	let size = held.len();
	let mut count = held.iter().flatten().count();
	for offset in 0..candidates {
		let index = (start + offset) % size;
		if held[index].is_some() {
			continue;
		}
		let fd = open_lock(dir, &format!("slot-{index}"))?;
		if lock(&fd, FlockOperation::NonBlockingLockExclusive)? {
			held[index] = Some(fd);
			count += 1;
			if count == wanted {
				return Ok(true);
			}
		}
	}
	Ok(false)
}

// 10 to 30 ms, which the clock varies so that waiters spread out.
fn backoff() {
	let now = rustix::time::clock_gettime(rustix::time::ClockId::Monotonic);
	let jitter = (now.tv_nsec % 20_000_000) as u64;
	std::thread::sleep(Duration::from_nanos(10_000_000 + jitter));
}
