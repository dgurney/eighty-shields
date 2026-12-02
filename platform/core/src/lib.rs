#![deny(unsafe_code)]

#[cfg(feature = "bridge")]
#[allow(unsafe_code)]
mod bridge;
pub mod clock;
pub mod guid;
pub mod log;

#[cfg(any(feature = "bridge", test))]
#[allow(unsafe_code)]
mod heap;
#[cfg(any(feature = "bridge", test))]
mod instance_lock;
#[cfg(feature = "bridge")]
mod process;
#[cfg(feature = "bridge")]
mod profile;
#[cfg(any(feature = "bridge", test))]
mod thread;
#[cfg(any(feature = "bridge", test))]
mod timer;
