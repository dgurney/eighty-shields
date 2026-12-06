//! Linux headless replay snapshots. The audit runs before any branch is forked.
use std::cell::RefCell;
use std::env;
use std::ffi::{CString, OsStr, c_int};
use std::fs::{self, File, FileTimes, OpenOptions};
use std::io::{self, Write};
use std::os::fd::{AsRawFd, FromRawFd, OwnedFd, RawFd};
use std::os::unix::ffi::OsStrExt;
use std::os::unix::fs::{MetadataExt, OpenOptionsExt};
use std::path::{Path, PathBuf};

use civ3_core::{clock, instance_lock, log, process};
use civ3_io::{config, file, vfs};

use crate::path_from_bytes;

// The shared pool's slots (tools/slot/civ3_slot.c), which the executable
// links on Linux.
#[repr(C)]
struct Slots {
	_private: [u8; 0],
}

unsafe extern "C" {
	fn civ3_slots_acquire_first(cancelled: Option<unsafe extern "C" fn() -> c_int>) -> *mut Slots;
	fn civ3_slots_fds(slots: *const Slots, count: *mut usize) -> *const c_int;
	fn civ3_slots_release(slots: *mut Slots);
}

// A slot of the pool, held until dropped.
struct Slot(std::ptr::NonNull<Slots>);

impl Slot {
	// The first slot that frees, or none where the root's own freed first.
	fn acquire() -> Option<Self> {
		// SAFETY: the callback has the signature the library calls it with.
		let slots = unsafe { civ3_slots_acquire_first(Some(root_slot_free)) };
		if let Some(slots) = std::ptr::NonNull::new(slots) {
			return Some(Self(slots));
		}
		if io::Error::last_os_error().raw_os_error() == Some(libc::ECANCELED) {
			return None;
		}
		log::fatal(format_args!("prefix: cannot take a slot for a suffix"))
	}

	fn descriptors(&self) -> &[RawFd] {
		let mut count = 0;
		// SAFETY: the library returns the slot's descriptors, which live as
		// long as it is held.
		unsafe {
			let fds = civ3_slots_fds(self.0.as_ptr(), &mut count);
			if fds.is_null() {
				&[]
			} else {
				std::slice::from_raw_parts(fds, count)
			}
		}
	}
}

impl Drop for Slot {
	fn drop(&mut self) {
		// SAFETY: this owner releases the slot once.
		unsafe { civ3_slots_release(self.0.as_ptr()) };
	}
}

fn guest_descriptors() -> Vec<RawFd> {
	file::descriptors()
}

fn overlay_path() -> PathBuf {
	if vfs::overlay_active() {
		vfs::overlay_dir()
	} else {
		PathBuf::new()
	}
}

// A branch's overlay takes over from the root's, with the settings' path
// and the instance lock in it.
fn move_overlay(from: &Path, to: &Path) {
	vfs::move_overlay(to.to_path_buf());
	config::move_path(from.as_os_str().as_bytes(), to.as_os_str().as_bytes());
	instance_lock::move_to_overlay(overlay_path().as_os_str().as_bytes());
}

struct Branch {
	overlay: PathBuf,
	script: PathBuf,
	log: PathBuf,
}

struct Plan {
	cut: usize,
	branches: Vec<Branch>,
}

impl Plan {
	fn load() -> Option<Self> {
		let name = env::var_os("CIV3R_PREFIX_PLAN").filter(|p| !p.is_empty())?;
		let bytes = fs::read(name).unwrap_or_else(|_| decline("cannot read plan"));
		let mut lines = bytes
			.strip_suffix(b"\n")
			.unwrap_or(&bytes)
			.split(|&b| b == b'\n');
		let cut = lines.next().unwrap_or_else(|| decline("cannot read plan"));
		let cut = str::from_utf8(cut)
			.ok()
			.and_then(|n| n.trim_ascii().parse().ok())
			.unwrap_or_else(|| decline("malformed cut"));
		let mut branches = Vec::new();
		for line in lines {
			let mut fields = line.splitn(3, |&b| b == b'\t').map(path_from_bytes);
			let (Some(overlay), Some(script), Some(log)) =
				(fields.next(), fields.next(), fields.next())
			else {
				decline("malformed branch");
			};
			branches.push(Branch {
				overlay: overlay.into(),
				script: script.into(),
				log: log.into(),
			});
		}
		if cut == 0 || branches.is_empty() {
			decline("empty plan");
		}
		Some(Self { cut, branches })
	}
}

thread_local! {
	static PLAN: RefCell<Option<Plan>> = RefCell::new(Plan::load());
	// The C slot API takes a context-free callback. This is populated only
	// while waiting for a slot. The scheduler is back on the stack at fork.
	static SLOT_WAIT: RefCell<Option<Scheduler>> = const { RefCell::new(None) };
}

fn decline(why: &str) -> ! {
	eprintln!("prefix snapshot unavailable: {why}");
	process::flush_streams();
	instance_lock::release_for_exit();
	process::exit_at_once(77)
}

fn fatal(what: &str, error: io::Error) -> ! {
	log::fatal(format_args!("prefix: {what}: {error}"))
}

fn descriptors() -> io::Result<Vec<RawFd>> {
	fs::read_dir("/proc/self/fd")?
		.map(|entry| {
			let name = entry?.file_name();
			Ok(name.to_str().unwrap().parse().unwrap())
		})
		.collect()
}

fn descriptor_path(fd: RawFd) -> PathBuf {
	PathBuf::from(format!("/proc/self/fd/{fd}"))
}

fn caller_descriptor(fd: RawFd, pid: libc::pid_t, own: &libc::stat) -> bool {
	// A launcher may close an inherited descriptor before the number is reused.
	fs::metadata(format!("/proc/{pid}/fd/{fd}"))
		.is_ok_and(|caller| caller.dev() == own.st_dev && caller.ino() == own.st_ino)
}

fn slot_fds() -> Option<[RawFd; 2]> {
	let fds = env::var("CIV3R_SLOT_FDS").ok()?;
	let mut fds = fds.split_ascii_whitespace();
	Some([fds.next()?.parse().ok()?, fds.next()?.parse().ok()?])
}

fn slot_descriptor(fd: RawFd, slots: Option<[RawFd; 2]>, own: &libc::stat) -> bool {
	// SAFETY: getppid has no argument or memory preconditions.
	slots.is_some_and(|slots| {
		slots.contains(&fd) && caller_descriptor(fd, unsafe { libc::getppid() }, own)
	})
}

fn infrastructure(fd: RawFd, slots: Option<[RawFd; 2]>, own: &libc::stat) -> bool {
	if slot_descriptor(fd, slots, own) {
		return true;
	}
	let owner = env::var("CIV3R_HEAVY_OWNER")
		.ok()
		.and_then(|s| s.parse().ok())
		.unwrap_or(0);
	owner > 0
		&& ["CIV3R_HEAVY", "CIV3R_BOAT_LOCK_FD"]
			.into_iter()
			.any(|key| {
				env::var(key).ok().and_then(|s| s.parse().ok()) == Some(fd)
					&& caller_descriptor(fd, owner, own)
			})
}

fn stat(fd: RawFd) -> io::Result<libc::stat> {
	// SAFETY: fstat fills the storage for a live fd. A closed fd returns EBADF.
	let mut metadata = std::mem::MaybeUninit::zeroed();
	if unsafe { libc::fstat(fd, metadata.as_mut_ptr()) } != 0 {
		return Err(io::Error::last_os_error());
	}
	Ok(unsafe { metadata.assume_init() })
}

fn flags(fd: RawFd) -> io::Result<i32> {
	// SAFETY: F_GETFL takes only the file descriptor.
	check(unsafe { libc::fcntl(fd, libc::F_GETFL) })
}

fn check(result: i32) -> io::Result<i32> {
	if result < 0 {
		Err(io::Error::last_os_error())
	} else {
		Ok(result)
	}
}

fn supported(overlay: &Path, slots: Option<[RawFd; 2]>) {
	if env::var_os("CIV3R_NATIVE_PROFILE").is_some() {
		decline("native profiling requires fresh playback");
	}
	if !clock::deterministic() || overlay.as_os_str().is_empty() {
		decline("requires deterministic playback and overlay");
	}
	if env::var_os("CIV3R_HEADLESS").as_deref() != Some(OsStr::new("1")) {
		decline("requires headless playback");
	}
	let count =
		fs::read_dir("/proc/self/task").and_then(|tasks| tasks.collect::<io::Result<Vec<_>>>());
	if !count.is_ok_and(|tasks| tasks.len() == 1) {
		decline("host threads are active");
	}
	let guests = guest_descriptors();
	let instance_lock = instance_lock::descriptor();
	let fds = descriptors().unwrap_or_else(|_| decline("cannot audit host descriptors"));
	for fd in fds.into_iter().filter(|&fd| fd > 2 && fd != instance_lock) {
		// The enumeration includes its own directory fd, closed when it returns.
		let Ok(metadata) = stat(fd) else {
			continue;
		};
		let path = fs::read_link(descriptor_path(fd))
			.unwrap_or_else(|_| decline("cannot audit host descriptors"));
		if metadata.st_mode & libc::S_IFMT != libc::S_IFREG {
			decline(&format!("kernel resource {}", path.display()));
		}
		let flags = flags(fd).unwrap_or_else(|_| decline("cannot audit host descriptors"));
		if flags & libc::O_ACCMODE == libc::O_RDONLY {
			continue;
		}
		if guests.contains(&fd) {
			if metadata.st_nlink != 0 && !path.starts_with(overlay) {
				decline("guest output outside overlay");
			}
		} else if !infrastructure(fd, slots, &metadata) {
			decline(&format!("external output {}", path.display()));
		}
	}
}

fn preserve_times(from: &Path, to: &Path) -> io::Result<()> {
	let meta = fs::metadata(from)?;
	let times = FileTimes::new()
		.set_accessed(meta.accessed()?)
		.set_modified(meta.modified()?);
	File::open(to)?.set_times(times)
}

fn copy_tree(from: &Path, to: &Path) -> io::Result<()> {
	fs::create_dir_all(to)?;
	for entry in fs::read_dir(from)? {
		let entry = entry?;
		let source = entry.path();
		let destination = to.join(entry.file_name());
		if entry.file_type()?.is_dir() {
			fs::create_dir(&destination)?;
			copy_tree(&source, &destination)?;
		} else if source.is_dir() {
			// A directory symlink is listed but not followed by the overlay walk.
			fs::create_dir(&destination)?;
			preserve_times(&source, &destination)?;
		} else {
			let mut input = File::open(&source)?;
			let permissions = input.metadata()?.permissions();
			let mut output = OpenOptions::new()
				.write(true)
				.create_new(true)
				.open(&destination)?;
			io::copy(&mut input, &mut output)?;
			output.set_permissions(permissions)?;
			preserve_times(&source, &destination)?;
		}
	}
	preserve_times(from, to)
}

fn reopen(fd: RawFd, path: &Path, flags: i32) -> io::Result<()> {
	let path = CString::new(path.as_os_str().as_bytes())?;
	let flags = flags & !(libc::O_CREAT | libc::O_EXCL | libc::O_TRUNC);
	// SAFETY: the C string is live, open cannot create a file, and the new
	// descriptor is owned here until its description has replaced fd's.
	unsafe {
		let keep = check(libc::fcntl(fd, libc::F_GETFD))?;
		let at = libc::lseek(fd, 0, libc::SEEK_CUR);
		let fresh = OwnedFd::from_raw_fd(check(libc::open(path.as_ptr(), flags))?);
		if at >= 0 && libc::lseek(fresh.as_raw_fd(), at, libc::SEEK_SET) < 0 {
			return Err(io::Error::last_os_error());
		}
		check(libc::dup2(fresh.as_raw_fd(), fd))?;
		check(libc::fcntl(fd, libc::F_SETFD, keep))?;
	}
	Ok(())
}

fn copy_unlinked(fd: RawFd, path: &Path) -> io::Result<()> {
	let mut output = File::create(path)?;
	let mut bytes = [0u8; 65536];
	let mut at = 0;
	loop {
		// SAFETY: pread writes at most the length of the live buffer. It
		// leaves the root's shared file position unchanged.
		let n = unsafe { libc::pread(fd, bytes.as_mut_ptr().cast(), bytes.len(), at) };
		if n == 0 {
			return Ok(());
		}
		if n < 0 {
			let error = io::Error::last_os_error();
			if error.kind() == io::ErrorKind::Interrupted {
				continue;
			}
			return Err(error);
		}
		output.write_all(&bytes[..n as usize])?;
		at += n as libc::off_t;
	}
}

fn detach_files(
	from: &Path,
	to: &Path,
	slots: Option<[RawFd; 2]>,
	branch_slots: &[RawFd],
) -> io::Result<()> {
	let guests = guest_descriptors();
	let instance_lock = instance_lock::descriptor();
	for fd in descriptors()?
		.into_iter()
		.filter(|&fd| fd > 2 && fd != instance_lock)
	{
		let Ok(metadata) = stat(fd) else {
			continue;
		};
		// Keep the worker's slot if the root is killed during this branch.
		if branch_slots.contains(&fd) || slot_descriptor(fd, slots, &metadata) {
			continue;
		}
		let path = fs::read_link(descriptor_path(fd))?;
		let flags = flags(fd)?;
		if !guests.contains(&fd) && flags & libc::O_ACCMODE != libc::O_RDONLY {
			// The root owns the writable infrastructure locks for all branches.
			// SAFETY: this is the child's copy of an audited infrastructure fd.
			unsafe { libc::close(fd) };
		} else if metadata.st_nlink == 0 {
			let own = to.join(format!(".open-{fd}"));
			copy_unlinked(fd, &own)?;
			reopen(fd, &own, flags)?;
			fs::remove_file(own)?;
		} else if let Ok(relative) = path.strip_prefix(from) {
			reopen(fd, &to.join(relative), flags)?;
		} else {
			reopen(fd, &path, flags)?;
		}
	}
	Ok(())
}

fn redirect_log(path: &Path) -> io::Result<()> {
	let log = OpenOptions::new()
		.write(true)
		.create(true)
		.truncate(true)
		.mode(0o600)
		.open(path)?;
	// SAFETY: each duplicate refers to the same live log. The root keeps
	// its own stdout and stderr descriptors after fork.
	unsafe {
		check(libc::dup2(log.as_raw_fd(), libc::STDOUT_FILENO))?;
		check(libc::dup2(log.as_raw_fd(), libc::STDERR_FILENO))?;
	}
	Ok(())
}

struct Scheduler {
	branches: Vec<Branch>,
	live: Vec<libc::pid_t>,
	in_root_slot: usize,
	failed: bool,
}

impl Scheduler {
	fn reap(&mut self, options: i32) -> bool {
		let mut status = 0;
		let mut usage = std::mem::MaybeUninit::<libc::rusage>::zeroed();
		let pid = loop {
			// SAFETY: wait4 writes status and rusage for the child it reaps.
			let pid = unsafe { libc::wait4(-1, &mut status, options, usage.as_mut_ptr()) };
			if pid >= 0 {
				break pid;
			}
			let error = io::Error::last_os_error();
			if error.kind() != io::ErrorKind::Interrupted {
				fatal("cannot wait for suffix", error);
			}
		};
		if pid == 0 {
			return false;
		}
		if let Some(index) = self.live.iter().position(|&child| child == pid) {
			self.live[index] = 0;
			let code = if libc::WIFEXITED(status) {
				libc::WEXITSTATUS(status)
			} else {
				128 + libc::WTERMSIG(status)
			};
			self.failed |= code != 0;
			let mut result = self.branches[index].log.as_os_str().to_os_string();
			result.push(".status");
			// SAFETY: a positive wait4 result initialized the usage record.
			let usage = unsafe { usage.assume_init() };
			let user = usage.ru_utime.tv_sec * 1_000_000 + usage.ru_utime.tv_usec;
			let system = usage.ru_stime.tv_sec * 1_000_000 + usage.ru_stime.tv_usec;
			fs::write(
				result,
				format!("{code} {user} {system} {}\n", usage.ru_maxrss),
			)
			.unwrap_or_else(|error| fatal("cannot write suffix status", error));
		}
		true
	}

	fn running(&self) -> bool {
		self.live.iter().any(|&pid| pid != 0)
	}
}

// Whether the root's own slot is free: the suffix running in it has ended.
unsafe extern "C" fn root_slot_free() -> c_int {
	SLOT_WAIT.with_borrow_mut(|scheduler| {
		let scheduler = scheduler.as_mut().unwrap();
		let index = scheduler.in_root_slot;
		while scheduler.live[index] != 0 && scheduler.reap(libc::WNOHANG) {}
		i32::from(scheduler.live[index] == 0)
	})
}

pub(crate) fn fork_prefix(completed: usize) -> Option<Vec<u8>> {
	let plan = PLAN.with_borrow_mut(|plan| {
		if plan.as_ref().is_some_and(|p| completed == p.cut) {
			plan.take()
		} else {
			None
		}
	})?;
	let from = overlay_path();
	let from = from.as_path();
	let slots = slot_fds();
	supported(from, slots);
	process::flush_streams();
	// SAFETY: getpid has no argument or memory preconditions.
	let root = unsafe { libc::getpid() };
	let mut scheduler = Scheduler {
		live: vec![0; plan.branches.len()],
		branches: plan.branches,
		in_root_slot: 0,
		failed: false,
	};
	for index in 0..scheduler.branches.len() {
		// In parallel, a suffix takes whichever frees first: the root's
		// slot or a slot in the pool. Without a pool the root runs one at a time.
		let slot = if slots.is_some() && index > 0 {
			SLOT_WAIT.set(Some(scheduler));
			let slot = Slot::acquire();
			scheduler = SLOT_WAIT.take().unwrap();
			if slot.is_none() {
				scheduler.in_root_slot = index;
			}
			slot
		} else {
			None
		};
		// SAFETY: supported() established a single-threaded, quiescent game
		// process. No Rust borrow, mutex, or allocation operation spans fork.
		let pid = unsafe { libc::fork() };
		if pid < 0 {
			fatal("cannot fork", io::Error::last_os_error());
		}
		if pid == 0 {
			// SAFETY: install the parent-death signal before checking for the
			// race in which the root already exited.
			if unsafe {
				libc::prctl(libc::PR_SET_PDEATHSIG, libc::SIGKILL, 0, 0, 0) != 0
					|| libc::getppid() != root
			} {
				process::exit_at_once(1);
			}
			let branch = &scheduler.branches[index];
			redirect_log(&branch.log)
				.unwrap_or_else(|error| fatal("cannot open branch log", error));
			copy_tree(from, &branch.overlay)
				.unwrap_or_else(|error| fatal("cannot copy overlay", error));
			let branch_slots = slot.as_ref().map_or(&[][..], Slot::descriptors);
			detach_files(from, &branch.overlay, slots, branch_slots)
				.unwrap_or_else(|error| fatal("cannot detach descriptor", error));
			// The kernel releases the suffix's slot at process exit, after any
			// native exit callbacks. A thread-local owner would drop it earlier.
			std::mem::forget(slot);
			move_overlay(from, &branch.overlay);
			// SAFETY: a child of the audited single-threaded root, before any
			// host worker can start or read the environment.
			unsafe { env::set_var("CIV3R_OVERLAY", &branch.overlay) };
			return Some(
				fs::read(&branch.script)
					.unwrap_or_else(|error| fatal("cannot read suffix script", error)),
			);
		}
		scheduler.live[index] = pid;
		drop(slot);
		if slots.is_none() {
			scheduler.reap(0);
		}
		while scheduler.running() && scheduler.reap(libc::WNOHANG) {}
	}
	while scheduler.running() {
		scheduler.reap(0);
	}
	instance_lock::release_for_exit();
	process::exit_at_once(u32::from(scheduler.failed))
}
