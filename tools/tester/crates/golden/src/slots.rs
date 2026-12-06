//! The same pool that admits compiler and linker jobs (`tools/slot`). The heavy
//! lock still serializes entire golden runs and supplies the watchdog and drain.

use std::os::fd::AsRawFd;
use std::process::Command;

pub(crate) use civ3_slot::{Request, pooled};

pub(crate) struct Slots(civ3_slot::Slots);

impl Slots {
    /// Waits for the slots until a drain is asked for.
    pub(crate) fn acquire(request: Request) -> Result<Self, String> {
        match civ3_slot::Slots::acquire(request, crate::heavy::drain_requested) {
            Ok(Some(slots)) => Ok(Self(slots)),
            Ok(None) => Err("acquiring build/test slots: the heavy runs are draining".into()),
            Err(e) => Err(format!("acquiring build/test slots: {e}")),
        }
    }

    /// Callers keep this reservation alive through spawn or exec. A prefix
    /// replay's root learns which descriptors are its slot and the pool's
    /// active lock, which its suffixes keep.
    pub(crate) fn inherit(&self, command: &mut Command, prefix: bool) {
        if prefix && let [slot, active] = self.0.fds() {
            command.env("CIV3R_SLOT_FDS", format!("{} {}", slot.as_raw_fd(), active.as_raw_fd()));
        }
        self.0.inherit(command);
    }
}
