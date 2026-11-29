//! The same pool that admits compiler and linker jobs. The heavy lock still
//! serializes entire golden runs and supplies the watchdog and drain.

use std::ffi::c_void;
use std::io;
use std::os::unix::process::CommandExt;
use std::process::Command;
use std::ptr::NonNull;

unsafe extern "C" {
    fn civ3_slots_acquire(count: usize, cancelled: extern "C" fn() -> libc::c_int) -> *mut c_void;
    fn civ3_slots_fds(slots: *const c_void, count: &mut usize) -> *const libc::c_int;
    fn civ3_slots_release(slots: *mut c_void);
}

extern "C" fn cancelled() -> libc::c_int {
    crate::heavy::drain_requested().into()
}

pub(crate) struct Slots(NonNull<c_void>);

/// Whether games take slots of the shared pool, which `CIV3R_SLOTS=0` (or, without
/// it, `CIV3R_JOBS=0`) turns off, as civ3_slot.c reads them.
pub(crate) fn pooled() -> bool {
    let set = |k: &str| std::env::var(k).ok().filter(|v| !v.is_empty());
    set("CIV3R_SLOTS").or_else(|| set("CIV3R_JOBS")).is_none_or(|v| v != "0")
}

impl Slots {
    /// Zero reserves the whole pool. A multiplayer session reserves all of
    /// its peers together, so partially started sessions never wait for one another.
    pub(crate) fn acquire(count: usize) -> Result<Self, String> {
        let ptr = unsafe { civ3_slots_acquire(count, cancelled) };
        NonNull::new(ptr).map(Self).ok_or_else(|| format!("acquiring build/test slots: {}", io::Error::last_os_error()))
    }

    /// Callers keep this reservation alive through spawn or exec. Keep the
    /// descriptors close-on-exec in the parent so other workers cannot inherit them.
    pub(crate) fn inherit(&self, command: &mut Command, prefix: bool) {
        let mut count = 0;
        let fds = unsafe { civ3_slots_fds(self.0.as_ptr(), &mut count) };
        let fds: Vec<_> = unsafe { std::slice::from_raw_parts(fds, count) }
            .iter().copied().filter(|&fd| fd >= 0).collect();
        if prefix && let [slot, active] = fds.as_slice() {
            command.env("CIV3R_SLOT_FDS", format!("{slot} {active}"));
        }
        if !fds.is_empty() {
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
}

impl Drop for Slots {
    fn drop(&mut self) {
        unsafe { civ3_slots_release(self.0.as_ptr()) }
    }
}
